/**
 *    Name:         room.c
 *    Description:  libmic3d's corridor test program (#959): draws room.h's corridor at each step whole, in pieces the
 *                  program prepared (tlist_pieces_make, render_subdivide_set) and in the pieces libmic3d picks
 *                  (render_subdivide_auto_set), and leaves each way's commands, the master's time and the VDP1's in
 *                  VDP2 VRAM, for room.py.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <cpu/perf.h>
#include <janus.h>
#include <mic3d.h>
#include <mic3d/subdivide_auto.h>
#include <perf_meter.h>

#include "room.h"

#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(2, 0))
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)

#define SPRITE_PRIORITY	6
#define SORT_LISTS	256
#define RECORDS_COUNT	32

// A distorted sprite (CMDCTRL's command 2) in RGB code, with no transparent dots nor end codes (CMDPMOD's SPD and ECD,
// ST-013-R3 §6.3, p. 86 on).
#define FACE_CTRL	0x1002
#define FACE_PMOD	0x00E8

static_assert(ROOM_RECORD_OFFSET == 0x40000);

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

static fix16_vec3_t _points[ROOM_POINTS];
static polygon_t _polygons[ROOM_FACES];
static attribute_t _attributes[ROOM_FACES];
static mesh_t _mesh;
static fix16_mat43_t _world;

static texture_t _textures[ROOM_TEXTURES];
static texture_pieces_t _pieces[ROOM_TEXTURES];
static subdivide_auto_t _auto;
static texture_cache_entry_t _records[RECORDS_COUNT];

static void _textures_make(void);
static void _corridor_make(void);
static void _camera_place(uint32_t step);
static void _way_set(uint32_t way);
static uint32_t _frame_draw(void);

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	const rgb1555_t back_color = { .raw = 0x8000 };
	vdp2_scrn_back_color_set(BACK_VRAM, back_color);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	for (uint32_t i = 0; i < (ROOM_W_ROWS + (ROOM_STEPS * ROOM_WAYS * ROOM_ROW_WORDS)); i++) {
		RECORD[i] = 0;
	}

	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);

	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	vdp1_sync_interval_set(-1);

	render_perspective_set(DEG2ANGLE(90.0f));
	render_near_level_set(7);
	render_far_level_set(1);
	render_sort_depth_set(_sort_lists, SORT_LISTS);

	_textures_make();
	_corridor_make();

	const subdivide_auto_config_t config = {
		.vram = (void *)VDP1_VRAM(ROOM_AUTO_VRAM),
		.vram_size = ROOM_AUTO_BYTES,
		.records = _records,
		.records_count = RECORDS_COUNT
	};

	const int made __unused = subdivide_auto_init(&_auto, &config);
	assert(made == 0);

	const perf_meter_config_t meter = { .output = PERF_METER_OUTPUT_PROGRAM };
	perf_meter_init(&meter);

	cpu_perf_t master;

	cpu_perf_clear(&master);
	cpu_perf_start(&master);
	RECORD[ROOM_W_CLOCK] = cpu_perf_clock_get();
	RECORD[ROOM_W_CLOCK_DIV] = master.clock_div;

	// Each way goes down the whole corridor, so that libmic3d's copies are asked for as in a game, a frame at a time
	for (uint32_t way = 0; way < ROOM_WAYS; way++) {
		_way_set(way);

		// One frame more: the VDP1's time of a list is known once the next one goes
		for (uint32_t step = 0; step <= ROOM_STEPS; step++) {
			_camera_place(min(step, (uint32_t)(ROOM_STEPS - 1)));

			const uint32_t ticks = _frame_draw();
			perf_meter_frame_t frame;

			perf_meter_frame_get(&frame);

			if (step != 0) {
				RECORD[ROOM_W_ROWS + (((((step - 1) * ROOM_WAYS) + way) * ROOM_ROW_WORDS) + ROOM_ROW_VDP1)] =
				    ((uint32_t)frame.vdp1.mark << ROOM_MARK_SHIFT) | frame.vdp1.ticks;
			}
			if (step == ROOM_STEPS) {
				break;
			}

			volatile uint32_t * const row = &RECORD[ROOM_W_ROWS + (((step * ROOM_WAYS) + way) * ROOM_ROW_WORDS)];

			row[ROOM_ROW_MASTER] = ticks;
			row[ROOM_ROW_COMMANDS] = render_cmdt_count_get();
			row[ROOM_ROW_COPIES] = (way == ROOM_WAY_AUTO) ? subdivide_auto_stats_get(&_auto)->copied : 0;
		}
	}

	RECORD[ROOM_W_DONE] = ROOM_DONE;

	// The last way's last step stays for the picture
	while (true) {
		(void)_frame_draw();
	}
}

// bench.h's frame: the mesh while the VDP1 draws the last list, the wait, and render_end with the VDP1 at rest. Returns
// the master's ticks without the wait.
static uint32_t
_frame_draw(void)
{
	cpu_perf_t master;

	cpu_perf_clear(&master);
	cpu_perf_start(&master);
	render_mesh_xform(&_mesh, &_world);
	cpu_perf_stop(&master);

	vdp1_sync_wait();
	perf_meter_update();

	cpu_perf_start(&master);
	render_end();
	cpu_perf_stop(&master);

	vdp1_sync_render();
	vdp1_sync();

	return cpu_perf_ticks_get(&master);
}

static void
_way_set(uint32_t way)
{
	render_subdivide_auto_set((way == ROOM_WAY_AUTO) ? &_auto : NULL);
	tlist_pieces_set((way == ROOM_WAY_HAND) ? _pieces : NULL, ROOM_TEXTURES);

	switch (way) {
	case ROOM_WAY_WHOLE:
		render_subdivide_set(RENDER_SUBDIVIDE_NEVER);
		break;
	case ROOM_WAY_HAND:
		render_subdivide_set(fix16_int32_from(ROOM_HAND_DISTANCE));
		break;
	default:
		render_subdivide_set(RENDER_SUBDIVIDE_ALWAYS);
		break;
	}
}

// A board of squares, each texture of its own colour, and the program's copies of them cut in pieces.
static void
_textures_make(void)
{
	static const uint16_t dark[ROOM_TEXTURES] = { 0x8010, 0x8200, 0xC000, 0x8210 };

	for (uint32_t t = 0; t < ROOM_TEXTURES; t++) {
		volatile uint16_t * const dots =
		    (volatile uint16_t *)VDP1_VRAM(ROOM_TEXTURE_VRAM + (t * ROOM_TEXTURE_BYTES));

		for (uint32_t i = 0; i < (ROOM_TEXTURE_SIDE * ROOM_TEXTURE_SIDE); i++) {
			const uint32_t x = i % ROOM_TEXTURE_SIDE;
			const uint32_t y = i / ROOM_TEXTURE_SIDE;

			dots[i] = ((((x / 4) ^ (y / 4)) & 1) != 0) ? 0xFFFF : dark[t];
		}

		_textures[t].vram_index = TEXTURE_VRAM_INDEX(VDP1_VRAM(ROOM_TEXTURE_VRAM + (t * ROOM_TEXTURE_BYTES)));
		_textures[t].size = TEXTURE_SIZE(ROOM_TEXTURE_SIDE, ROOM_TEXTURE_SIDE);
		(void)tlist_pieces_make(&_pieces[t], &_textures[t], VDP1_CMDT_CM_RGB_32768, ROOM_HAND_PIECES,
		    ROOM_HAND_PIECES, VDP1_VRAM(ROOM_HAND_VRAM + (t * ROOM_TEXTURE_BYTES)));
	}

	tlist_set(_textures, ROOM_TEXTURES);
}

// Rings of four points, the corridor's corners, and between two of them a square for each side.
static void
_corridor_make(void)
{
	static const int32_t corners[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };

	for (uint32_t i = 0; i < ROOM_POINTS; i++) {
		_points[i].x = fix16_int32_from(corners[i % 4][0] * ROOM_HALF);
		_points[i].y = fix16_int32_from(corners[i % 4][1] * ROOM_HALF);
		_points[i].z = -fix16_int32_from((i / 4) * ROOM_CELL);
	}

	for (uint32_t i = 0; i < ROOM_FACES; i++) {
		const uint32_t ring = i & ~3U;
		const uint32_t side = i & 3;

		_polygons[i].flags.sort_type = SORT_TYPE_CENTER;
		_polygons[i].flags.plane_type = PLANE_TYPE_DOUBLE;
		_polygons[i].flags.use_texture = true;
		_polygons[i].indices.p[0] = ring + side;
		_polygons[i].indices.p[1] = ring + ((side + 1) & 3);
		_polygons[i].indices.p[2] = ring + 4 + ((side + 1) & 3);
		_polygons[i].indices.p[3] = ring + 4 + side;

		_attributes[i].control.raw = FACE_CTRL;
		_attributes[i].draw_mode.raw = FACE_PMOD;
		_attributes[i].texture_slot = side;
	}

	_mesh.points = _points;
	_mesh.points_count = ROOM_POINTS;
	_mesh.polygons = _polygons;
	_mesh.attributes = _attributes;
	_mesh.polygons_count = ROOM_FACES;
	mesh_bound_make(&_mesh);

	fix16_mat43_identity(&_world);
}

static void
_camera_place(uint32_t step)
{
	const fix16_t z = -fix16_int32_from(2) - ((fix16_int32_from(ROOM_CELL) / ROOM_STEPS) * (int32_t)step);
	const camera_t camera = {
		.position = { .x = FIX16(1.0f), .y = FIX16(0.5f), .z = z },
		.target = { .x = FIX16(-1.0f), .y = 0, .z = z - FIX16(16.0f) },
		.up = { .x = 0, .y = FIX16(-1.0f), .z = 0 }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);
}
