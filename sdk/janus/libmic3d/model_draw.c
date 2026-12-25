/**
 *    Name:         model_draw.c
 *    Description:  A model of points and faces drawn through a matrix into the caller's command list (#586): what
 *                  mic3d/model_draw.h states, walked face by face
 *    Version:      0.6.0
 *    Created:      09-12-2026
 *    Modified:     25-12-2026 (0.6.0: a lit face with a texture, #508, a depth cue's last key, #626, and the faces from
 *                  points already placed, model_faces_draw, and a point's least z, #386)
 *                  24-12-2026 (0.5.0: the points' levels and the faces' Gouraud tables, model_gouraud_t, #933)
 *                  22-12-2026 (0.4.0: the rotation given transposed, turned back once a model, #670)
 *                  21-12-2026 (0.3.1: the divider works while the points' x and y are turned, #928)
 *                  15-12-2026 (0.3.0: a lit face by its normal turned as the front test turns it, times the light
 *                  negated, #820)
 *                  15-12-2026 (0.2.0: the limits by model_depth_drawn, the near-clip faces' corners against
 *                  near_clip_window, #543, #545)
 *                  09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Nothing here reads or writes libmic3d's state (render.c's, light.c's): a program that draws with
 *    render_mesh_xform alone doesn't link this file, and one that draws models alone needs no mic3d_init.
 */

#include <stddef.h>
#include <stdint.h>

#include <cpu/divu.h>

#include <gamemath/fix16/fix16_mat43.h>

#include <mic3d/model_draw.h>
#include <mic3d/shade_rules.h>

// A record of the caller's, by its number and size in bytes.
static inline const uint8_t *
_record(const void *records, uint32_t number, uint32_t bytes)
{
	return (const uint8_t *)records + (number * bytes);
}

// A uint16_t field of a record, at an even offset (model_attribute_layout_t).
static inline uint16_t
_word(const uint8_t *record, uint32_t at)
{
	return *(const uint16_t *)(const void *)(record + at);
}

// One component of fix16_mat43_pos3_mul's: a row dotted with the point, plus the translation's, which wraps.
static inline fix16_t __attribute__((always_inline))
_row_place(const fix16_vec3_t *row, fix16_t translation, const fix16_vec3_t *point)
{
	return (fix16_t)((uint32_t)fix16_vec3_inline_dot(row, point) + (uint32_t)translation);
}

// The matrix the points and the normals go through, rows as the view's rotation: the given one, or, with its
// rotation given transposed (model_view_t's rotation_transposed), a copy of it turned back into turned.
static inline const fix16_mat43_t * __attribute__((always_inline))
_rows_matrix(const model_view_t *view, fix16_mat43_t *turned)
{
	if (!view->rotation_transposed) {
		return view->matrix;
	}

	fix16_mat33_transpose(&view->matrix->rotation, &turned->rotation);
	turned->translation = view->matrix->translation;

	return turned;
}

// model_points_place through _rows_matrix's matrix.
static void
_points_place(const model_t *model, const model_view_t *view, const fix16_mat43_t *matrix)
{
	const fix16_vec3_t *from = model->points;
	model_point_t *point = view->placed;
	const model_point_t * const end = &point[model->points_count];

	if (view->projection != MODEL_PROJECTION_PERSPECTIVE) {
		for (; point != end; point++, from++) {
			fix16_mat43_pos3_mul(matrix, from, &point->view);
			point->x = model_shift_coord(point->view.x);
			point->y = model_shift_coord(point->view.y);
		}
		return;
	}

	const fix16_t distance = view->distance_whole ? (fix16_t)(view->distance & ~(fix16_t)MODEL_FIX16_FRACTION) :
	    view->distance;

	// math3d_view_point_project's division and products, z first: the divider works the scale out, 39 cycles (SH7604
	// hardware manual, section 10.3, p. 293), while the CPU turns x and y (#928).
	// No least z is the least number, which no z is under.
	const fix16_t least_z = (view->least_z != 0) ? view->least_z : INT32_MIN;

	for (; point != end; point++, from++) {
		fix16_t z = _row_place(&matrix->rotation.row[2], matrix->translation.z, from);

		if (z < least_z) {
			z = least_z;
		}

		cpu_divu_fix16_set(distance, z);

		const fix16_t x = _row_place(&matrix->rotation.row[0], matrix->translation.x, from);
		const fix16_t y = _row_place(&matrix->rotation.row[1], matrix->translation.y, from);

		point->view.x = x;
		point->view.y = y;
		point->view.z = z;

		const fix16_t scale = cpu_divu_quotient_get();

		point->x = (int16_t)fix16_high_mul(scale, x);
		point->y = (int16_t)fix16_high_mul(scale, y);
	}
}

void
model_points_place(const model_t *model, const model_view_t *view)
{
	fix16_mat43_t turned;

	_points_place(model, view, _rows_matrix(view, &turned));
}

// Each point's level, from its normal and the light turned into the model's axes (model_gouraud_t). matrix is
// _rows_matrix's, so its transpose is the turn back, which a view with its rotation given transposed holds already.
static void
_points_light(const model_t *model, const model_view_t *view, const fix16_mat43_t *matrix)
{
	const model_gouraud_t * const gouraud = view->gouraud;
	const fix16_mat33_t *turn = &view->matrix->rotation;
	fix16_mat33_t back;
	fix16_vec3_t light;

	if (matrix == view->matrix) {
		fix16_mat33_transpose(&matrix->rotation, &back);
		turn = &back;
	}
	fix16_mat33_vec3_mul(turn, gouraud->light, &light);

	for (uint32_t k = 0; k < model->points_count; k++) {
		gouraud->levels[k] = (uint8_t)light_level_one(fix16_vec3_dot(&light, &model->normals[k]), false);
	}
}

// A drawn face's Gouraud table, in the caller's copy.
static void
_face_shade(const model_face_t *face, uint16_t table, model_gouraud_t *gouraud)
{
	if (table < gouraud->first) {
		return;
	}

	const uint32_t place = (uint32_t)table - gouraud->first;
	uint16_t * const colors = &gouraud->tables[place * MODEL_DEPTH_CUE_TABLE_WORDS];

	for (uint32_t c = 0; c < MODEL_CORNERS; c++) {
		colors[c] = gouraud->colors[gouraud->levels[face->corners[c]]];
	}
	if (place >= gouraud->count) {
		gouraud->count = place + 1;
	}
}

// Whether a textured face's dots are RGB codes, which a Gouraud table of one grey lights (model_view_t's light_tables).
static inline bool
_dots_rgb(uint16_t pmod)
{
	const uint32_t mode = pmod & MODEL_PMOD_MODE_MASK;

	return (mode == MODEL_PMOD_MODE_LOOKUP) || (mode == MODEL_PMOD_MODE_RGB);
}

// The CMDGRDA of a face's depth cue.
static uint16_t
_cue_grda(uint16_t key, const model_depth_cue_t *cue)
{
	// Only with fewer keys than levels, so fewer than 32: the shift is defined, and the last key's level isn't the
	// shift's (model_depth_cue_t's last_key_top).
	if (cue->last_key_top && (cue->range_log2 < cue->levels_log2) && (cue->range_log2 < SHADE_RULES_LEVELS_LOG2_MAX) &&
	    (((int64_t)key - cue->near) >= ((INT64_C(1) << cue->range_log2) - 1))) {
		const uint32_t top = (cue->levels_log2 < SHADE_RULES_LEVELS_LOG2_MAX) ? ((UINT32_C(1) << cue->levels_log2) - 1) :
		    UINT32_MAX;

		return (uint16_t)(cue->table + top);
	}

	return render_depth_shift_grda(key, cue->near, cue->range_log2, cue->levels_log2, cue->table);
}

// model_faces_draw through _rows_matrix's matrix.
static void
_faces_draw(const model_t *model, const model_view_t *view, const model_list_t *list, const fix16_mat43_t *matrix)
{
	const model_attribute_layout_t * const layout = model->layout;
	const model_point_t * const placed = view->placed;
	const bool shaded = (view->gouraud != NULL) && (model->normals != NULL);
	bool points_lit = false;
	bool drawn = false;
	uint16_t key = 0;
	fix16_t depth = 0;

	for (uint32_t k = 0; k < model->faces_count; k++) {
		const model_face_t * const face = (const model_face_t *)(const void *)_record(model->faces, k,
		    model->face_bytes);
		const uint8_t * const attribute = _record(model->attributes, k, model->attribute_bytes);
		const uint8_t options = attribute[layout->options_at];
		const model_depth_t rule = (model_depth_t)(options & layout->depth_mask);

		if ((rule == MODEL_DEPTH_PREVIOUS) && !drawn) {
			continue;
		}

		const model_point_t *corners[MODEL_CORNERS];
		fix16_t depths[MODEL_CORNERS];

		for (uint32_t c = 0; c < MODEL_CORNERS; c++) {
			corners[c] = &placed[face->corners[c]];
			depths[c] = corners[c]->view.z;
		}

		// A MODEL_DEPTH_PREVIOUS face takes the depth of the face drawn before it, so its key and, for the near
		// clip's fraction, the fraction under it.
		const fix16_t face_depth = (rule == MODEL_DEPTH_PREVIOUS) ? depth : model_face_depth(rule, depths);
		const uint16_t face_key = model_face_key(face_depth);
		const bool near_clip = (options & layout->near_clip) != 0;

		if (!model_depth_drawn(face_depth, near_clip, view)) {
			continue;
		}
		if (near_clip && (view->near_clip_window != NULL) && model_corners_outside(corners, view->near_clip_window)) {
			continue;
		}

		const bool both = (attribute[layout->plane_at] & layout->plane_double) != 0;
		const bool lit = ((options & layout->light) != 0) && (view->light != NULL);
		bool back = false;
		// The normal turned as the front test turns it, which a lit face's light takes too (polygon.md, "The rule",
		// #546).
		fix16_vec3_t normal = { 0 };

		if (!both || lit) {
			fix16_mat33_vec3_mul(&matrix->rotation, &face->normal, &normal);
			back = model_face_back(view->cull, &normal, &corners[0]->view);
		}
		if (back && !both) {
			continue;
		}

		key = face_key;
		depth = face_depth;
		drawn = true;

		uint16_t * const command = list->take(list->list, key);
		const uint16_t color = _word(attribute, layout->colr_at);
		const bool textured = (options & layout->texture) != 0;

		command[MODEL_WORD_CTRL] = _word(attribute, layout->ctrl_at);
		command[MODEL_WORD_PMOD] = _word(attribute, layout->pmod_at);
		command[MODEL_WORD_COLR] = (lit && !textured) ? light_level_turned_color(&normal, view->light, back, color) :
		    color;
		command[MODEL_WORD_GRDA] = _word(attribute, layout->grda_at);
		if (textured) {
			const uint8_t * const texture = _record(model->textures, _word(attribute, layout->texture_at),
			    model->texture_bytes);

			command[MODEL_WORD_SRCA] = _word(texture, model->texture_words_at);
			command[MODEL_WORD_SIZE] = _word(texture, model->texture_words_at + sizeof(uint16_t));
		}
		if (shaded && ((options & layout->gouraud) != 0)) {
			if (!points_lit) {
				_points_light(model, view, matrix);
				points_lit = true;
			}
			_face_shade(face, _word(attribute, layout->grda_at), view->gouraud);
		}
		if (((options & layout->depth_cue) != 0) && (view->depth_cue != NULL)) {
			const model_depth_cue_t * const cue = view->depth_cue;

			command[MODEL_WORD_PMOD] |= MODEL_PMOD_GOURAUD;
			command[MODEL_WORD_GRDA] = _cue_grda(key, cue);
		}
		// Over the depth cue's, by the option's rule.
		if (lit && textured && (view->light_tables != 0) && _dots_rgb(command[MODEL_WORD_PMOD])) {
			command[MODEL_WORD_PMOD] |= MODEL_PMOD_GOURAUD;
			command[MODEL_WORD_GRDA] = (uint16_t)(view->light_tables + light_level_turned(&normal, view->light, back));
		}
		for (uint32_t c = 0; c < MODEL_CORNERS; c++) {
			command[MODEL_WORD_XA + (c * MODEL_CORNER_WORDS)] = (uint16_t)corners[c]->x;
			command[MODEL_WORD_XA + (c * MODEL_CORNER_WORDS) + 1] = (uint16_t)corners[c]->y;
		}
		if (list->put != NULL) {
			list->put(list->list, command);
		}
	}
}

void
model_faces_draw(const model_t *model, const model_view_t *view, const model_list_t *list)
{
	fix16_mat43_t turned;

	_faces_draw(model, view, list, _rows_matrix(view, &turned));
}

void
model_draw(const model_t *model, const model_view_t *view, const model_list_t *list)
{
	fix16_mat43_t turned;
	const fix16_mat43_t * const matrix = _rows_matrix(view, &turned);

	_points_place(model, view, matrix);
	_faces_draw(model, view, list, matrix);
}
