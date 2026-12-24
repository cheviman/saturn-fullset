/**
 *    Name:         subdivide.c
 *    Description:  libmic3d's subdivision test program (#147): draws subdivide.h's floor as its row of
 *                  scene_subdivide_cases says (MIC3D_SUBDIVIDE_CASE), its textured quads whole or as pieces of
 *                  their character, made with tlist_pieces_make and chosen with render_subdivide_set.
 *                  subdivide.py checks what it leaves in VDP1 VRAM and its frame. It leaves the master's time
 *                  for each frame in VDP2 VRAM (frame_time.h), as main.c does. A pieces' limit disc (#375,
 *                  MIC3D_PIECES_LIMIT_CASE) gives them as many columns as its row of scene_pieces_limit_cases says,
 *                  by hand or made. A split disc (#375, MIC3D_SPLIT) draws the same with the mesh's points split
 *                  between the master and the slave, and leaves the slave's time too.
 *                  An auto disc (#959, MIC3D_SUBDIVIDE_AUTO_CASE) has libmic3d pick the pieces, as its row of
 *                  scene_subdivide_auto_cases says.
 *    Version:      0.3.0
 *    Created:      30-11-2026
 *    Modified:     24-12-2026 (0.3.0: the pieces libmic3d picks, #959);
 *                  24-12-2026 (0.2.2: one drawing a list, vdp1_sync_interval_set(-1), #890);
 *                  22-12-2026 (0.2.1: the workarea has no z_values, #955);
 *                  30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#ifdef MIC3D_SUBDIVIDE_AUTO_CASE
#include <mic3d/subdivide_auto.h>
#endif
#include "subdivide.h"
#include "frame_time.h"

// The back screen's colour word, the last word of bank B1, as main.c's.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

// The CPUs libmic3d draws with, as main.c's.
#ifdef MIC3D_SPLIT
#define RENDER_CPUS RENDER_CPUS_SPLIT
#else
#define RENDER_CPUS RENDER_CPUS_MASTER
#endif

#define FRAME_TIME ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + FRAME_TIME_RECORD_OFFSET))

// As main.c's: libmic3d's polygons and sprites are RGB pixels, whose priority is sprite register 0's.
#define SPRITE_PRIORITY 6

// scene_subdivide_cases's columns (the last, the quads drawn as pieces, is subdivide.py's alone).
#define CASE_X 0
#define CASE_Y 1
#define CASE_Z 2
#define CASE_LIT 3
#define CASE_COLUMNS 4
#define CASE_ROWS 5
#define CASE_DISTANCE 6
#define CASE_ORTHO 7
#ifdef MIC3D_PIECES_LIMIT_CASE
#define MIC3D_SUBDIVIDE_CASE SCENE_PIECES_LIMIT_FLOOR
#endif
#ifdef MIC3D_SUBDIVIDE_AUTO_CASE
// scene_subdivide_auto_cases's columns, the first four the others'.
#define CASE_AUTO_LIMIT 4
#define CASE_AUTO_COPIES 5
#define CASE_AUTO_OWN 6
#define CASE(column) \
	scene_subdivide_auto_cases[(MIC3D_SUBDIVIDE_AUTO_CASE * SCENE_SUBDIVIDE_AUTO_CASE_FIELDS) + (column)]
#define AUTO_OWN_PIECES 4
#define TEXTURE_BYTES (SCENE_TEXTURE_WIDTH * SCENE_TEXTURE_HEIGHT * 2)
#else
#define CASE(column) scene_subdivide_cases[(MIC3D_SUBDIVIDE_CASE * SCENE_SUBDIVIDE_CASE_FIELDS) + (column)]
#endif

// scene_pieces_limit_cases's columns.
#define PIECES_LIMIT_COLUMNS 0
#define PIECES_LIMIT_HOW 1
#define PIECES_LIMIT_CASE(column) \
	scene_pieces_limit_cases[(MIC3D_PIECES_LIMIT_CASE * SCENE_PIECES_LIMIT_CASE_FIELDS) + (column)]

// scene_polygons's columns.
#define POLYGON_P0 0
#define POLYGON_SORT 4
#define POLYGON_PLANE 5
#define POLYGON_TEXTURED 6
#define POLYGON_CTRL 7
#define POLYGON_PMOD 8
#define POLYGON_COLR 9
#define POLYGON_TEXTURE_SLOT 10
#define POLYGON_SHADING_SLOT 11

#define POLYGON_CORNERS 4
#define POINT_COUNT (sizeof(scene_points) / sizeof(scene_points[0]) / SCENE_POINT_FIELDS)
#define POLYGON_COUNT (sizeof(scene_polygons) / sizeof(scene_polygons[0]) / SCENE_POLYGON_FIELDS)
#define TEXTURE_COUNT 2

#define GST_TABLE_WORDS 4

// An RGB1555 word: bit 15 set, green in bits 9-5, blue in 14-10.
#define COLOR_MSB 0x8000
#define COLOR_GREEN_SHIFT 5
#define COLOR_BLUE_SHIFT 10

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

static texture_t _textures[TEXTURE_COUNT];
// Slot 0's pieces only: slot 1 is past the count, so it has none.
static texture_pieces_t _pieces[SCENE_TEXTURE_SLOT_PIECES + 1];

static vdp1_gouraud_table_t _gouraud[SCENE_GST_COUNT];
static vdp1_gouraud_table_t _light_gouraud[SCENE_LIGHT_GST_COUNT];

static fix16_vec3_t _points[POINT_COUNT];
static fix16_vec3_t _normals[POINT_COUNT];
static polygon_t _polygons[POLYGON_COUNT];
static attribute_t _attributes[POLYGON_COUNT];
static mesh_t _mesh;
static fix16_mat43_t _world;

static cpu_perf_t _master_time;

#ifdef MIC3D_SUBDIVIDE_AUTO_CASE
static subdivide_auto_t _auto;
static texture_cache_entry_t _auto_records[8];
#endif

static void _textures_set(void);
#ifdef MIC3D_PIECES_LIMIT_CASE
static void _pieces_limit_set(void);
#endif
#ifdef MIC3D_SUBDIVIDE_AUTO_CASE
static void _auto_set(void);
#endif
static void _gouraud_set(void);
static void _floor_set(void);

void
user_init(void)
{
	// libmic3d draws 352x224, the VDP2's normal B horizontal mode, as main.c.
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B,
	    VDP2_TVMD_VERT_224);
	const rgb1555_t back_color = { .raw = SCENE_BACK_COLOR };
	vdp2_scrn_back_color_set(BACK_VRAM, back_color);
	vdp2_tvmd_display_set();
}

void
main(void)
{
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
#ifndef MIC3D_SUBDIVIDE_AUTO_CASE
	if (CASE(CASE_ORTHO) != 0) {
		camera_type_set(CAMERA_TYPE_ORTHOGRAPHIC);
		render_orthographic_set(CASE(CASE_ORTHO));
	}
#endif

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

	_textures_set();
	_gouraud_set();
	_floor_set();

	if (CASE(CASE_LIT) != 0) {
		const fix16_vec3_t dir = {
			.x = scene_light_dir[0],
			.y = scene_light_dir[1],
			.z = scene_light_dir[2]
		};
		const rgb1555_t color = { .raw = SCENE_LIGHT_COLOR };

		light_dir_set(0, &dir);
		light_color_set(0, color);
		light_toggle(0, true);
		render_enable(RENDER_FLAGS_LIGHTING);
	}

#ifdef MIC3D_SUBDIVIDE_AUTO_CASE
	_auto_set();
#else
	render_subdivide_set((CASE(CASE_DISTANCE) == SCENE_SUBDIVIDE_ALWAYS)
	    ? RENDER_SUBDIVIDE_ALWAYS
	    : fix16_int32_from(CASE(CASE_DISTANCE)));
#endif

	cpu_perf_init();
	render_cpus_set(RENDER_CPUS);

	while (true) {
		cpu_perf_clear(&_master_time);
		cpu_perf_start(&_master_time);

		render_mesh_xform(&_mesh, &_world);
		render_end();

		cpu_perf_stop(&_master_time);

		FRAME_TIME[FRAME_TIME_W_MASTER_TICKS] = cpu_perf_ticks_get(&_master_time);
		FRAME_TIME[FRAME_TIME_W_MASTER_US] = cpu_perf_us_get(&_master_time);
#ifdef MIC3D_SPLIT
		FRAME_TIME[FRAME_TIME_W_SLAVE_TICKS] = cpu_perf_ticks_get(render_slave_perf_get());
		FRAME_TIME[FRAME_TIME_W_SLAVE_US] = cpu_perf_us_get(render_slave_perf_get());
#else
		FRAME_TIME[FRAME_TIME_W_SLAVE_TICKS] = 0;
		FRAME_TIME[FRAME_TIME_W_SLAVE_US] = 0;
#endif
		FRAME_TIME[FRAME_TIME_W_CPUS] = RENDER_CPUS;
		FRAME_TIME[FRAME_TIME_W_DONE] = FRAME_TIME_DONE;

		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}
}

// The two characters, the texture list and slot 0's pieces, made from its character in VDP1 VRAM.
static void
_textures_set(void)
{
	volatile uint16_t * const place = (volatile uint16_t *)VDP1_VRAM(SCENE_TEXTURE_VRAM);
	for (uint32_t y = 0; y < SCENE_TEXTURE_HEIGHT; y++) {
		for (uint32_t x = 0; x < SCENE_TEXTURE_WIDTH; x++) {
			place[(y * SCENE_TEXTURE_WIDTH) + x] = COLOR_MSB | x | (y << COLOR_GREEN_SHIFT) |
			    (SCENE_PLACE_BLUE << COLOR_BLUE_SHIFT);
		}
	}
	volatile uint16_t * const plain = (volatile uint16_t *)VDP1_VRAM(SCENE_PLAIN_VRAM);
	for (uint32_t i = 0; i < SCENE_PLAIN_WIDTH * SCENE_PLAIN_HEIGHT; i++) {
		plain[i] = SCENE_PLAIN_COLOR;
	}

	_textures[SCENE_TEXTURE_SLOT_PIECES].vram_index = TEXTURE_VRAM_INDEX(VDP1_VRAM(SCENE_TEXTURE_VRAM));
	_textures[SCENE_TEXTURE_SLOT_PIECES].size = TEXTURE_SIZE(SCENE_TEXTURE_WIDTH, SCENE_TEXTURE_HEIGHT);
	_textures[SCENE_TEXTURE_SLOT_PLAIN].vram_index = TEXTURE_VRAM_INDEX(VDP1_VRAM(SCENE_PLAIN_VRAM));
	_textures[SCENE_TEXTURE_SLOT_PLAIN].size = TEXTURE_SIZE(SCENE_PLAIN_WIDTH, SCENE_PLAIN_HEIGHT);
	tlist_set(_textures, TEXTURE_COUNT);

#if defined(MIC3D_SUBDIVIDE_AUTO_CASE)
	if (CASE(CASE_AUTO_OWN) == 0) {
		return;
	}
	(void)tlist_pieces_make(&_pieces[SCENE_TEXTURE_SLOT_PIECES], &_textures[SCENE_TEXTURE_SLOT_PIECES],
	    VDP1_CMDT_CM_RGB_32768, AUTO_OWN_PIECES, AUTO_OWN_PIECES, VDP1_VRAM(SCENE_PIECES_VRAM));
#elif defined(MIC3D_PIECES_LIMIT_CASE)
	_pieces_limit_set();
#else
	(void)tlist_pieces_make(&_pieces[SCENE_TEXTURE_SLOT_PIECES], &_textures[SCENE_TEXTURE_SLOT_PIECES],
	    VDP1_CMDT_CM_RGB_32768, CASE(CASE_COLUMNS), CASE(CASE_ROWS), VDP1_VRAM(SCENE_PIECES_VRAM));
#endif
	tlist_pieces_set(_pieces, sizeof(_pieces) / sizeof(_pieces[0]));
}

#ifdef MIC3D_PIECES_LIMIT_CASE
// Slot 0's pieces as the disc's row of scene_pieces_limit_cases says (#375).
static void
_pieces_limit_set(void)
{
	texture_pieces_t * const pieces = &_pieces[SCENE_TEXTURE_SLOT_PIECES];

	if (PIECES_LIMIT_CASE(PIECES_LIMIT_HOW) == SCENE_PIECES_MADE) {
		(void)tlist_pieces_make(pieces, &_textures[SCENE_TEXTURE_SLOT_PIECES], VDP1_CMDT_CM_RGB_32768,
		    PIECES_LIMIT_CASE(PIECES_LIMIT_COLUMNS), 1, VDP1_VRAM(SCENE_PIECES_VRAM));
		return;
	}

	pieces->vram_index = _textures[SCENE_TEXTURE_SLOT_PLAIN].vram_index;
	pieces->size = _textures[SCENE_TEXTURE_SLOT_PLAIN].size;
	pieces->stride = 0;
	pieces->columns = PIECES_LIMIT_CASE(PIECES_LIMIT_COLUMNS);
	pieces->rows = 1;
}
#endif

#ifdef MIC3D_SUBDIVIDE_AUTO_CASE
// The pieces libmic3d picks, their copies where the program's are in the other discs, or after them.
static void
_auto_set(void)
{
	const uint32_t copies = CASE(CASE_AUTO_COPIES);
	const uint32_t own = CASE(CASE_AUTO_OWN);
	const subdivide_auto_config_t config = {
		.vram = (copies != 0) ? (void *)VDP1_VRAM(SCENE_PIECES_VRAM + ((own != 0) ? TEXTURE_BYTES : 0)) : NULL,
		.vram_size = copies * TEXTURE_BYTES,
		.records = _auto_records,
		.records_count = sizeof(_auto_records) / sizeof(_auto_records[0]),
		.limit = (CASE(CASE_AUTO_LIMIT) != SCENE_AUTO_NEVER) ? CASE(CASE_AUTO_LIMIT) : 0
	};

	if (subdivide_auto_init(&_auto, &config) != 0) {
		return;
	}

	render_subdivide_auto_set(&_auto);
	if (CASE(CASE_AUTO_LIMIT) == SCENE_AUTO_NEVER) {
		render_subdivide_set(RENDER_SUBDIVIDE_NEVER);
	} else {
		render_subdivide_set((own != 0) ? fix16_int32_from(own) : RENDER_SUBDIVIDE_ALWAYS);
	}
}
#endif

// The program's Gouraud table and libmic3d's pool.
static void
_gouraud_set(void)
{
	for (uint32_t i = 0; i < SCENE_GST_COUNT; i++) {
		for (uint32_t j = 0; j < GST_TABLE_WORDS; j++) {
			_gouraud[i].colors[j].raw = scene_gouraud[(i * GST_TABLE_WORDS) + j];
		}
	}
	gst_set(VDP1_VRAM(SCENE_GST_VRAM));
	gst_put(_gouraud, SCENE_GST_COUNT);
	gst_put_wait();

	volatile uint16_t * const pool = (volatile uint16_t *)VDP1_VRAM(SCENE_LIGHT_GST_VRAM);
	for (uint32_t i = 0; i < SCENE_LIGHT_GST_COUNT * GST_TABLE_WORDS; i++) {
		pool[i] = SCENE_LIGHT_GST_FILL;
	}
	light_gst_set(_light_gouraud, SCENE_LIGHT_GST_COUNT, VDP1_VRAM(SCENE_LIGHT_GST_VRAM));
}

static void
_floor_set(void)
{
	for (uint32_t i = 0; i < POINT_COUNT; i++) {
		_points[i].x = fix16_int32_from(scene_points[(i * SCENE_POINT_FIELDS) + 0]);
		_points[i].y = fix16_int32_from(scene_points[(i * SCENE_POINT_FIELDS) + 1]);
		_points[i].z = fix16_int32_from(scene_points[(i * SCENE_POINT_FIELDS) + 2]);
		_normals[i].x = scene_normals[(i * SCENE_POINT_FIELDS) + 0];
		_normals[i].y = scene_normals[(i * SCENE_POINT_FIELDS) + 1];
		_normals[i].z = scene_normals[(i * SCENE_POINT_FIELDS) + 2];
	}

	for (uint32_t i = 0; i < POLYGON_COUNT; i++) {
		const uint16_t * const row = &scene_polygons[i * SCENE_POLYGON_FIELDS];

		_polygons[i].flags.sort_type = (sort_type_t)row[POLYGON_SORT];
		_polygons[i].flags.plane_type = (plane_type_t)row[POLYGON_PLANE];
		_polygons[i].flags.use_texture = (row[POLYGON_TEXTURED] != 0);
		for (uint32_t p = 0; p < POLYGON_CORNERS; p++) {
			_polygons[i].indices.p[p] = row[POLYGON_P0 + p];
		}

		_attributes[i].control.raw = row[POLYGON_CTRL];
		_attributes[i].draw_mode.raw = row[POLYGON_PMOD];
		_attributes[i].palette_data.raw = row[POLYGON_COLR];
		_attributes[i].texture_slot = row[POLYGON_TEXTURE_SLOT];
		_attributes[i].shading_slot = row[POLYGON_SHADING_SLOT];
	}

	_mesh.points = _points;
	_mesh.points_count = POINT_COUNT;
	_mesh.normals = _normals;
	_mesh.polygons = _polygons;
	_mesh.attributes = _attributes;
	_mesh.polygons_count = POLYGON_COUNT;
#ifdef MIC3D_SUBDIVIDE_AUTO_CASE
	mesh_bound_make(&_mesh);
#endif

	fix16_mat43_identity(&_world);
	fix16_mat33_y_rotate(&_world.rotation, SCENE_FLOOR_TURN, &_world.rotation);
	_world.translation.x = fix16_int32_from(CASE(CASE_X));
	_world.translation.y = fix16_int32_from(CASE(CASE_Y));
	_world.translation.z = fix16_int32_from(CASE(CASE_Z));
}
