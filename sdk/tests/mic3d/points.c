/**
 *    Name:         points.c
 *    Description:  render_point_xform's and render_points_xform's test program (#396): draws points.h's mesh, and
 *                  on each of its points a mark of the program's from each function, and a line from point 0 to
 *                  the far point, every frame. MIC3D_POINTS_CASE picks the row of scene_points_cases, the camera
 *                  and the display mode; MIC3D_POINTS_CONTROL negates every mark's y, as a y of the wrong sign
 *                  leaves it. points.py checks the command list.
 *    Version:      0.1.2
 *    Created:      02-12-2026
 *    Modified:     24-12-2026 (0.1.2: one drawing a list, vdp1_sync_interval_set(-1), #890);
 *                  22-12-2026 (0.1.1: the workarea has no z_values, #955);
 *                  02-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "points.h"

// The back screen's colour word, the last word of bank B1, as main.c's.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

// As main.c's: libmic3d's polygons are RGB pixels, whose priority is sprite register 0's.
#define SPRITE_PRIORITY 6

#define POINTS_CASE(column) scene_points_cases[(MIC3D_POINTS_CASE * SCENE_POINTS_CASE_FIELDS) + (column)]
#define CASE_CAMERA 0
#define CASE_HRESO 1
#define CASE_LSMD 2

// TVMD's LSMD 3, double-density interlace (ST-058-R2, p. 17).
#define LSMD_DOUBLE 3

#define POINT_COUNT (sizeof(scene_points) / sizeof(scene_points[0]) / SCENE_POINT_FIELDS)
#define POLYGON_COUNT (sizeof(scene_polygons) / sizeof(scene_polygons[0]) / SCENE_POLYGON_FIELDS)
#define POLYGON_CORNERS 4
#define VERTEX_COUNT 4

// A line's vertices: A and B (VDP1 User's Manual ST-013-R3, Table 6.6, p. 105).
#define LINE_A 0
#define LINE_B 1

#ifdef MIC3D_POINTS_CONTROL
#define MARK_Y_SIGN (-1)
#else
#define MARK_Y_SIGN 1
#endif

static workarea_mic3d_depth_values_t _depth_values;
static workarea_mic3d_screen_points_t _screen_points;
static workarea_mic3d_sort_singles_t _sort_singles;
static workarea_mic3d_cmdts_t _cmdts;
static workarea_mic3d_render_matrices_t _render_matrices;
static workarea_mic3d_light_matrices_t _light_matrices;
static workarea_mic3d_colors_t _colors;
static workarea_mic3d_work_t _work;

static workarea_mic3d_t _workarea = {
	.depth_values = &_depth_values,
	.screen_points = &_screen_points,
	.sort_singles = &_sort_singles,
	.cmdts = &_cmdts,
	.render_matrices = &_render_matrices,
	.light_matrices = &_light_matrices,
	.colors = &_colors,
	.work = &_work
};

static sort_list_t _sort_lists[SCENE_SORT_LIST_COUNT];

static fix16_vec3_t _points[POINT_COUNT];
static fix16_vec3_t _normals[POINT_COUNT];
static polygon_t _polygons[POLYGON_COUNT];
static attribute_t _attributes[POLYGON_COUNT];
static mesh_t _mesh;
static fix16_mat43_t _world;

static xform_t _xforms[POINT_COUNT];

static void _mesh_set(void);
static void _mark_insert(const int16_vec2_t *at, uint16_t colr);

void
user_init(void)
{
	vdp2_tvmd_display_res_set(
	    (POINTS_CASE(CASE_LSMD) == LSMD_DOUBLE) ? VDP2_TVMD_INTERLACE_DOUBLE : VDP2_TVMD_INTERLACE_NONE,
	    (vdp2_tvmd_horz_t)POINTS_CASE(CASE_HRESO), VDP2_TVMD_VERT_224);
	const rgb1555_t back_color = { .raw = SCENE_BACK_COLOR };
	vdp2_scrn_back_color_set(BACK_VRAM, back_color);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	// 320 and 352 dots take the 16-bit frame buffer (mode.h), Janus's default.
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);

	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);

	// One drawing a list: Janus's automatic interval draws it again every field, and the frame's list would come while
	// it does (#890).
	vdp1_sync_interval_set(-1);

	render_perspective_set(SCENE_FOV_ANGLE);
	render_near_level_set(SCENE_NEAR_LEVEL);
	render_far_level_set(SCENE_FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SCENE_SORT_LIST_COUNT);
	if (POINTS_CASE(CASE_CAMERA) == SCENE_CAMERA_ORTHOGRAPHIC) {
		camera_type_set(CAMERA_TYPE_ORTHOGRAPHIC);
		render_orthographic_set(SCENE_ORTHO_SCALE);
	}

	const camera_t camera = {
		.position = {
			.x = fix16_int32_from(SCENE_CAMERA_X),
			.y = fix16_int32_from(SCENE_CAMERA_Y),
			.z = fix16_int32_from(SCENE_CAMERA_Z)
		},
		.target = {
			.x = fix16_int32_from(SCENE_TARGET_X),
			.y = fix16_int32_from(SCENE_TARGET_Y),
			.z = fix16_int32_from(SCENE_TARGET_Z)
		},
		.up = {
			.x = fix16_int32_from(SCENE_UP_X),
			.y = fix16_int32_from(SCENE_UP_Y),
			.z = fix16_int32_from(SCENE_UP_Z)
		}
	};
	camera_lookat(&camera);
	camera_moveto(&camera);

	_mesh_set();

	const fix16_vec3_t far_point = {
		.x = fix16_int32_from(SCENE_FAR_X),
		.y = fix16_int32_from(SCENE_FAR_Y),
		.z = fix16_int32_from(SCENE_FAR_Z)
	};

	while (true) {
		render_mesh_xform(&_mesh, &_world);

		// Each point by itself, then all of them at once, with the mesh's own world matrix.
		for (uint32_t i = 0; i < POINT_COUNT; i++) {
			xform_t xform;

			render_point_xform(&_world, &_points[i], &xform);
			_mark_insert(&xform.screen_point, SCENE_POINT_COLR + i + 1);
		}
		render_points_xform(&_world, _points, _xforms, POINT_COUNT);
		for (uint32_t i = 0; i < POINT_COUNT; i++) {
			_mark_insert(&_xforms[i].screen_point, SCENE_POINTS_COLR + i + 1);
		}

		// The far line: from point 0 to the far point, whose screen x is past int16_t.
		{
			xform_t far_xform;

			render_point_xform(&_world, &far_point, &far_xform);

			vdp1_cmdt_t cmdt = { 0 };

			cmdt.cmd_ctrl = SCENE_FAR_CTRL;
			cmdt.cmd_pmod = SCENE_MARK_PMOD;
			cmdt.cmd_colr = SCENE_FAR_COLR;
			cmdt.cmd_vertices[LINE_A].x = _xforms[0].screen_point.x;
			cmdt.cmd_vertices[LINE_A].y = _xforms[0].screen_point.y;
			cmdt.cmd_vertices[LINE_B].x = far_xform.screen_point.x;
			cmdt.cmd_vertices[LINE_B].y = far_xform.screen_point.y;
			render_cmdt_insert(&cmdt, fix16_int32_from(SCENE_MARK_DEPTH_Z));
		}

		render_end();

		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}
}

static void
_mesh_set(void)
{
	for (uint32_t i = 0; i < POINT_COUNT; i++) {
		_points[i].x = fix16_int32_from(scene_points[(i * SCENE_POINT_FIELDS) + 0]);
		_points[i].y = fix16_int32_from(scene_points[(i * SCENE_POINT_FIELDS) + 1]);
		_points[i].z = fix16_int32_from(scene_points[(i * SCENE_POINT_FIELDS) + 2]);
		// Unlit: the normals are never read, but a mesh has them.
		_normals[i].x = FIX16(0.0f);
		_normals[i].y = FIX16(1.0f);
		_normals[i].z = FIX16(0.0f);
	}

	for (uint32_t i = 0; i < POLYGON_COUNT; i++) {
		_polygons[i].flags.sort_type = (sort_type_t)SCENE_POLYGON_SORT;
		_polygons[i].flags.plane_type = (plane_type_t)SCENE_POLYGON_PLANE;
		_polygons[i].flags.use_texture = false;
		for (uint32_t p = 0; p < POLYGON_CORNERS; p++) {
			_polygons[i].indices.p[p] = scene_polygons[(i * SCENE_POLYGON_FIELDS) + p];
		}

		_attributes[i].control.raw = SCENE_POLYGON_CTRL;
		_attributes[i].draw_mode.raw = SCENE_POLYGON_PMOD;
		_attributes[i].palette_data.raw = SCENE_MESH_COLR + i + 1;
		_attributes[i].texture_slot = 0;
		_attributes[i].shading_slot = 0;
	}

	_mesh.points = _points;
	_mesh.points_count = POINT_COUNT;
	_mesh.normals = _normals;
	_mesh.polygons = _polygons;
	_mesh.attributes = _attributes;
	_mesh.polygons_count = POLYGON_COUNT;

	fix16_mat43_identity(&_world);
}

// A mark: a polygon with its four vertices on the screen point (the control's y negated), which the VDP1 draws as
// one dot; render_cmdt_insert copies it.
static void
_mark_insert(const int16_vec2_t *at, uint16_t colr)
{
	vdp1_cmdt_t cmdt = { 0 };

	cmdt.cmd_ctrl = SCENE_MARK_CTRL;
	cmdt.cmd_pmod = SCENE_MARK_PMOD;
	cmdt.cmd_colr = colr;
	for (uint32_t k = 0; k < VERTEX_COUNT; k++) {
		cmdt.cmd_vertices[k].x = at->x;
		cmdt.cmd_vertices[k].y = MARK_Y_SIGN * at->y;
	}

	render_cmdt_insert(&cmdt, fix16_int32_from(SCENE_MARK_DEPTH_Z));
}
