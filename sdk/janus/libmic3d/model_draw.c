/**
 *    Name:         model_draw.c
 *    Description:  A model of points and faces drawn through a matrix into the caller's command list (#586): what
 *                  mic3d/model_draw.h states, walked face by face
 *    Version:      0.8.0
 *    Created:      09-12-2026
 *    Modified:     29-12-2026 (0.8.0: a face with the near clip bit left out for one corner outside a window,
 *                  near_clip_within, #1056)
 *                  25-12-2026 (0.7.0: a part of the faces at a time, first their sides, then their depths and limits, then
 *                  the commands in a row, each word written once; the points' perspective in the SH-2's assembly, #1044)
 *                  25-12-2026 (0.6.0: a lit face with a texture, #508, a depth cue's last key, #626, and the faces from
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

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/divu.h>
#if defined(__sh__)
#include <cpu/map.h>
#endif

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

// Adds a coordinate on the screen to a mask whose bits under _FAR_MASK are 0 while every one added is in
// -MODEL_PLACED_REACH to MODEL_PLACED_REACH - 1.
#define _FAR_ADD(mask, coord)	((mask) | ((uint32_t)(int32_t)(coord) + MODEL_PLACED_REACH))
#define _FAR_MASK		(~((2U * MODEL_PLACED_REACH) - 1U))

#if defined(__sh__)
// _points_place's perspective, count points or more than 0: some 90 cycles a point where GCC's took 112 on the native,
// and the reach's test within them (#1044). The matrix's rows with their translations in the order they are needed,
// z's, x's, y's, so that one register walks them; the divider's three words are written with z worked out and its
// quotient read after x and y are, as in the C below (#928).
static uint32_t __attribute__((noinline))
_points_perspective(const fix16_t rows[12], const fix16_vec3_t *from, model_point_t *point, uint32_t count, fix16_t distance,
    fix16_t least_z)
{
	uint32_t far = 0;
	uint32_t dh;
	uint32_t dl;
	fix16_t high;
	fix16_t x;
	fix16_t y;
	fix16_t z;

	_Static_assert(((DVDNTH - DVSR) == 16) && ((DVDNTL - DVSR) == 20), "the divider's words aren't where the code has them");
	cpu_divu_fix16_split(distance, &dh, &dl);

	__asm__ volatile (
	    "1:\n"
	    "\tclrmac\n"
	    "\tmac.l @%[rows]+, @%[from]+\n"
	    "\tmac.l @%[rows]+, @%[from]+\n"
	    "\tmac.l @%[rows]+, @%[from]+\n"
	    "\tmov.l @%[rows]+, %[y]\n"
	    "\tadd #-12, %[from]\n"
	    "\tsts mach, %[high]\n"
	    "\tsts macl, %[z]\n"
	    "\txtrct %[high], %[z]\n"
	    "\tadd %[y], %[z]\n"
	    "\tclrmac\n"
	    "\tcmp/ge %[least_z], %[z]\n"
	    "\tbf 3f\n"
	    "2:\n"
	    "\tmov.l %[z], @%[dvsr]\n"
	    "\tmov.l %[dh], @(16, %[dvsr])\n"
	    "\tmov.l %[dl], @(20, %[dvsr])\n"
	    "\tmac.l @%[rows]+, @%[from]+\n"
	    "\tmac.l @%[rows]+, @%[from]+\n"
	    "\tmac.l @%[rows]+, @%[from]+\n"
	    "\tmov.l @%[rows]+, %[y]\n"
	    "\tadd #-12, %[from]\n"
	    "\tsts mach, %[high]\n"
	    "\tsts macl, %[x]\n"
	    "\txtrct %[high], %[x]\n"
	    "\tadd %[y], %[x]\n"
	    "\tclrmac\n"
	    "\tmac.l @%[rows]+, @%[from]+\n"
	    "\tmac.l @%[rows]+, @%[from]+\n"
	    "\tmac.l @%[rows]+, @%[from]+\n"
	    "\tmov.l %[z], @(8, %[point])\n"
	    "\tmov.l @%[rows]+, %[high]\n"
	    "\tsts mach, %[z]\n"
	    "\tsts macl, %[y]\n"
	    "\txtrct %[z], %[y]\n"
	    "\tadd %[high], %[y]\n"
	    "\tmov.l %[x], @%[point]\n"
	    "\tadd #-48, %[rows]\n"
	    "\tmov.l %[y], @(4, %[point])\n"
	    "\tmov.l @(20, %[dvsr]), %[z]\n"
	    "\tdt %[count]\n"
	    "\tdmuls.l %[z], %[x]\n"
	    "\tnop\n"
	    "\tsts mach, %[x]\n"
	    "\tdmuls.l %[z], %[y]\n"
	    "\tnop\n"
	    "\tsts mach, %[y]\n"
	    // x's low word over y's: the point's last longword.
	    "\tswap.w %[y], %[high]\n"
	    "\txtrct %[x], %[high]\n"
	    "\tadd %[reach], %[x]\n"
	    "\tor %[x], %[far]\n"
	    "\tadd %[reach], %[y]\n"
	    "\tor %[y], %[far]\n"
	    "\tmov.l %[high], @(12, %[point])\n"
	    "\tbf.s 1b\n"
	    "\tadd #16, %[point]\n"
	    "\tbra 4f\n"
	    "\tnop\n"
	    "3:\n"
	    "\tbra 2b\n"
	    "\tmov %[least_z], %[z]\n"
	    "4:\n"
	    : [rows] "+r" (rows), [from] "+r" (from), [point] "+r" (point), [count] "+r" (count), [far] "+r" (far),
	      [high] "=&r" (high), [x] "=&r" (x), [y] "=&r" (y), [z] "=&r" (z)
	    : [dh] "r" (dh), [dl] "r" (dl), [least_z] "r" (least_z), [reach] "r" (MODEL_PLACED_REACH),
	      [dvsr] "r" (CPU(DVSR))
	    : "mach", "macl", "t", "memory");

	return far;
}
#else
static uint32_t
_points_perspective(const fix16_t rows[12], const fix16_vec3_t *from, model_point_t *point, uint32_t count, fix16_t distance,
    fix16_t least_z)
{
	uint32_t far = 0;

	for (; count != 0; count--, point++, from++) {
		fix16_t z = _row_place((const fix16_vec3_t *)(const void *)&rows[0], rows[3], from);

		if (z < least_z) {
			z = least_z;
		}
		cpu_divu_fix16_set(distance, z);
		point->view.x = _row_place((const fix16_vec3_t *)(const void *)&rows[4], rows[7], from);
		point->view.y = _row_place((const fix16_vec3_t *)(const void *)&rows[8], rows[11], from);
		point->view.z = z;

		const fix16_t scale = cpu_divu_quotient_get();

		point->x = (int16_t)fix16_high_mul(scale, point->view.x);
		point->y = (int16_t)fix16_high_mul(scale, point->view.y);
		far = _FAR_ADD(_FAR_ADD(far, point->x), point->y);
	}

	return far;
}
#endif

// model_points_place through _rows_matrix's matrix.
static bool
_points_place(const model_t *model, const model_view_t *view, const fix16_mat43_t *matrix)
{
	const fix16_vec3_t *from = model->points;
	model_point_t *point = view->placed;
	uint32_t far = 0;

	if (view->projection != MODEL_PROJECTION_PERSPECTIVE) {
		const model_point_t * const end = &point[model->points_count];

		for (; point != end; point++, from++) {
			fix16_mat43_pos3_mul(matrix, from, &point->view);
			point->x = model_shift_coord(point->view.x);
			point->y = model_shift_coord(point->view.y);
			far = _FAR_ADD(_FAR_ADD(far, point->x), point->y);
		}
	} else if (model->points_count != 0) {
		const fix16_vec3_t * const row = matrix->rotation.row;
		// math3d_view_point_project's division and products, z first: the divider works the scale out, 39 cycles
		// (SH7604 hardware manual, section 10.3, p. 293), while the CPU turns x and y (#928).
		const fix16_t rows[12] = {
			row[2].x, row[2].y, row[2].z, matrix->translation.z,
			row[0].x, row[0].y, row[0].z, matrix->translation.x,
			row[1].x, row[1].y, row[1].z, matrix->translation.y
		};

		// No least z is the least number, which no z is under.
		far = _points_perspective(rows, from, point, model->points_count, view->distance_whole ?
		    (fix16_t)(view->distance & ~(fix16_t)MODEL_FIX16_FRACTION) : view->distance,
		    (view->least_z != 0) ? view->least_z : INT32_MIN);
	}

	return (far & _FAR_MASK) != 0;
}

bool
model_points_place(const model_t *model, const model_view_t *view)
{
	fix16_mat43_t turned;

	return _points_place(model, view, _rows_matrix(view, &turned));
}

// The levels of count points from first on, from its normal and the light turned into the model's axes (model_gouraud_t). matrix is
// _rows_matrix's, so its transpose is the turn back, which a view with its rotation given transposed holds already.
static void __attribute__((noinline))
_points_light(const model_t *model, const model_view_t *view, const fix16_mat43_t *matrix, uint32_t first,
    uint32_t count)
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

	const fix16_vec3_t *normal = &model->normals[first];
	uint8_t *level = &gouraud->levels[first];

	for (; count != 0; count--) {
		*level++ = (uint8_t)light_level_one(fix16_vec3_inline_dot(&light, normal++), false);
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
	uint16_t * const words = &gouraud->tables[place * MODEL_DEPTH_CUE_TABLE_WORDS];
	const uint16_t * const colors = gouraud->colors;
	const uint8_t * const levels = gouraud->levels;

	words[0] = colors[levels[face->corners[0]]];
	words[1] = colors[levels[face->corners[1]]];
	words[2] = colors[levels[face->corners[2]]];
	words[3] = colors[levels[face->corners[3]]];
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

// The faces whose tests are done in a row before any of them is drawn: loops small enough for the SH-2's registers, where
// the one that draws isn't, and a call for all of them (#1044). It is a part's faces, whose count is known before their
// commands get their places. A choice: 960 bytes of the stack.
#define _SEEN_MAX	MODEL_PART_FACES

// A corner's x and y, which are in a command the same way: one read or write on the bus for the two (model_take_t's words
// are on a longword).
typedef uint32_t __attribute__((may_alias)) _corner_t;
_Static_assert(offsetof(model_point_t, y) == (offsetof(model_point_t, x) + sizeof(int16_t)), "y doesn't follow x");

static inline int16_t
_corner_x(_corner_t corner)
{
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
	return (int16_t)(corner >> 16);
#else
	return (int16_t)corner;
#endif
}

static inline int16_t
_corner_y(_corner_t corner)
{
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
	return (int16_t)corner;
#else
	return (int16_t)(corner >> 16);
#endif
}

// A face its side left in, with what its tests read: its corners are drawn from here.
typedef struct {
	const model_face_t *face;
	// NULL: the limits leave it out.
	const uint8_t *attribute;
	// The normal turned as the front test turns it, of a face drawn from one side: a lit one's light takes it too
	// (polygon.md, "The rule", #546).
	fix16_vec3_t normal;
	_corner_t corners[MODEL_CORNERS];
	fix16_t depth;
} _seen_t;

// What the walk through a model's faces needs: the cull's rule as one sum of products, and the depths kept.
typedef struct {
	const model_t *model;
	const model_view_t *view;
	const fix16_mat33_t *rotation;
	// MODEL_CULL_NORMAL_POINT: the points, each corner A's. MODEL_CULL_NORMAL_Z: (0, 0, 1) for every face, whose
	// product with the normal is its z.
	const model_point_t *points;
	uint32_t corner_mask;
	// _keys_drawn's.
	uint32_t key_first;
	uint32_t keys;
} _walk_t;

static const model_point_t _along_z = { .view = { 0, 0, 1 } };

// The normal turned by the rotation into turned, each component a row's dot (fix16_mat33_vec3_mul's), and whether its
// product with the point is 0 or more, the 64-bit sum of the three: a face's back is seen (model_face_back's).
static inline bool __attribute__((always_inline))
_normal_back(const fix16_mat33_t *rotation, const fix16_vec3_t *normal, const fix16_vec3_t *point, fix16_vec3_t *turned)
{
#if defined(__sh__)
	int32_t high;
	uint32_t low;

	// The normal walked again for each row, and the turned one read back for the last sum: a store and a read of the
	// cache cost less than a DMULS.L and its 64-bit addition for each component.
	__asm__ ("clrmac\n"
	         "\tmac.l @%[row]+, @%[normal]+\n"
	         "\tmac.l @%[row]+, @%[normal]+\n"
	         "\tmac.l @%[row]+, @%[normal]+\n"
	         "\tadd #-12, %[normal]\n"
	         "\tsts mach, %[high]\n"
	         "\tsts macl, %[low]\n"
	         "\txtrct %[high], %[low]\n"
	         "\tclrmac\n"
	         "\tmac.l @%[row]+, @%[normal]+\n"
	         "\tmov.l %[low], @%[turned]\n"
	         "\tmac.l @%[row]+, @%[normal]+\n"
	         "\tmac.l @%[row]+, @%[normal]+\n"
	         "\tadd #-12, %[normal]\n"
	         "\tsts mach, %[high]\n"
	         "\tsts macl, %[low]\n"
	         "\txtrct %[high], %[low]\n"
	         "\tclrmac\n"
	         "\tmac.l @%[row]+, @%[normal]+\n"
	         "\tmov.l %[low], @(4, %[turned])\n"
	         "\tmac.l @%[row]+, @%[normal]+\n"
	         "\tmac.l @%[row]+, @%[normal]+\n"
	         "\tsts mach, %[high]\n"
	         "\tsts macl, %[low]\n"
	         "\txtrct %[high], %[low]\n"
	         "\tclrmac\n"
	         "\tmov.l %[low], @(8, %[turned])\n"
	         "\tmac.l @%[point]+, @%[turned]+\n"
	         "\tmac.l @%[point]+, @%[turned]+\n"
	         "\tmac.l @%[point]+, @%[turned]+\n"
	         "\tsts mach, %[high]\n"
	    : [row] "+r" (rotation), [normal] "+r" (normal), [point] "+r" (point), [turned] "+r" (turned),
	      [high] "=&r" (high), [low] "=&r" (low)
	    :
	    : "mach", "macl", "memory");

	return high >= 0;
#else
	fix16_mat33_vec3_mul(rotation, normal, turned);

	return model_face_back(MODEL_CULL_NORMAL_POINT, turned, point);
#endif
}

// The faces from first on that aren't left out by their side: how many.
static uint32_t __attribute__((noinline))
_faces_seen(const _walk_t *walk, uint32_t first, uint32_t count, _seen_t *seen)
{
	const model_t * const model = walk->model;
	const uint32_t face_bytes = model->face_bytes;
	const uint32_t attribute_bytes = model->attribute_bytes;
	const uint32_t plane_at = model->layout->plane_at;
	const uint32_t plane_double = model->layout->plane_double;
	const uint8_t *at = _record(model->faces, first, face_bytes);
	const uint8_t *plane = _record(model->attributes, first, attribute_bytes) + plane_at;
	const uint32_t corner_mask = walk->corner_mask;
	const fix16_mat33_t * const rotation = walk->rotation;
	const model_point_t * const points = walk->points;
	_seen_t *next = seen;

	for (; count != 0; count--, at += face_bytes, plane += attribute_bytes) {
		const model_face_t * const face = (const model_face_t *)(const void *)at;

		if (((*plane & plane_double) == 0) &&
		    _normal_back(rotation, &face->normal, &points[face->corners[0] & corner_mask].view, &next->normal)) {
			continue;
		}
		next->face = face;
		next->attribute = plane - plane_at;
		next++;
	}

	return (uint32_t)(next - seen);
}

// The keys a face without the near clip bit is drawn with, model_depth_drawn's rule worked out once a model: the first,
// and how many from it on.
static uint32_t
_keys_drawn(const model_view_t *view, uint32_t *first)
{
	const int64_t near = model_near_limit(view, false);
	const int64_t far = view->far >> MODEL_FIX16_SHIFT;
	const int32_t from = (near <= 0) ? 0 : (int32_t)((near + MODEL_FIX16_FRACTION) >> MODEL_FIX16_SHIFT);
	const int32_t to = (far > UINT16_MAX) ? UINT16_MAX : ((far < 0) ? -1 : (int32_t)far);

	*first = (uint32_t)from;

	return (to >= from) ? ((uint32_t)(to - from) + 1) : 0;
}

// Whether a face with the near clip bit is drawn: by its depth, and by its corners.
static bool __attribute__((noinline))
_near_clip_drawn(fix16_t depth, const model_view_t *view, const model_point_t *const corners[MODEL_CORNERS])
{
	if (!model_depth_drawn(depth, true, view)) {
		return false;
	}

	if ((view->near_clip_window != NULL) && model_corners_outside(corners, view->near_clip_window)) {
		return false;
	}

	return (view->near_clip_within == NULL) || model_corners_within(corners, view->near_clip_within);
}

// The depth a MODEL_DEPTH_PREVIOUS face takes when no face before it was drawn in its row: the nearest one's before the
// row, walked back to. False: none is drawn before it, so it isn't either. Only a face with its own depth is looked for:
// one that took another's left it as it was.
static bool __attribute__((noinline))
_depth_before(const _walk_t *walk, uint32_t first, fix16_t *depth)
{
	const model_attribute_layout_t * const layout = walk->model->layout;
	const model_point_t * const placed = walk->view->placed;
	_seen_t seen;

	while (first-- > 0) {
		if (_faces_seen(walk, first, 1, &seen) == 0) {
			continue;
		}

		const uint8_t options = seen.attribute[layout->options_at];
		const model_depth_t rule = (model_depth_t)(options & layout->depth_mask);
		const model_point_t * const corners[MODEL_CORNERS] = {
			&placed[seen.face->corners[0]], &placed[seen.face->corners[1]], &placed[seen.face->corners[2]],
			&placed[seen.face->corners[3]]
		};
		const fix16_t depths[MODEL_CORNERS] = {
			corners[0]->view.z, corners[1]->view.z, corners[2]->view.z, corners[3]->view.z
		};
		const fix16_t own = model_face_depth(rule, depths);

		if ((rule != MODEL_DEPTH_PREVIOUS) && (((options & layout->near_clip) == 0) ?
		    ((model_face_key(own) - walk->key_first) < walk->keys) : _near_clip_drawn(own, walk->view, corners))) {
			*depth = own;
			return true;
		}
	}

	return false;
}

// The mean of a face's four depths, model_face_depth's: with the four of them from 0 to 1FFFFFFFH, a point's within 8192
// units before the eye, the sum fits 32 bits.
#define _MEAN_FITS	0x20000000U

static inline fix16_t __attribute__((always_inline))
_depth_mean(fix16_t a, fix16_t b, fix16_t c, fix16_t d)
{
	if (((uint32_t)a | (uint32_t)b | (uint32_t)c | (uint32_t)d) < _MEAN_FITS) {
		return (fix16_t)((uint32_t)(a + b + c + d) >> 2);
	}

	return (fix16_t)(((int64_t)a + b + c + d) >> 2);
}

// The seen faces' depths and corners, and which of them the limits leave in: how many. What a face doesn't need is kept
// off the stack, each write of which is one on the bus.
static uint32_t __attribute__((noinline))
_faces_keep(const _walk_t *walk, uint32_t first, _seen_t *seen, uint32_t count)
{
	const model_attribute_layout_t * const layout = walk->model->layout;
	const uint32_t options_at = layout->options_at;
	const uint32_t depth_mask = layout->depth_mask;
	const uint32_t near_clip = layout->near_clip;
	const model_point_t * const placed = walk->view->placed;
	const uint32_t key_first = walk->key_first;
	const uint32_t keys = walk->keys;
	const _seen_t * const start = seen;
	uint32_t kept = count;

	for (; count != 0; count--, seen++) {
		const uint16_t * const corner = seen->face->corners;
		const uint32_t options = seen->attribute[options_at];
		const model_depth_t rule = (model_depth_t)(options & depth_mask);
		const model_point_t * const a = &placed[corner[0]];
		const model_point_t * const b = &placed[corner[1]];
		const model_point_t * const c = &placed[corner[2]];
		const model_point_t * const d = &placed[corner[3]];
		fix16_t depth;

		seen->corners[0] = *(const _corner_t *)(const void *)&a->x;
		seen->corners[1] = *(const _corner_t *)(const void *)&b->x;
		seen->corners[2] = *(const _corner_t *)(const void *)&c->x;
		seen->corners[3] = *(const _corner_t *)(const void *)&d->x;

		if (rule == MODEL_DEPTH_MEAN) {
			depth = _depth_mean(a->view.z, b->view.z, c->view.z, d->view.z);
		} else if (rule != MODEL_DEPTH_PREVIOUS) {
			const fix16_t depths[MODEL_CORNERS] = { a->view.z, b->view.z, c->view.z, d->view.z };

			depth = model_face_depth(rule, depths);
		} else {
			// A MODEL_DEPTH_PREVIOUS face takes the depth of the face drawn before it, so its key and, for the near
			// clip's fraction, the fraction under it.
			const _seen_t *before = seen;

			while ((before != start) && (before[-1].attribute == NULL)) {
				before--;
			}
			if (before != start) {
				depth = before[-1].depth;
			} else if (!_depth_before(walk, first, &depth)) {
				seen->attribute = NULL;
				kept--;
				continue;
			}
		}
		seen->depth = depth;

		if ((options & near_clip) == 0) {
			if (((uint32_t)model_face_key(depth) - key_first) < keys) {
				continue;
			}
		} else {
			const model_point_t * const corners[MODEL_CORNERS] = { a, b, c, d };

			if (_near_clip_drawn(depth, walk->view, corners)) {
				continue;
			}
		}
		seen->attribute = NULL;
		kept--;
	}

	return kept;
}

// The light's level of a face drawn from both sides, whose side the walk didn't look at.
static uint32_t __attribute__((noinline))
_double_level(const model_face_t *face, const model_view_t *view, const fix16_mat33_t *rotation)
{
	fix16_vec3_t normal;

	fix16_mat33_vec3_mul(rotation, &face->normal, &normal);

	return light_level_turned(&normal, view->light, model_face_back(view->cull, &normal,
	    &view->placed[face->corners[0]].view));
}

// A row's next command, with its key and its number: one write on the bus for the two.
static inline uint16_t * __attribute__((always_inline))
_row_take(model_row_t *row, uint16_t key)
{
	uint16_t * const command = row->command;
	const uint16_t number = (uint16_t)++row->number;

#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
	*(_corner_t *)(void *)&command[row->key_word] = ((uint32_t)key << 16) | number;
#else
	command[row->key_word] = key;
	command[row->key_word + 1] = number;
#endif
	row->command = (uint16_t *)(void *)((uint8_t *)command + row->bytes);

	return command;
}

// model_faces_draw through _rows_matrix's matrix, a row of faces at a time. A face's tests go from the cheapest that
// leaves the most faces out: its side first, which half of a closed model's faces fail, before the other three corners
// are read (#1044). None of them depends on another, so the faces drawn are the same in any order.
static void
_faces_draw(const model_t *model, const model_view_t *view, const model_list_t *list, const fix16_mat43_t *matrix)
{
	const model_attribute_layout_t * const layout = model->layout;
	const model_window_t * const window = list->window;
	const uint8_t light = (view->light != NULL) ? layout->light : 0;
	const uint8_t cued = (view->depth_cue != NULL) ? layout->depth_cue : 0;
	const uint8_t shaded = ((view->gouraud != NULL) && (model->normals != NULL)) ? layout->gouraud : 0;
	// The light negated, as light_level_turned's.
	const fix16_vec3_t toward = (light == 0) ? (fix16_vec3_t){ 0 } : (fix16_vec3_t){
		(fix16_t)((uint32_t)0 - (uint32_t)view->light->x), (fix16_t)((uint32_t)0 - (uint32_t)view->light->y),
		(fix16_t)((uint32_t)0 - (uint32_t)view->light->z) };
	const bool by_point = (view->cull == MODEL_CULL_NORMAL_POINT);
	uint32_t key_first;
	const uint32_t keys = _keys_drawn(view, &key_first);
	const _walk_t walk = {
		.model = model,
		.view = view,
		.rotation = &matrix->rotation,
		.points = by_point ? view->placed : &_along_z,
		.corner_mask = by_point ? UINT16_MAX : 0,
		.key_first = key_first,
		.keys = keys
	};
	_seen_t seen[_SEEN_MAX];
	model_part_t part = { 0 };
	bool points_lit = (list->next != NULL);

	while (true) {
		if (list->next != NULL) {
			if (!list->next(list->list, &part)) {
				break;
			}
			if (part.points_count != 0) {
				_points_light(model, view, matrix, part.points_first, part.points_count);
			}
		} else {
			part.faces_first += part.faces_count;

			const uint32_t left = model->faces_count - part.faces_first;

			if (left == 0) {
				break;
			}
			part.faces_count = (left < _SEEN_MAX) ? left : _SEEN_MAX;
		}

		uint32_t count = _faces_seen(&walk, part.faces_first, part.faces_count, seen);
		const uint32_t kept = _faces_keep(&walk, part.faces_first, seen, count);

		model_row_t row;
		const bool in_row = (list->row != NULL) && list->row(list->list, kept, &row);

		for (const _seen_t *next = seen; count != 0; count--, next++) {
			const uint8_t * const attribute = next->attribute;

			if (attribute == NULL) {
				continue;
			}

			const uint32_t options = attribute[layout->options_at];
			const uint16_t key = model_face_key(next->depth);
			uint16_t * const command = in_row ? _row_take(&row, key) : list->take(list->list, key);
			// Each word is worked out here and written once: a command isn't in the cache, so a word read back is a read
			// of the bus.
			uint32_t pmod = _word(attribute, layout->pmod_at);
			uint32_t color = _word(attribute, layout->colr_at);
			uint32_t grda = _word(attribute, layout->grda_at);

			command[MODEL_WORD_CTRL] = _word(attribute, layout->ctrl_at);
			if ((options & layout->texture) != 0) {
				const uint8_t * const texture = _record(model->textures, _word(attribute, layout->texture_at),
				    model->texture_bytes);

				command[MODEL_WORD_SRCA] = _word(texture, model->texture_words_at);
				command[MODEL_WORD_SIZE] = _word(texture, model->texture_words_at + sizeof(uint16_t));
			}
			if ((options & (light | cued | shaded)) != 0) {
				if ((options & shaded) != 0) {
					if (!points_lit) {
						_points_light(model, view, matrix, 0, model->points_count);
						points_lit = true;
					}
					_face_shade(next->face, (uint16_t)grda, view->gouraud);
				}
				if ((options & cued) != 0) {
					pmod |= MODEL_PMOD_GOURAUD;
					grda = _cue_grda(key, view->depth_cue);
				}
				if ((options & light) != 0) {
					const uint32_t level = ((attribute[layout->plane_at] & layout->plane_double) == 0) ?
					    light_level_one(fix16_vec3_inline_dot(&next->normal, &toward), true) :
					    _double_level(next->face, view, &matrix->rotation);

					// Over the depth cue's, by the option's rule.
					if ((options & layout->texture) == 0) {
						color = light_level_color((uint16_t)color, level);
					} else if ((view->light_tables != 0) && _dots_rgb((uint16_t)pmod)) {
						pmod |= MODEL_PMOD_GOURAUD;
						grda = view->light_tables + level;
					}
				}
			}
			command[MODEL_WORD_PMOD] = (uint16_t)pmod;
			command[MODEL_WORD_COLR] = (uint16_t)color;
			command[MODEL_WORD_GRDA] = (uint16_t)grda;

			_corner_t * const corners = (_corner_t *)(void *)&command[MODEL_WORD_XA];
			const _corner_t corner_a = next->corners[0];
			const int16_t x = _corner_x(corner_a);
			const int16_t y = _corner_y(corner_a);

			corners[0] = corner_a;
			corners[1] = next->corners[1];
			corners[2] = next->corners[2];
			corners[3] = next->corners[3];

			if ((list->put != NULL) && ((window == NULL) || (x < window->left) || (x > window->right) ||
			    (y < window->top) || (y > window->bottom))) {
				list->put(list->list, command);
			}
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

	(void)_points_place(model, view, matrix);
	_faces_draw(model, view, list, matrix);
}
