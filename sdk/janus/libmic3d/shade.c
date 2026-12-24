/**
 *    Name:         shade.c
 *    Description:  libmic3d's faces lit flat and depth cued (#574): render_depth_cue_set, what a mesh's faces share
 *                  (__shade_mesh_begin), and each face's colour (__shade_face_color) and Gouraud table
 *                  (__shade_face_slot). The arithmetic is mic3d.h's, beside render_depth_cue_set; sdk/tests/mic3d/face_shade.py checks it. One light's
 *                  level and the depth's level by a shift (#580) are mic3d/shade_rules.h's, called here.
 *    Version:      0.3.1
 *    Created:      08-12-2026
 *    Modified:     24-12-2026 (0.3.1: why a flat face's colour is a function apart, #625)
 *                  21-12-2026 (0.3.0: a face's words given and returned, not in the pipeline, #928)
 *                  08-12-2026 (0.2.0: LIGHT_FLAT_RULE_ONE_LEVEL and render_depth_cue_shift_set, #580)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>

#include <gamemath/fix16.h>

#include <vdp1/vram.h>

#include "internal.h"
#include "mic3d/shade_rules.h"

// A Gouraud table is 8 bytes on an 8-byte boundary (VDP1 User's Manual ST-013-R3, §3.3, Figure 3.2), and none
// may be past 80000H, the end of VRAM (§5.4 Command Tables, page 66).
#define GOURAUD_TABLE_SIZE	8

//ok, 08-12-2026
void
render_depth_cue_set(vdp1_vram_t gst_base, uint32_t count, fix16_t near, fix16_t far)
{
	assert(count != 0);
	assert(near < far);
	assert((gst_base & (GOURAUD_TABLE_SIZE - 1)) == 0);
	assert(gst_base >= VDP1_VRAM(0));
	assert((gst_base - VDP1_VRAM(0)) + (count * GOURAUD_TABLE_SIZE) <= VDP1_VRAM_SIZE);

	render_t * const render = __state.render;

	render->depth_cue_slot = (gst_base - VDP1_VRAM(0)) / CMDT_ADDRESS_UNIT;
	render->depth_cue_count = count;
	render->depth_cue_near = near;
	render->depth_cue_far = far;
	render->depth_cue_by_shift = false;
}

// The levels by a shift (#580): mic3d.h's, beside render_depth_cue_shift_set. VDP1 VRAM holds 2^16 tables of 8
// bytes (§5.4, page 66), so a levels_log2 past 16 can't be put there.
#define DEPTH_CUE_LEVELS_LOG2_MAX	16

//ok, 08-12-2026
void
render_depth_cue_shift_set(vdp1_vram_t gst_base, fix16_t near, uint32_t range_log2, uint32_t levels_log2)
{
	assert(levels_log2 <= DEPTH_CUE_LEVELS_LOG2_MAX);

	const uint32_t count = 1U << levels_log2;

	assert((gst_base & (GOURAUD_TABLE_SIZE - 1)) == 0);
	assert(gst_base >= VDP1_VRAM(0));
	assert((gst_base - VDP1_VRAM(0)) + (count * GOURAUD_TABLE_SIZE) <= VDP1_VRAM_SIZE);

	render_t * const render = __state.render;

	render->depth_cue_slot = (gst_base - VDP1_VRAM(0)) / CMDT_ADDRESS_UNIT;
	render->depth_cue_count = count;
	render->depth_cue_near = near;
	render->depth_cue_far = near;
	render->depth_cue_by_shift = true;
	render->depth_cue_range_log2 = range_log2;
	render->depth_cue_levels_log2 = levels_log2;
}

// The sort lists of the depth cue's near and far distances, from the sort lists and the near and far planes as
// they are for this mesh, and the levels a sort list is. Here, before _points_xform, the master's divider is free
// (fix16_div is a DIVU division, cpu/divu.h).
void
__shade_mesh_begin(void)
{
	render_t * const render = __state.render;

	// The flat lit faces' normals: a mesh drawn lit flat must have them
	assert(!RENDER_FLAG_TEST(FLAT_LIGHTING) || (render->mesh->polygon_normals != NULL));

	if (!RENDER_FLAG_TEST(DEPTH_CUE)) {
		return;
	}

	// render_depth_cue_set must come first: with no tables there is no CMDGRDA to give
	assert(render->depth_cue_count != 0);

	// A distance d in front of the eye is the view space depth -d (_sort_depth_update's -1 / (far - near))
	const int32_t near_key = __render_depth_normalize(-render->depth_cue_near);

	render->depth_cue_key = near_key;

	// The levels by a shift need no far list nor step (#580)
	if (render->depth_cue_by_shift) {
		return;
	}

	const int32_t far_key = __render_depth_normalize(-render->depth_cue_far);

	// Both distances in one sort list: every face past it takes the last level, so the span is held at 1
	const int32_t span = max(far_key - near_key, 1);

	render->depth_cue_step = fix16_div(fix16_int32_from(render->depth_cue_count), fix16_int32_from(span));
}

// mic3d.h's flat lighting: the face's normal lit as a vertex's is (light.c), and the entry it gets moves each
// channel of the face's colour as the VDP1 would move it (Table 5.3). color is the face's CMDCOLR, and what is
// returned the one it goes out with. Only an untextured face with an RGB code has its colour in CMDCOLR
// (__shade_color_lit): any other face is left as the mesh has it, and doesn't come here. Called while
// __light_flat_enabled.
uint32_t
__shade_face_color(uint32_t color, uint32_t polygon_index, bool back_seen)
{
	const render_t * const render = __state.render;
	const light_t * const light = __state.light;

	// This function stays out of the faces' loop, which calls it for a face lit flat alone: with one light's level
	// inlined in it the frame ticks went up 0.8 % with the rule off, by the code's size in the cache's lines and
	// nothing else, since it didn't run (#625, 40 figures, from -0.5 % to 2.1 %).
	//
	// One light's level (#580): the light's row of the lights in the mesh's axes dotted with the normal, the side
	// seen told by render.c from the corners as the face has them
	if (light->flat_rule == LIGHT_FLAT_RULE_ONE_LEVEL) {
		const fix16_t d = fix16_vec3_dot(&light->world_light_matrix->row[light->flat_id],
		    &render->mesh->polygon_normals[polygon_index]);
		const uint32_t level = light_level_one(d, back_seen);

		return light_level_color(color, level);
	}

	fix16_t channels[COLOR_CHANNELS];

	// The lights turned into the mesh's axes (__light_transform), so the normal is never turned
	__light_channels(light->world_light_matrix, &render->mesh->polygon_normals[polygon_index], channels);

	return light_entry_color(color, fix16_int32_to(channels[0]), fix16_int32_to(channels[1]),
	    fix16_int32_to(channels[2]));
}

// mic3d.h's depth cue, the CMDGRDA of a face sorted at depth: the level of its sort list, from the near distance's
// list at the mesh's step, kept in the tables render_depth_cue_set was given. The face goes out with Gouraud shading
// on (PMOD_GOURAUD), so the VDP1 reads its table; a cut face's quads each have their own depth. Called while the
// depth cue is on.
uint32_t
__shade_face_slot(int32_t depth)
{
	const render_t * const render = __state.render;

	// The levels by a shift (#580): the table's CMDGRDA plus the level
	if (render->depth_cue_by_shift) {
		return render_depth_shift_grda(depth, render->depth_cue_key,
		    render->depth_cue_range_log2, render->depth_cue_levels_log2, render->depth_cue_slot);
	}

	// (depth - near list) whole lists times the fix16 step: fix16_mul's 64-bit product floored by 2^16
	const int32_t level = fix16_mul(depth - render->depth_cue_key, render->depth_cue_step);
	const int32_t kept = clamp(level, 0, (int32_t)render->depth_cue_count - 1);

	return (render->depth_cue_slot + kept);
}
