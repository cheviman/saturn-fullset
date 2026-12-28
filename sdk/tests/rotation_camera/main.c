/**
 *    Name:         main.c
 *    Description:  A floor and a ceiling from a camera's matrix (#1108): liblayer2d's rotation_camera_set draws the
 *                  planes of scene.h, libmic3d the walls standing on them, a camera that turns and tilts a pose a
 *                  frame, with the VDP1's change and the VDP2's tables in one V blank. camera.py checks the frame.
 *                  ROTATION_CAMERA_CONTROL: 1, the floor of the version before (rotation_floor_set, a level camera,
 *                  1,024 steps), no ceiling; 2, the tables written at once instead of put with the frame.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <string.h>

#include <janus.h>
#include <mic3d.h>
#include <rotation_plane.h>

#include "poses.h"
#include "scene.h"

// The wide disc: both surfaces in planes of 2 x 1 pages (PLSZ 1), the same size for both.
#ifdef ROTATION_CAMERA_WIDE
#undef FLOOR_PAGES
#undef FLOOR_PLANE_PAGES
#undef CEILING_PLANE_PAGES
#define FLOOR_PAGES		WIDE_PAGES
#define FLOOR_PLANE_PAGES	WIDE_PLANE_PAGES
#define CEILING_PLANE_PAGES	WIDE_PLANE_PAGES
#endif

#ifndef ROTATION_CAMERA_CONTROL
#define ROTATION_CAMERA_CONTROL 0
#endif
#define CONTROL_OLD_FLOOR	1
#define CONTROL_AT_ONCE		2

#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x1FFFE)
#define SPRITE_PRIORITY		6
#define SORT_LISTS		256
#define CORNERS			4
#define FACE_CTRL		0x1004	// A polygon, linked (libmic3d's own lists)
#define FACE_DRAW_MODE		0x00C0	// RGB, transparent and end codes off (ST-013-R3 CMDPMOD)

#define PAGE_TILES		PLANE_PAGE_TILES_BIG
#define TILE_BYTES		128	// 16 x 16 dots of 4 bits
#define FLOOR_SIDE		(FLOOR_PAGES * PAGE_TILES)
#define CEILING_SIDE		(CEILING_PAGES * PAGE_TILES)

static const uint8_t _floor_colours[COLOURS][3] = FLOOR_COLOURS;
static const uint8_t _ceiling_colours[COLOURS][3] = CEILING_COLOURS;
static const uint8_t _wall_colours[WALL_COUNT][3] = WALL_COLOURS;
static const int32_t _walls[WALL_COUNT][6] = WALLS;

static uint8_t _tiles[COLOURS * TILE_BYTES];
static uint16_t _palettes[2][16];
static plane_cell_t _floor_map[FLOOR_SIDE * FLOOR_SIDE];
static plane_cell_t _ceiling_map[CEILING_SIDE * CEILING_SIDE];
static rotation_layer_t _layer;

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

static sort_list_t _sort_lists[SORT_LISTS];

static fix16_vec3_t _points[WALL_COUNT * CORNERS];
static fix16_vec3_t _normals[WALL_COUNT * CORNERS];
static fix16_vec3_t _polygon_normals[WALL_COUNT];
static polygon_t _polygons[WALL_COUNT];
static attribute_t _attributes[WALL_COUNT];
static mesh_t _mesh;

static rgb1555_t
_rgb(const uint8_t *colour)
{
	return RGB1555(1, colour[0], colour[1], colour[2]);
}

// The maps' tiles, tile c all colour c + 1, and their palettes: the floor's 0, the ceiling's 1.
static void
_tiles_build(void)
{
	for (uint32_t c = 0; c < COLOURS; c++) {
		memset(&_tiles[c * TILE_BYTES], (int)((c + 1) * 0x11), TILE_BYTES);
		_palettes[0][c + 1] = _rgb(_floor_colours[c]).raw;
		_palettes[1][c + 1] = _rgb(_ceiling_colours[c]).raw;
	}
}

static void
_map_build(plane_cell_t *map, uint32_t side, uint32_t palette)
{
	for (uint32_t y = 0; y < side; y++) {
		for (uint32_t x = 0; x < side; x++) {
			const uint32_t c = (3 * (x / SQUARE_TILES) + 5 * (y / SQUARE_TILES)) % COLOURS;

			map[y * side + x] = PLANE_CELL(c, palette, 0);
		}
	}
}

static void
_walls_build(void)
{
	for (uint32_t w = 0; w < WALL_COUNT; w++) {
		const int32_t * const wall = _walls[w];
		fix16_vec3_t * const p = &_points[w * CORNERS];
		const int32_t x[CORNERS] = { wall[0], wall[2], wall[2], wall[0] };
		const int32_t z[CORNERS] = { wall[1], wall[3], wall[3], wall[1] };
		const int32_t y[CORNERS] = { wall[5], wall[5], wall[4], wall[4] };

		for (uint32_t k = 0; k < CORNERS; k++) {
			p[k] = (fix16_vec3_t){ .x = fix16_int32_from(x[k]), .y = fix16_int32_from(y[k]),
			    .z = fix16_int32_from(z[k]) };
			_normals[w * CORNERS + k] = (fix16_vec3_t){ .x = FIX16(0), .y = FIX16(1), .z = FIX16(0) };
			_polygons[w].indices.p[k] = (uint16_t)(w * CORNERS + k);
		}
		_polygon_normals[w] = _normals[0];
		_polygons[w].flags.sort_type = SORT_TYPE_CENTER;
		_polygons[w].flags.plane_type = PLANE_TYPE_DOUBLE;
		_polygons[w].flags.use_texture = false;
		_attributes[w].control.raw = FACE_CTRL;
		_attributes[w].draw_mode.raw = FACE_DRAW_MODE;
		_attributes[w].palette_data.raw = _rgb(_wall_colours[w]).raw;
	}
	_mesh = (mesh_t){
		.points = _points, .points_count = WALL_COUNT * CORNERS, .normals = _normals, .polygons = _polygons,
		.attributes = _attributes, .polygons_count = WALL_COUNT, .polygon_normals = _polygon_normals
	};
}

// The pose number, a square a bit, at the top left.
static void
_counter_insert(uint32_t pose)
{
	for (uint32_t b = 0; b < COUNTER_BITS; b++) {
		const int16_t x = (int16_t)(COUNTER_X + b * COUNTER_STEP - CENTRE_X);
		const int16_t y = (int16_t)(COUNTER_Y - CENTRE_Y);
		const int16_vec2_t points[4] = {
			INT16_VEC2_INITIALIZER(x, y), INT16_VEC2_INITIALIZER(x + COUNTER_DOTS - 1, y),
			INT16_VEC2_INITIALIZER(x + COUNTER_DOTS - 1, y + COUNTER_DOTS - 1),
			INT16_VEC2_INITIALIZER(x, y + COUNTER_DOTS - 1)
		};
		vdp1_cmdt_t cmdt = { 0 };

		vdp1_cmdt_polygon_set(&cmdt);
		cmdt.cmd_pmod = FACE_DRAW_MODE;
		vdp1_cmdt_color_set(&cmdt, ((pose >> b) & 1) ? RGB1555(1, 31, 31, 31) : RGB1555(1, 8, 8, 8));
		vdp1_cmdt_vtx_set(&cmdt, points);
		render_cmdt_nocheck_insert(&cmdt, FIX16(-4.0));
	}
}

static void
_planes_set(const camera_t *camera, uint32_t pose)
{
	const rotation_camera_t eye = {
		.rotation = &camera_matrix_get()->rotation,
		.position = camera->position,
		.focal = fix16_int32_from(FOCAL),
		.centre_x = CENTRE_X,
		.centre_y = CENTRE_Y
	};

#if ROTATION_CAMERA_CONTROL == CONTROL_OLD_FLOOR
	(void)eye;
	const rotation_floor_t ground = {
		.yaw = (angle_t)poses[pose][6],
		.height = (camera->position.y - fix16_int32_from(FLOOR_Y)) * DOTS,
		.horizon = (int16_t)poses[pose][7],
		.focal = FOCAL,
		.centre_x = CENTRE_X,
		.x = (camera->position.x - fix16_int32_from(FLOOR_ORIGIN_X)) * DOTS,
		.y = (fix16_int32_from(FLOOR_ORIGIN_Z) - camera->position.z) * DOTS
	};

	rotation_floor_set(&_layer, ROTATION_PARAM_A, &ground);
#else
	const rotation_surface_t ground = {
		.height = fix16_int32_from(FLOOR_Y), .dots = fix16_int32_from(DOTS),
		.origin_x = fix16_int32_from(FLOOR_ORIGIN_X), .origin_z = fix16_int32_from(FLOOR_ORIGIN_Z),
		.flip_z = FLOOR_FLIP_Z
	};
	const rotation_surface_t top = {
		.height = fix16_int32_from(CEILING_Y), .dots = fix16_int32_from(DOTS),
		.origin_x = fix16_int32_from(CEILING_ORIGIN_X), .origin_z = fix16_int32_from(CEILING_ORIGIN_Z),
		.flip_z = CEILING_FLIP_Z
	};

	(void)pose;
	rotation_camera_set(&_layer, ROTATION_PARAM_A, &eye, &ground);
	rotation_camera_set(&_layer, ROTATION_PARAM_B, &eye, &top);
#endif
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	static rotation_plane_t plane;

	_tiles_build();
	_map_build(_floor_map, FLOOR_SIDE, 0);
	_map_build(_ceiling_map, CEILING_SIDE, 1);
	_walls_build();

	plane = (rotation_plane_t){
		.screen = ROTATION_SCREEN_RBG0,
		.colours = PLANE_BANKS_COLOURS_16,
		.tiles = _tiles,
		.tile_count = COLOURS,
		.big = true,
		.image = {
			{ .map = _floor_map, .map_width = FLOOR_SIDE, .map_height = FLOOR_SIDE,
			  .over = ROTATION_OVER_REPEAT, .plane_pages = FLOOR_PLANE_PAGES },
			{ .map = _ceiling_map, .map_width = CEILING_SIDE, .map_height = CEILING_SIDE,
			  .over = ROTATION_OVER_REPEAT, .plane_pages = CEILING_PLANE_PAGES }
		},
		.palettes = &_palettes[0][0],
		.palette_count = 2,
		.priority = 2,
		.mode = ROTATION_MODE_COEFFICIENT
	};

	rotation_layer_config_t config = ROTATION_LAYER_CONFIG_DEFAULT;

	config.tables_twice = (ROTATION_CAMERA_CONTROL != CONTROL_AT_ONCE);
	rotation_layer_set(&_layer, &plane, 1, &config);

	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	// The VDP1's change in the V blank of the frame's VDP2 commit, so the planes and the walls are one frame's.
	vdp1_sync_interval_set(-1);
	vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT);
	render_perspective_set(DEG2ANGLE(90.0));
	render_near_level_set(7);
	render_far_level_set(2);
	render_sort_depth_set(_sort_lists, SORT_LISTS);

	fix16_mat43_t world;

	fix16_mat43_identity(&world);

	for (uint32_t frame = 0; ; frame++) {
		const uint32_t pose = frame % POSE_COUNT;
		const camera_t camera = {
			.position = { .x = poses[pose][0], .y = poses[pose][1], .z = poses[pose][2] },
			.target = { .x = poses[pose][3], .y = poses[pose][4], .z = poses[pose][5] },
			// With this up the world's +y is up the screen.
			.up = { .x = FIX16(0), .y = FIX16(-1), .z = FIX16(0) }
		};

		camera_lookat(&camera);
		camera_moveto(&camera);

		render_mesh_xform(&_mesh, &world);
		_counter_insert(pose);
		render_end();

		_planes_set(&camera, pose);
#if ROTATION_CAMERA_CONTROL != CONTROL_AT_ONCE
		rotation_tables_put(&_layer);
#endif

		vdp1_sync_render();
		vdp1_sync();
		vdp2_sync();
		vdp1_sync_wait();
		vdp2_sync_wait();
	}
}
