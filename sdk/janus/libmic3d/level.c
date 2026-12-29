/**
 *    Name:         level.c
 *    Description:  libmic3d's levels of detail (#705): a model given as several meshes, the finest first, and the one
 *                  drawn chosen by the dots the model takes on the screen at its distance, with a margin so that one
 *                  at a threshold doesn't go back and forth between two.
 *    Version:      0.1.2
 *    Created:      24-12-2026
 *    Modified:     29-12-2026 (0.1.2: its calls stop while a list is posted, #1140);
 *                  24-12-2026 (0.1.1: the scale is the texture sets' too, #700)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>

#include "internal.h"
#include "level.h"

// 1.0 in fix16, its square as a row's length squared has it (2^32 a unit), and how far off it a rotation's rows come
// out: fix16's steps (cull.c, CULL_STRETCH_SLACK).
#define LEVEL_ONE		0x00010000
#define LEVEL_ONE_SQUARED	(1ULL << 32)
#define LEVEL_ONE_SLACK		(64ULL << 16)

static_assert(LEVEL_MARGIN_ONE == 256);

const mesh_t *
render_levels_pick(const mesh_levels_t *levels, const fix16_mat43_t *world_matrix, uint8_t *level)
{
	POSTED_CHECK();

	assert(levels != NULL);
	assert(levels->levels != NULL);
	assert((levels->count > 0) && (levels->count < UINT8_MAX));
	assert(levels->margin < LEVEL_MARGIN_ONE);
	assert(world_matrix != NULL);

	const mesh_level_t * const steps = levels->levels;
	const mesh_bound_t * const bound = &steps[0].mesh->bound;
	const uint32_t count = levels->count;

	// The model's size is its sphere's: with none there is nothing to choose by
	assert(bound->radius > MESH_BOUND_NONE);

	__render_display_check();

	const render_t * const render = __state.render;
	const bool perspective = (render->camera_type == CAMERA_TYPE_PERSPECTIVE);

	fix16_vec3_t world;
	fix16_vec3_t view;

	fix16_mat43_pos3_mul(world_matrix, &bound->center, &world);
	fix16_mat43_pos3_mul(render->camera_matrix, &world, &view);

	// A sphere of radius r at depth w is 2 r D / w dots across, D the screen's distance in dots, or 2 r s with the
	// orthographic camera, s its dots a unit. It is under t dots when 2 r D < t w: no division, both sides in 2^32 a
	// unit. r and D are under 2^31, t under 2^16, w under 2^31, and the margin's sum under 2^9: every product is under
	// 2^64.
	const uint64_t radius =
	    ((uint64_t)(uint32_t)bound->radius * __level_scale_calculate(&world_matrix->rotation)) >> 16;
	const uint64_t size =
	    2 * min(radius, (uint64_t)INT32_MAX) * (uint32_t)(perspective ? render->screen_distance : render->ortho_size);
	const fix16_t depth = perspective ? -view.z : LEVEL_ONE;

	uint32_t at;
	at = (level != NULL) ? min((uint32_t)*level, count) : 0;

	if (depth <= 0) {
		// Level with the eye or behind it: as near as can be
		at = 0;
	} else {
		while ((at < count) && (size < (((uint64_t)steps[at].dots * (uint32_t)depth) << 16))) {
			at++;
		}

		// Back to a finer one only past its threshold by the margin
		while ((at > 0) && (size >= (((uint64_t)(steps[at - 1].dots * (LEVEL_MARGIN_ONE + (uint32_t)levels->margin)) *
		    (uint32_t)depth) << 8))) {
			at--;
		}
	}

	if (level != NULL) {
		*level = (uint8_t)at;
	}

	return (at == count) ? NULL : steps[at].mesh;
}

void
render_levels_xform(const mesh_levels_t *levels, const fix16_mat43_t *world_matrix, uint8_t *level)
{
	POSTED_CHECK();

	const mesh_t * const mesh = render_levels_pick(levels, world_matrix, level);

	if (mesh != NULL) {
		render_mesh_xform(mesh, world_matrix);
	}
}

// How many times its size a matrix draws a mesh, in fix16: its longest row's length, which is a scale's own and the
// most along an axis of a stretch. A rotation's is 1 but for fix16's steps, and is told without the root.
uint32_t
__level_scale_calculate(const fix16_mat33_t *rotation)
{
	uint64_t longest;
	longest = 0;

	for (uint32_t i = 0; i < 3; i++) {
		const fix16_vec3_t * const row = &rotation->row[i];
		const uint64_t square = (uint64_t)((int64_t)row->x * row->x) + (uint64_t)((int64_t)row->y * row->y) +
		    (uint64_t)((int64_t)row->z * row->z);

		longest = max(longest, square);
	}

	if ((longest >= (LEVEL_ONE_SQUARED - LEVEL_ONE_SLACK)) && (longest <= (LEVEL_ONE_SQUARED + LEVEL_ONE_SLACK))) {
		return LEVEL_ONE;
	}

	// The root of a square of 2^32 a unit is in 2^16 a unit
	return __cull_sqrt_ceil(longest);
}
