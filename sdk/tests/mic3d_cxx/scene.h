/**
 *    Name:         scene.h
 *    Description:  libmic3d from C and from C++ (#1151): a mesh with the depth cue and a command of the program's own,
 *                  written once in what both languages share and compiled as each (main.c, main.cpp). mic3d_cxx.py
 *                  compares the two discs' VDP1 VRAM, byte by byte: a fix16_t or an angle_t that the SH-2 passed
 *                  another way from C++ would move a command. MIC3D_CXX_CONTROL is the disc that has to differ.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include <janus.h>
#include <gamemath.h>
#include <mic3d.h>

#ifndef MIC3D_CXX_CONTROL
#define MIC3D_CXX_CONTROL 0
#endif

#define GRID_FACES		4
#define GRID_POINTS		((GRID_FACES + 1) * (GRID_FACES + 1))
#define GRID_POLYGONS		(GRID_FACES * GRID_FACES)

#define SORT_LISTS		256
#define NEAR_LEVEL		7
#define FAR_LEVEL		0
#define CUE_LEVELS		16
#define SPRITE_PRIORITY		6
#define BACK_VRAM		VDP2_VRAM_ADDR(0, 0x00000)
#define BACK_COLOUR		RGB1555(1, 2, 4, 8)

static workarea_mic3d_depth_values_t _depth_values;
static workarea_mic3d_screen_points_t _screen_points;
static workarea_mic3d_sort_singles_t _sort_singles;
static workarea_mic3d_cmdts_t _cmdts;
static workarea_mic3d_render_matrices_t _render_matrices;
static workarea_mic3d_light_matrices_t _light_matrices;
static workarea_mic3d_colors_t _colors;
static workarea_mic3d_work_t _work;
static sort_list_t _sort_lists[SORT_LISTS];

static fix16_vec3_t _points[GRID_POINTS];
static polygon_t _polygons[GRID_POLYGONS];
static attribute_t _attributes[GRID_POLYGONS];
static fix16_vec3_t _face_normals[GRID_POLYGONS];
static mesh_t _mesh;

static void
_mesh_make(void)
{
	uint32_t p = 0;

	for (uint32_t r = 0; r <= GRID_FACES; r++) {
		for (uint32_t c = 0; c <= GRID_FACES; c++, p++) {
			// 3 units a face, centred, away from the eye as r goes up
			const fix16_vec3_t point = FIX16_VEC3_INITIALIZER(0.0, 0.0, 0.0);

			_points[p] = point;
			_points[p].x = fix16_raw_from(((3 * (int32_t)c) - 6) * 0x10000);
			_points[p].y = fix16_raw_from((int32_t)((c + r) & 1) * 0x10000);
			_points[p].z = fix16_raw_from(3 * (int32_t)r * 0x10000);
		}
	}

	for (uint32_t f = 0; f < GRID_POLYGONS; f++) {
		const uint32_t corner = f + (f / GRID_FACES);
		polygon_t * const polygon = &_polygons[f];
		attribute_t * const attribute = &_attributes[f];
		const fix16_vec3_t up = FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0);

		polygon->indices.p0 = (uint16_t)corner;
		polygon->indices.p1 = (uint16_t)(corner + 1);
		polygon->indices.p2 = (uint16_t)(corner + GRID_FACES + 2);
		polygon->indices.p3 = (uint16_t)(corner + GRID_FACES + 1);
		polygon->flags.sort_type = SORT_TYPE_CENTER;
		polygon->flags.plane_type = PLANE_TYPE_DOUBLE;
		polygon->flags.use_texture = false;
		_face_normals[f] = up;

		attribute->control.link_type = LINK_TYPE_JUMP_ASSIGN;
		attribute->control.command = COMMAND_TYPE_POLYGON;
		attribute->palette_data.base_color = RGB1555(1, (2 * f) & 31, 20, (31 - f) & 31);
	}

	_mesh.points = _points;
	_mesh.points_count = GRID_POINTS;
	_mesh.polygons = _polygons;
	_mesh.attributes = _attributes;
	_mesh.polygons_count = GRID_POLYGONS;
	_mesh.polygon_normals = _face_normals;
	_mesh.bound.radius = MESH_BOUND_NONE;
}

// The depth cue's tables, from 8 lighter to 8 darker than 16, which leaves a colour as it is (ST-013-R3, Table 5.3)
static void
_tables_make(vdp1_vram_t vram)
{
	volatile uint16_t * const table = (volatile uint16_t *)vram;

	for (uint32_t t = 0; t < CUE_LEVELS; t++) {
		const uint32_t level = 23 - t;

		for (uint32_t k = 0; k < 4; k++) {
			table[(4 * t) + k] = RGB1555(1, level, level, level).raw;
		}
	}
}

// The program's own command: a red square over the middle of the screen
static void
_marker_make(vdp1_cmdt_t *cmdt)
{
	const int16_vec2_t corners[4] = {
		{ -20, -20 }, { 20, -20 }, { 20, 20 }, { -20, 20 }
	};

	vdp1_cmdt_polygon_set(cmdt);
	vdp1_cmdt_color_set(cmdt, RGB1555(1, 31, 0, 0));
	vdp1_cmdt_vtx_set(cmdt, corners);
}

static void
_scene_run(void)
{
	static workarea_mic3d_t workarea;
	static vdp1_cmdt_t marker;

	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp1_sync_interval_set(-1);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_scrn_back_color_set(BACK_VRAM, BACK_COLOUR);

	workarea.depth_values = &_depth_values;
	workarea.screen_points = &_screen_points;
	workarea.sort_singles = &_sort_singles;
	workarea.cmdts = &_cmdts;
	workarea.render_matrices = &_render_matrices;
	workarea.light_matrices = &_light_matrices;
	workarea.colors = &_colors;
	workarea.work = &_work;

	mic3d_init(&workarea);
	render_perspective_set(DEG2ANGLE(90.0));
	render_near_level_set(NEAR_LEVEL);
	render_far_level_set(FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SORT_LISTS);

	vdp1_vram_partitions_t partitions;

	vdp1_vram_partitions_get(&partitions);

	const vdp1_vram_t tables = (vdp1_vram_t)partitions.gouraud_base;

	_tables_make(tables);
	render_depth_cue_set(tables, CUE_LEVELS - (MIC3D_CXX_CONTROL * 8), FIX16(8.0), FIX16(26.0));
	render_enable(RENDER_FLAGS_DEPTH_CUE);

	_mesh_make();
	_marker_make(&marker);

	camera_t camera;

	const fix16_vec3_t target = FIX16_VEC3_INITIALIZER(0.0, 0.0, 6.0);
	const fix16_vec3_t above = FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0);
	const fix16_vec3_t position = FIX16_VEC3_INITIALIZER(2.0, 7.0, -8.0);

	camera.target = target;
	camera.up = above;
	camera.position = position;
	camera_lookat(&camera);
	camera_moveto(&camera);

	// An angle_t and a fix16_t by value, and a fix16_t back, between this language and the libraries' C
	fix16_mat43_t world;
	fix16_mat43_t turn;

	fix16_mat43_identity(&turn);
	fix16_mat43_y_rotate(&turn, DEG2ANGLE(20.0), &world);

	const fix16_t marker_z = fix16_div(FIX16(-30.0), FIX16(2.0));

	vdp2_tvmd_display_set();

	while (true) {
		render_mesh_xform(&_mesh, &world);
		render_cmdt_insert(&marker, marker_z);

		vdp1_sync_wait();
		render_end();
		vdp1_sync_render();
		vdp1_sync();
		vdp2_sync();
	}
}
