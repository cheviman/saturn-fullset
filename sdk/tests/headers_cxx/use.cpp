/**
 *    Name:         use.cpp
 *    Description:  libmic3d's headers used from C++ (#1151): the constants of their examples, which give the values C's
 *                  give, their macros, and their inline rules. A header's macro shows its fault only where it is
 *                  written, so compiling the headers alone doesn't reach it. Compiling is the check.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

/* The C examples name only the members they set */
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"

#include <mic3d.h>
#include <mic3d/subdivide_auto.h>
#include <mic3d/texture_set.h>

/* C's values: (int32_t)(x * 65536 +- 0.5), and (int16_t)(65536 * degrees / 360), as gcc works out the constant */
static_assert(static_cast<int32_t>(FIX16(1.5)) == 0x18000, "FIX16");
static_assert(static_cast<int32_t>(FIX16(-10.0)) == -0xA0000, "FIX16 of a negative");
static_assert(DEG2ANGLE(90.0).value == 0x4000, "DEG2ANGLE");
static_assert(DEG2ANGLE(-45.0).value == -0x2000, "DEG2ANGLE of a negative");
static_assert(DEG2ANGLE(270.0).value == -0x4000, "DEG2ANGLE past a half turn");
static_assert(DEG2ANGLE(180.0).value == -0x8000, "DEG2ANGLE of a half turn");
static_assert(RAD2ANGLE(0.0).value == 0, "RAD2ANGLE");
static_assert(static_cast<int32_t>(RENDER_SUBDIVIDE_NEVER) == 0, "RENDER_SUBDIVIDE_NEVER");
static_assert(static_cast<int32_t>(RENDER_SUBDIVIDE_ALWAYS) == INT32_MAX, "RENDER_SUBDIVIDE_ALWAYS");
static_assert(static_cast<int32_t>(MESH_BOUND_NONE) == 0, "MESH_BOUND_NONE");
static_assert(static_cast<int32_t>(LIGHT_POINT_REACH_MIN) == 0x10000, "LIGHT_POINT_REACH_MIN");
static_assert(static_cast<int32_t>(MATH3D_VIEW_DISTANCE_MAX) == 0x7FFFFFFF, "MATH3D_VIEW_DISTANCE_MAX");
static_assert(static_cast<int32_t>(FIX16_TAN_TRUNC_POLE) == 0x7FFFFFFF, "FIX16_TAN_TRUNC_POLE");

static const fix16_vec3_t _wall[4] = {
	FIX16_VEC3_INITIALIZER(-1.0, -1.0, 0.0), FIX16_VEC3_INITIALIZER(1.0, -1.0, 0.0),
	FIX16_VEC3_INITIALIZER(1.0, 1.0, 0.0), FIX16_VEC3_INITIALIZER(-1.0, 1.0, 0.0)
};

extern const mesh_frames_t walker;

void
camera_use(const mesh_t *mesh, fix16_vec3_t *vectors, const fix16_mat43_t *world_matrix, uint32_t ticks)
{
	camera_t camera = { .target = FIX16_VEC3_INITIALIZER(0.0, 0.0, 0.0),
		.up = FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0), .position = FIX16_VEC3_INITIALIZER(0.0, 0.0, -10.0) };

	camera_lookat(&camera);
	render_perspective_set(DEG2ANGLE(90.0));
	render_orthographic_set(FIX16(1.0));
	render_depth_cue_shift_set(0, FIX16(10.0), 8, 4);
	render_subdivide_set(FIX16(50.0));
	render_flags_set(static_cast<render_flags_t>(RENDER_FLAGS_FLAT_LIGHTING | RENDER_FLAGS_DEPTH_CUE));

	const fix16_vec3_t tip = FIX16_VEC3(0.0, 2.0, 0.0);
	xform_t xform;

	render_point_xform(world_matrix, &tip, &xform);
	render_mesh_xform(mesh, world_matrix);
	render_occluder_add(_wall);
	render_between_xform(&walker, 0, 1, (fix16_t)(((ticks % 6) << 16) / 6), vectors, world_matrix);
}

uint32_t
rules_use(const fix16_vec3_t *turned, uint16_t color)
{
	const fix16_vec3_t dir = FIX16_VEC3_INITIALIZER(0.0, -1.0, 0.0);
	const fix16_vec3_t normal = FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0);
	fix16_mat33_t turn;

	fix16_mat33_identity(&turn);

	return light_level_one_color(&turn, &dir, &normal, false, color) +
	    light_level_turned_color(turned, &dir, true, color) +
	    render_depth_shift_grda(42, 10, 8, 4, 1024);
}

int32_t
model_use(const model_view_t *view, const model_point_t *const corners[MODEL_CORNERS])
{
	const fix16_t depths[MODEL_CORNERS] = { FIX16(3.0), FIX16(4.0), FIX16(5.0), FIX16(6.0) };
	const model_view_t near_view = { .near = FIX16(69.0), .near_clip_shift = 1, .near_whole = true };
	const model_window_t screen = { .left = 0, .top = 0, .right = 319, .bottom = 223 };
	const fix16_vec3_t corner = FIX16_VEC3_INITIALIZER(10.0, 20.0, 30.0);
	const fix16_vec3_t normal = FIX16_VEC3_INITIALIZER(0.0, 0.0, 1.0);
	const fix16_t depth = model_face_depth(MODEL_DEPTH_MEAN, depths);

	return model_face_key(depth) + static_cast<int32_t>(model_near_limit(&near_view, true)) +
	    model_depth_drawn(depth, false, view) + model_corners_outside(corners, &screen) +
	    model_face_back(MODEL_CULL_NORMAL_POINT, &normal, &corner) + model_shift_coord(FIX16(3.75));
}
