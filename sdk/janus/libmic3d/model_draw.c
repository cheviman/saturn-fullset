/**
 *    Name:         model_draw.c
 *    Description:  A model of points and faces drawn through a matrix into the caller's command list (#586): what
 *                  mic3d/model_draw.h states, walked face by face
 *    Version:      0.2.0
 *    Created:      09-12-2026
 *    Modified:     15-12-2026 (0.2.0: the limits by model_depth_drawn, the near-clip faces' corners against
 *                  near_clip_window, #543, #545)
 *                  09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Nothing here reads or writes libmic3d's state (render.c's, light.c's): a program that draws with
 *    render_mesh_xform alone doesn't link this file, and one that draws models alone needs no mic3d_init.
 */

#include <stddef.h>
#include <stdint.h>

#include <gamemath/fix16/fix16_mat43.h>
#include <gamemath/math3d.h>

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

void
model_points_place(const model_t *model, const model_view_t *view)
{
	const fix16_t distance = view->distance_whole ? (fix16_t)(view->distance & ~(fix16_t)MODEL_FIX16_FRACTION) :
	    view->distance;

	for (uint32_t k = 0; k < model->points_count; k++) {
		model_point_t * const point = &view->placed[k];

		fix16_mat43_pos3_mul(view->matrix, &model->points[k], &point->view);

		if (view->projection == MODEL_PROJECTION_PERSPECTIVE) {
			xform_t screen;

			math3d_view_point_project(distance, &point->view, &screen);
			point->x = screen.screen_point.x;
			point->y = screen.screen_point.y;
		} else {
			point->x = model_shift_coord(point->view.x);
			point->y = model_shift_coord(point->view.y);
		}
	}
}

void
model_draw(const model_t *model, const model_view_t *view, const model_list_t *list)
{
	const model_attribute_layout_t * const layout = model->layout;
	const model_point_t * const placed = view->placed;
	// The light into the model's axes: component k is the rotation's column k dotted with the light
	// (light_level_one_color's turn, the rotation transposed), worked out for each lit face from the same matrix.
	fix16_mat33_t turn = view->matrix->rotation;
	bool drawn = false;
	uint16_t key = 0;
	fix16_t depth = 0;

	fix16_mat33_inplace_transpose(&turn);

	model_points_place(model, view);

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

		if (!both || lit) {
			fix16_vec3_t normal;

			fix16_mat33_vec3_mul(&view->matrix->rotation, &face->normal, &normal);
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

		command[MODEL_WORD_CTRL] = _word(attribute, layout->ctrl_at);
		command[MODEL_WORD_PMOD] = _word(attribute, layout->pmod_at);
		command[MODEL_WORD_COLR] = lit ? light_level_one_color(&turn, view->light, &face->normal, back, color) : color;
		command[MODEL_WORD_GRDA] = _word(attribute, layout->grda_at);
		if ((options & layout->texture) != 0) {
			const uint8_t * const texture = _record(model->textures, _word(attribute, layout->texture_at),
			    model->texture_bytes);

			command[MODEL_WORD_SRCA] = _word(texture, model->texture_words_at);
			command[MODEL_WORD_SIZE] = _word(texture, model->texture_words_at + sizeof(uint16_t));
		}
		if (((options & layout->depth_cue) != 0) && (view->depth_cue != NULL)) {
			const model_depth_cue_t * const cue = view->depth_cue;

			command[MODEL_WORD_PMOD] |= MODEL_PMOD_GOURAUD;
			command[MODEL_WORD_GRDA] = render_depth_shift_grda(key, cue->near, cue->range_log2, cue->levels_log2,
			    cue->table);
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
