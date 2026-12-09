/**
 *    Name:         shade.c
 *    Description:  libmic3d's faces lit flat and depth cued (#574): render_depth_cue_set, what a mesh's faces share
 *                  (__shade_mesh_begin), and each face's colour and Gouraud table (__shade_face). The arithmetic is
 *                  mic3d.h's, beside render_depth_cue_set; sdk/tests/mic3d/shade.py checks it.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>

#include <gamemath/fix16.h>

#include <vdp1/vram.h>

#include "internal.h"

// A Gouraud table's entry that leaves a channel as it is: the VDP1 adds the entry less 10H to the part's colour
// and keeps the sum in 00H..1FH (VDP1 User's Manual ST-013-R3, Gouraud Shading Processing, page 64, Table 5.3).
#define GOURAUD_ENTRY_NEUTRAL	0x10

// A Gouraud table is 8 bytes on an 8-byte boundary (VDP1 User's Manual ST-013-R3, §3.3, Figure 3.2), and none
// may be past 80000H, the end of VRAM (§5.4 Command Tables, page 66).
#define GOURAUD_TABLE_SIZE	8

static void _face_light(uint32_t polygon_index);
static void _face_depth_cue(int32_t depth);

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
	const int32_t far_key = __render_depth_normalize(-render->depth_cue_far);

	// Both distances in one sort list: every face past it takes the last level, so the span is held at 1
	const int32_t span = max(far_key - near_key, 1);

	render->depth_cue_key = near_key;
	render->depth_cue_step = fix16_div(fix16_int32_from(render->depth_cue_count), fix16_int32_from(span));
}

// The face in the pipeline, polygon_index of the mesh, sorted at depth, about to become its command table: its
// colour lit flat and its depth's Gouraud table, each when it is on. A cut face's quads come here one by one, each
// with its own depth.
void
__shade_face(uint32_t polygon_index, int32_t depth)
{
	if (__light_flat_enabled()) {
		_face_light(polygon_index);
	}

	if (RENDER_FLAG_TEST(DEPTH_CUE)) {
		_face_depth_cue(depth);
	}
}

// mic3d.h's flat lighting: the face's normal lit as a vertex's is (light.c), and the entry it gets moves each
// channel of the face's colour as the VDP1 would move it (Table 5.3). Only an untextured face with an RGB code
// (bit 15) has its colour in CMDCOLR, and the VDP1 calculates colour only on an RGB code (VDP1 User's Manual
// ST-013-R3, §6.4 Color Calculation, page 93): any other face is left as the mesh has it.
static void
_face_light(uint32_t polygon_index)
{
	render_t * const render = __state.render;
	const light_t * const light = __state.light;
	pipeline_t * const pipeline = render->pipeline;

	if (pipeline->polygon.flags.use_texture) {
		return;
	}

	const uint16_t color = pipeline->attribute.palette_data.raw;

	if ((color & COLOR_MSB) == 0) {
		return;
	}

	fix16_t channels[COLOR_CHANNELS];

	// The lights turned into the mesh's axes (__light_transform), so the normal is never turned
	__light_channels(light->world_light_matrix, &render->mesh->polygon_normals[polygon_index], channels);

	uint16_t lit = COLOR_MSB;

	for (uint32_t c = 0; c < COLOR_CHANNELS; c++) {
		const uint32_t shift = c * COLOR_CHANNEL_BITS;
		const int32_t channel = (color >> shift) & COLOR_CHANNEL_MASK;
		const int32_t entry = fix16_int32_to(channels[c]);
		const int32_t moved = channel + entry - GOURAUD_ENTRY_NEUTRAL;

		lit |= (uint16_t)(clamp(moved, 0, COLOR_CHANNEL_MAX) << shift);
	}

	pipeline->attribute.palette_data.raw = lit;
}

// mic3d.h's depth cue: the level of the face's sort list, from the near distance's list at the mesh's step, kept
// in the tables render_depth_cue_set was given, and Gouraud shading on so the VDP1 reads its table.
static void
_face_depth_cue(int32_t depth)
{
	const render_t * const render = __state.render;
	pipeline_t * const pipeline = render->pipeline;

	// (depth - near list) whole lists times the fix16 step: fix16_mul's 64-bit product floored by 2^16
	const int32_t level = fix16_mul(depth - render->depth_cue_key, render->depth_cue_step);
	const int32_t kept = clamp(level, 0, (int32_t)render->depth_cue_count - 1);

	pipeline->attribute.draw_mode.raw |= PMOD_GOURAUD;
	pipeline->attribute.shading_slot = render->depth_cue_slot + kept;
}
