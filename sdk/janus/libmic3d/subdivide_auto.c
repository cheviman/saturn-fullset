/**
 *    Name:         subdivide_auto.c
 *    Description:  The pieces libmic3d picks by itself (#959): how far a face's texture would slide on the screen for
 *                  want of perspective, by its sides' lengths and depths, how many pieces bring that under the limit,
 *                  and the copies of the textures cut in columns, whose places are liblayer2d's texture_cache (#904).
 *                  The pieces are drawn by render.c's _pipeline_subdivide (#147), which asks through subdivide.h.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stddef.h>

#include <cpu/divu.h>

#include "internal.h"
#include "level.h"
#include "mic3d/subdivide_auto.h"
#include "subdivide.h"

// A character's address is CMDSRCA's times 8, and it starts on 20H bytes (ST-013-R3 §6.5, p. 103).
#define CHARACTER_ADDRESS_SHIFT	3
#define CHARACTER_BOUNDARY	0x20

// The frames a copy whose texture changed waits to be made again: the one it changed in and the next, during whose
// render_end() the VDP1 can be drawing the list of the first.
#define CHANGED_FRAMES		2

// The longest side there is, in dots: the VDP1's coordinates, -1024 to 1023 (ST-013-R3 §6.7, p. 105).
#define SIDE_DOTS_MAX		2047
// The depths of a side are compared in 19 bits at most, so that the longest side's dots times one fits 31.
#define SIDE_DEPTH_MAX		(1U << 19)
// A sort list in 16ths: a corner's list says its depth to within one.
#define LIST_SHIFT		4

// _mesh_test's bound. Between two points of a sphere of radius R whose nearest depth is n, a side is (dx, dw) long,
// 2 R at most, and has d (|dx| + t |dw|) / n dots at most, d the dots of a unit at depth 1 and t how far off the axis
// they are for their depth. Its slide is no more than a quarter of them times |dw| / n, so d R^2 / n^2 times
// (t + sqrt(1 + t^2)) / 2, which is under 4 up to t = 3.9, 75 degrees off the axis. A mesh that passes is over 13 radii
// away at 8 dots, so where its sphere touches the view it is well inside those.
#define MESH_BOUND_SHIFT	2
// The radius and the depth in 256ths of a unit, whose squares times a limit fit 64 bits.
#define MESH_DEPTH_SHIFT	8

// A corner of a side, as the slide takes it.
typedef struct {
	int16_vec2_t point;
	// In front of the eye.
	fix16_t depth;
	// Before the first sort list, so it can have no screen point.
	bool before;
} side_end_t;

static bool _mesh_test(subdivide_auto_t *pieces, const mesh_t *mesh, const fix16_mat43_t *world_matrix);
static bool _face_test(const subdivide_auto_t *pieces, const faces_t *faces, uint32_t face, bool cut,
    texture_pieces_t *out, uint32_t *note);
static void _face_note(subdivide_auto_t *pieces, uint32_t texture, vdp1_cmdt_cm_t color_mode, uint32_t note);
static void _frame_end(subdivide_auto_t *pieces);

static inline bool _slides(uint32_t dots, uint32_t near, uint32_t far, uint32_t limit);
static uint32_t _side_pieces(const side_end_t *a, const side_end_t *b, uint32_t limit, uint32_t pieces_max);
static bool _pieces_fit(uint32_t units, uint32_t height, uint32_t bits, uint32_t columns, uint32_t rows);
static uint32_t _dot_bits_get(vdp1_cmdt_cm_t color_mode);
static bool _count_valid(uint32_t count);

static const struct subdivide_auto_ops _ops = {
	.mesh_test = _mesh_test,
	.face_test = _face_test,
	.face_note = _face_note,
	.frame_end = _frame_end
};

int
subdivide_auto_init(subdivide_auto_t *pieces, const subdivide_auto_config_t *config)
{
	assert(pieces != NULL);
	assert(config != NULL);

	*pieces = (subdivide_auto_t){
		.copy_max = (config->copy_max != 0) ? config->copy_max : UINT32_MAX,
		.limit = (config->limit != 0) ? config->limit : SUBDIVIDE_AUTO_LIMIT_DEFAULT,
		.columns_max = (config->columns_max != 0) ? config->columns_max : SUBDIVIDE_AUTO_PIECES_DEFAULT,
		.rows_max = (config->rows_max != 0) ? config->rows_max : SUBDIVIDE_AUTO_PIECES_DEFAULT,
		.changed_first = UINT32_MAX
	};

	if (!_count_valid(pieces->columns_max) || !_count_valid(pieces->rows_max) || (pieces->limit > SIDE_DOTS_MAX)) {
		return -1;
	}

	if (config->vram == NULL) {
		pieces->columns_max = 1;

		return 0;
	}

	const uint32_t kept_frames =
	    (config->kept_frames != 0) ? config->kept_frames : TEXTURE_CACHE_KEPT_FRAMES_DEFAULT;

	return texture_cache_init(&pieces->cache, config->vram, config->vram_size, config->records,
	    config->records_count, kept_frames);
}

void
render_subdivide_auto_set(subdivide_auto_t *pieces)
{
	__state.render->subdivide_auto = pieces;
	__state.render->subdivide_ops = &_ops;
}

void
subdivide_auto_changed(subdivide_auto_t *pieces, const void *vram, uint32_t size)
{
	const uint32_t first = (uint32_t)vram - VDP1_VRAM(0);
	const uint32_t end = first + size;

	pieces->changed_first = min(pieces->changed_first, first);
	pieces->changed_end = max(pieces->changed_end, end);

	if (pieces->columns_max == 1) {
		return;
	}

	// The copies of what changes: user holds the frame it did, plus one
	texture_cache_entry_t *held;

	for (held = texture_cache_above(&pieces->cache, NULL); held != NULL;
	     held = texture_cache_above(&pieces->cache, held)) {
		const uint32_t source = (held->key[0] >> 16) << CHARACTER_ADDRESS_SHIFT;

		if ((source < end) && ((source + held->size) > first)) {
			held->user = texture_cache_frame_get(&pieces->cache) + 1;
		}
	}
}

const subdivide_auto_stats_t *
subdivide_auto_stats_get(const subdivide_auto_t *pieces)
{
	return &pieces->stats;
}

static bool
_mesh_test(subdivide_auto_t *pieces, const mesh_t *mesh, const fix16_mat43_t *world_matrix)
{
	const render_t * const render = __state.render;

	if (render->camera_type != CAMERA_TYPE_PERSPECTIVE) {
		return false;
	}

	// List 0 starts at the near plane, and depth_offset is minus its share of the depths' span
	pieces->near_lists = (uint32_t)fix16_mul(render->sort_scale, -render->depth_offset) >> (16 - LIST_SHIFT);

	const fix16_t bound_radius = mesh->bound.radius;

	if (bound_radius <= MESH_BOUND_NONE) {
		return true;
	}

	const fix16_mat43_t * const view_matrix = render->view_matrix;
	const uint64_t radius =
	    ((uint64_t)(uint32_t)bound_radius * __level_scale_calculate(&world_matrix->rotation)) >> 16;
	const int64_t near =
	    -((int64_t)fix16_vec3_dot(&view_matrix->rotation.row[2], &mesh->bound.center) + view_matrix->translation.z) -
	    (int64_t)radius;

	if (near <= 0) {
		return true;
	}

	if (near >= render->subdivide_distance) {
		return false;
	}

	const uint64_t near_square = (uint64_t)(near >> MESH_DEPTH_SHIFT) * (uint64_t)(near >> MESH_DEPTH_SHIFT);
	const uint64_t radius_square = (radius >> MESH_DEPTH_SHIFT) * (radius >> MESH_DEPTH_SHIFT);
	const uint32_t dots = fix16_int32_to(render->screen_distance) + 1;

	return ((near_square * pieces->limit) < ((radius_square * dots) << MESH_BOUND_SHIFT));
}

static bool
_face_test(const subdivide_auto_t *pieces, const faces_t *faces, uint32_t face, bool cut, texture_pieces_t *out,
    uint32_t *note)
{
	const polygon_t * const polygon = &faces->polygons[face];
	const render_t * const render = __state.render;
	const uint32_t limit = pieces->limit;

	side_end_t corners[4];
	int32_t list_min = INT16_MAX;
	int32_t list_max = INT16_MIN;

	for (uint32_t k = 0; k < 4; k++) {
		const uint32_t index = polygon->indices.p[k];
		const int32_t list = faces->depth_values[index].z;

		corners[k].point = faces->screen_points[index].point;
		corners[k].before = (list < 0);
		list_min = min(list_min, list);
		list_max = max(list_max, list);
	}

	// Most faces are told apart here, by what is worked out already: no side is longer than the box they are in, and
	// a corner's depth is within a list of its own. The lists are all the same share of a depth, so of the ratio of two
	if (!cut) {
		int32_t x_min = corners[0].point.x;
		int32_t x_max = x_min;
		int32_t y_min = corners[0].point.y;
		int32_t y_max = y_min;

		for (uint32_t k = 1; k < 4; k++) {
			x_min = min(x_min, corners[k].point.x);
			x_max = max(x_max, corners[k].point.x);
			y_min = min(y_min, corners[k].point.y);
			y_max = max(y_max, corners[k].point.y);
		}

		const uint32_t dots = max(x_max - x_min, y_max - y_min);
		const uint32_t near = pieces->near_lists + ((uint32_t)list_min << LIST_SHIFT);
		const uint32_t far = pieces->near_lists + ((uint32_t)(list_max + 1) << LIST_SHIFT) + 1;

		if (!_slides(dots, near, far, limit)) {
			return false;
		}
	}

	const fix16_mat43_t * const view_matrix = render->view_matrix;
	const fix16_vec3_t * const points = render->mesh->points;

	fix16_t nearest = INT32_MAX;

	for (uint32_t k = 0; k < 4; k++) {
		const fix16_t z =
		    fix16_vec3_dot(&view_matrix->rotation.row[2], &points[polygon->indices.p[k]]) + view_matrix->translation.z;

		corners[k].depth = -z;
		nearest = min(nearest, -z);
	}

	if (nearest >= render->subdivide_distance) {
		return false;
	}

	// The character's columns go from A to B and from D to C, its rows from A to D and from B to C (ST-013-R3 §7.6,
	// p. 124)
	const attribute_t * const attribute = &faces->attributes[face];
	const uint32_t columns_max = attribute->draw_mode.end_code_disable ? pieces->columns_max : 1;

	uint32_t columns = _side_pieces(&corners[0], &corners[1], limit, columns_max);
	uint32_t rows = _side_pieces(&corners[0], &corners[3], limit, pieces->rows_max);

	columns = max(columns, _side_pieces(&corners[3], &corners[2], limit, columns_max));
	rows = max(rows, _side_pieces(&corners[1], &corners[2], limit, pieces->rows_max));

	// The most the character can be cut in: pieces of whole characters
	const texture_t * const texture = &faces->textures[attribute->texture_slot];
	const uint32_t units = (texture->size >> SIZE_WIDTH_SHIFT) & SIZE_WIDTH_MASK;
	const uint32_t height = texture->size & SIZE_HEIGHT_MASK;
	const uint32_t bits = _dot_bits_get(attribute->draw_mode.color_mode);

	while ((columns > 1) && !_pieces_fit(units, height, bits, columns, 1)) {
		columns >>= 1;
	}
	while ((rows > 1) && !_pieces_fit(units, height, bits, columns, rows)) {
		rows >>= 1;
	}

	if ((columns * rows) <= 1) {
		return false;
	}

	uint32_t vram_index = texture->vram_index;

	if (columns > 1) {
		const uint32_t key = ((uint32_t)texture->vram_index << 16) | texture->size;
		const texture_cache_entry_t * const held =
		    texture_cache_peek(&pieces->cache, key, (columns << 8) | bits, 0);

		if ((held == NULL) || (held->user != 0)) {
			*note = SUBDIVIDE_NOTE_ASK | columns;

			return false;
		}

		*note = (uint32_t)(held - pieces->cache.records) + 1;
		vram_index = TEXTURE_VRAM_INDEX((uint32_t)held->vram);
	}

	const uint32_t piece_units = units / columns;
	const uint32_t piece_height = height / rows;

	out->vram_index = vram_index;
	out->size = TEXTURE_SIZE(piece_units * SIZE_WIDTH_UNIT, piece_height);
	out->stride = (piece_units * bits * piece_height) >> CHARACTER_ADDRESS_SHIFT;
	out->columns = columns;
	out->rows = rows;

	return true;
}

static void
_face_note(subdivide_auto_t *pieces, uint32_t texture, vdp1_cmdt_cm_t color_mode, uint32_t note)
{
	if ((note & SUBDIVIDE_NOTE_ASK) == 0) {
		texture_cache_use(&pieces->cache, &pieces->cache.records[note - 1]);

		return;
	}

	const uint32_t shape = ((note & ~SUBDIVIDE_NOTE_ASK) << 8) | color_mode;

	for (uint32_t i = 0; i < pieces->asks_count; i++) {
		if ((pieces->asks[i].texture == texture) && (pieces->asks[i].shape == shape)) {
			return;
		}
	}

	if (pieces->asks_count < SUBDIVIDE_AUTO_ASKS_COUNT) {
		pieces->asks[pieces->asks_count].texture = texture;
		pieces->asks[pieces->asks_count].shape = shape;
		pieces->asks_count++;
	}
}

// The copies the frame's faces asked for, in the order they did. No list in flight reads what is written: a place is
// free, or the faces of its last copy were drawn whole in the last frame.
static void
_frame_end(subdivide_auto_t *pieces)
{
	texture_cache_t * const cache = &pieces->cache;
	subdivide_auto_stats_t * const stats = &pieces->stats;

	*stats = (subdivide_auto_stats_t){ .asked = pieces->asks_count };

	for (uint32_t i = 0; i < pieces->asks_count; i++) {
		const uint32_t key = pieces->asks[i].texture;
		const uint32_t columns = pieces->asks[i].shape >> 8;
		const vdp1_cmdt_cm_t color_mode = (vdp1_cmdt_cm_t)(pieces->asks[i].shape & 0xFF);
		const uint32_t bits = _dot_bits_get(color_mode);

		const texture_t texture = {
			.vram_index = (uint16_t)(key >> 16),
			.size = (uint16_t)key
		};
		const uint32_t size =
		    ((texture.size >> SIZE_WIDTH_SHIFT) & SIZE_WIDTH_MASK) * bits * (texture.size & SIZE_HEIGHT_MASK);
		const uint32_t source = (uint32_t)texture.vram_index << CHARACTER_ADDRESS_SHIFT;

		if (((source < pieces->changed_end) && ((source + size) > pieces->changed_first)) ||
		    ((stats->copied != 0) && ((stats->copied_bytes + size) > pieces->copy_max))) {
			stats->delayed++;
			continue;
		}

		texture_cache_entry_t *held = texture_cache_find(cache, key, (columns << 8) | bits, 0);

		if (held != NULL) {
			// Another colour mode's of as many bits made it above
			if (held->user == 0) {
				continue;
			}

			// One whose texture changed is made again in its place, once the last list that can have drawn it, the
			// frame's it changed in, isn't being drawn
			if ((texture_cache_frame_get(cache) - (held->user - 1)) < CHANGED_FRAMES) {
				stats->delayed++;
				continue;
			}
		} else {
			held = texture_cache_add(cache, key, (columns << 8) | bits, 0, size);
		}

		if (held == NULL) {
			stats->no_room++;
			continue;
		}

		texture_pieces_t made;

		(void)tlist_pieces_make(&made, &texture, color_mode, columns, 1, (vdp1_vram_t)held->vram);
		held->user = 0;
		stats->copied++;
		stats->copied_bytes += size;
	}

	stats->bytes_used = cache->bytes_used;

	pieces->asks_count = 0;
	pieces->changed_first = UINT32_MAX;
	pieces->changed_end = 0;

	if (pieces->columns_max > 1) {
		texture_cache_frame_next(cache);
	}
}

// Whether a texture slides more than limit dots along a side of so many dots, whose ends are near and far in front of
// the eye. A dot of it at t of the side, from the near end, is drawn t of the way, and perspective puts it at
// t r / (1 + t (r - 1)), r = far / near: they are farthest apart, (sqrt(r) - 1) / (sqrt(r) + 1) of the side, at
// t = 1 / (sqrt(r) + 1). dots (sqrt(r) - 1) > limit (sqrt(r) + 1) is far (dots - limit)^2 > near (dots + limit)^2, with
// neither root nor division.
static inline bool __always_inline
_slides(uint32_t dots, uint32_t near, uint32_t far, uint32_t limit)
{
	if (dots <= limit) {
		return false;
	}

	const uint32_t less = dots - limit;
	const uint32_t more = dots + limit;

	return (((uint64_t)far * (less * less)) > ((uint64_t)near * (more * more)));
}

// The pieces a side is cut in, the fewest of 1, 2, 4 and 8, pieces_max at most, whose nearest one slides no more than
// limit: it is the one that slides most, being the longest and the one whose ends' depths differ the most times.
// n pieces are cut evenly in space, so the nearest goes from near to near + (far - near) / n, and has
// far / (n near + far - near) of the side's dots.
static uint32_t
_side_pieces(const side_end_t *a, const side_end_t *b, uint32_t limit, uint32_t pieces_max)
{
	const render_t * const render = __state.render;
	const bool swapped = (a->depth > b->depth);
	const side_end_t * const near_end = swapped ? b : a;
	const side_end_t * const far_end = swapped ? a : b;

	uint32_t near = near_end->depth;
	uint32_t far = far_end->depth;
	uint32_t dots;

	if (far_end->depth <= render->near) {
		return 1;
	}

	if (near_end->before || far_end->before || (near_end->depth < render->near)) {
		// What is before the near plane isn't drawn, and has no place on the screen: the part that is seen has as many
		// dots as the screen is wide, at most
		near = max(near_end->depth, render->near);
		dots = 2 * render->clip_x;
	} else {
		const uint32_t dx = abs(a->point.x - b->point.x);
		const uint32_t dy = abs(a->point.y - b->point.y);

		dots = min(max(dx, dy), (uint32_t)SIDE_DOTS_MAX);
	}

	while (far >= SIDE_DEPTH_MAX) {
		near >>= 2;
		far >>= 2;
	}

	if (!_slides(dots, near, far, limit)) {
		return 1;
	}

	uint32_t count;

	for (count = 2; count < pieces_max; count *= 2) {
		cpu_divu_32_32_set(dots * far, (count * near) + (far - near));

		const uint32_t piece_far = near + ((far - near) / count);

		if (!_slides(cpu_divu_quotient_get(), near, piece_far, limit)) {
			break;
		}
	}

	return min(count, pieces_max);
}

// Whether a character so many times 8 dots wide can be cut in that many pieces: each of whole units and rows, and
// starting where a character can.
static bool
_pieces_fit(uint32_t units, uint32_t height, uint32_t bits, uint32_t columns, uint32_t rows)
{
	if (((units & (columns - 1)) != 0) || ((height & (rows - 1)) != 0)) {
		return false;
	}

	// 8 dots of so many bits are as many bytes
	return ((((units / columns) * bits * (height / rows)) % CHARACTER_BOUNDARY) == 0);
}

// The bits of a dot (ST-013-R3 §8.3, the color mode bits, p. 147).
static uint32_t
_dot_bits_get(vdp1_cmdt_cm_t color_mode)
{
	switch (color_mode) {
	case VDP1_CMDT_CM_CB_16:
	case VDP1_CMDT_CM_CLUT_16:
		return 4;
	case VDP1_CMDT_CM_RGB_32768:
		return 16;
	default:
		return 8;
	}
}

static bool
_count_valid(uint32_t count)
{
	return ((count != 0) && (count <= SUBDIVIDE_AUTO_PIECES_MAX) && ((count & (count - 1)) == 0));
}
