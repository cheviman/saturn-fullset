/**
 *    Name:         portal.c
 *    Description:  The test of what a portal does with the faces that cross its sides (#1016): draws portal.h's wall
 *                  whole, in the VDP1's user clipping and already cut, and a floor whole and cut by the near plane,
 *                  with each CPU setting, and leaves the times and the pictures' hashes in VDP2 VRAM, for portal.py.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: a portal all of whose faces are left out, and a command in one, #1021)
 *    Author:       Sebastian Toyos
 */

#include <cpu/perf.h>
#include <dbgio.h>
#include <janus.h>
#include <mic3d.h>
#include <perf_meter.h>

#include "portal.h"

#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(2, 0))
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)

#define SPRITE_PRIORITY	6
#define SPRITE_HIDDEN	0
#define SORT_LISTS	256

// A distorted sprite (CMDCTRL's command 2) in RGB code, with no transparent dots nor end codes (CMDPMOD's SPD and ECD,
// ST-013-R3 §6.3, p. 86 on).
#define FACE_CTRL	0x1002
#define FACE_PMOD	0x00E8
// A polygon in RGB code, and its colour.
#define COMMAND_CTRL	0x0004
#define COMMAND_PMOD	0x00C0
#define COMMAND_COLOR	0x801F

// The frame buffer the VDP1 draws in, at 16 bits a dot: 512 dots a row (ST-013-R3 2.2, p. 16).
#define FRAME_BUFFER		0x25C80000UL
#define FRAME_BUFFER_PITCH	1024
#define WIDTH			320
#define HEIGHT			224
// The opening on the screen: 10 dots a unit of the wall, both its sides' dots in it.
#define DOTS_UNIT		10
#define OPENING_LEFT		((WIDTH / 2) - (PORTAL_HALF_WIDTH * DOTS_UNIT))
#define OPENING_RIGHT		((WIDTH / 2) + (PORTAL_HALF_WIDTH * DOTS_UNIT))
#define OPENING_TOP		((HEIGHT / 2) - (PORTAL_HALF_HEIGHT * DOTS_UNIT))
#define OPENING_BOTTOM		((HEIGHT / 2) + (PORTAL_HALF_HEIGHT * DOTS_UNIT))

static_assert(PORTAL_RECORD_OFFSET == 0x40000);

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

static fix16_vec3_t _wall_points[PORTAL_POINTS];
static polygon_t _wall_polygons[PORTAL_FACES];
static fix16_vec3_t _cut_points[PORTAL_POINTS];
static polygon_t _cut_polygons[PORTAL_FACES];
static fix16_vec3_t _floor_points[(PORTAL_CROSSING + 1) * 2];
static polygon_t _floor_polygons[PORTAL_CROSSING];
static attribute_t _attributes[PORTAL_FACES];
static mesh_t _wall;
static mesh_t _cut;
static mesh_t _floor;
static mesh_t _corner;
static fix16_mat43_t _world;
static fix16_vec3_t _opening[4];

static texture_t _texture;

static void _texture_make(void);
static void _grid_make(mesh_t *mesh, fix16_vec3_t *points, polygon_t *polygons, bool cut);
static void _floor_make(void);
static void _command_insert(void);
static uint32_t _frame_draw(uint32_t way);
static uint32_t _picture_read(uint32_t *outside);
static void _page_show(void);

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
	for (uint32_t i = 0; i < (PORTAL_W_ROWS + (PORTAL_WAYS * PORTAL_CPUS * PORTAL_ROW_WORDS)); i++) {
		RECORD[i] = 0;
	}

	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	env.erase_color.raw = 0;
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

	const camera_t camera = {
		.position = { .x = 0, .y = 0, .z = 0 },
		.target = { .x = 0, .y = 0, .z = FIX16(-16.0f) },
		.up = { .x = 0, .y = FIX16(-1.0f), .z = 0 }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);
	fix16_mat43_identity(&_world);

	_texture_make();

	for (uint32_t i = 0; i < PORTAL_FACES; i++) {
		_attributes[i].control.raw = FACE_CTRL;
		_attributes[i].draw_mode.raw = FACE_PMOD;
		_attributes[i].texture_slot = 0;
	}
	_grid_make(&_wall, _wall_points, _wall_polygons, false);
	_grid_make(&_cut, _cut_points, _cut_polygons, true);
	_corner = _wall;
	_corner.polygons_count = 1;
	_floor_make();

	for (uint32_t i = 0; i < 4; i++) {
		_opening[i].x = fix16_int32_from((((i == 0) || (i == 3)) ? -PORTAL_HALF_WIDTH : PORTAL_HALF_WIDTH)) / 2;
		_opening[i].y = fix16_int32_from((i < 2) ? -PORTAL_HALF_HEIGHT : PORTAL_HALF_HEIGHT) / 2;
		_opening[i].z = -fix16_int32_from(PORTAL_DEPTH) / 2;
	}

	const perf_meter_config_t meter = { .output = PERF_METER_OUTPUT_PROGRAM };
	perf_meter_init(&meter);

	cpu_perf_t master;

	cpu_perf_clear(&master);
	cpu_perf_start(&master);
	RECORD[PORTAL_W_CLOCK] = cpu_perf_clock_get();
	RECORD[PORTAL_W_CLOCK_DIV] = master.clock_div;

	for (uint32_t cpus = 0; cpus < PORTAL_CPUS; cpus++) {
		render_cpus_set((cpus == 0) ? RENDER_CPUS_MASTER : RENDER_CPUS_SPLIT);

		for (uint32_t way = 0; way < PORTAL_WAYS; way++) {
			volatile uint32_t * const row =
			    &RECORD[PORTAL_W_ROWS + (((cpus * PORTAL_WAYS) + way) * PORTAL_ROW_WORDS)];
			perf_meter_frame_t frame;

			for (uint32_t i = 0; i < PORTAL_FRAMES; i++) {
				row[PORTAL_ROW_MASTER] = _frame_draw(way);
				vdp1_sync_render();
				vdp1_sync();
			}
			row[PORTAL_ROW_COMMANDS] = render_cmdt_count_get();

			// One frame more: the VDP1's time of a list is known once the next one goes. That one is drawn whole
			// and read before the frame buffers change
			(void)_frame_draw(way);
			perf_meter_frame_get(&frame);
			row[PORTAL_ROW_VDP1] = ((uint32_t)frame.vdp1.mark << PORTAL_MARK_SHIFT) | frame.vdp1.ticks;

			vdp1_sync_render();
			while (vdp1_transfer_status_get().cef == 0) {
			}

			uint32_t outside;

			row[PORTAL_ROW_INSIDE] = _picture_read(&outside);
			row[PORTAL_ROW_OUTSIDE] = outside;
			vdp1_sync();
		}
	}

	RECORD[PORTAL_W_DONE] = PORTAL_DONE;

	vdp1_sync_wait();
	_page_show();

	while (true) {
	}
}

// bench.h's frame: the mesh while the VDP1 draws the last list, the wait, and render_end with the VDP1 at rest. Returns
// the master's ticks without the wait.
static uint32_t
_frame_draw(uint32_t way)
{
	cpu_perf_t master;

	render_cull_set((way == PORTAL_WAY_WHOLE) ? (RENDER_CULL_ALL & ~RENDER_CULL_PORTAL_FACES) : RENDER_CULL_ALL);

	cpu_perf_clear(&master);
	cpu_perf_start(&master);
	switch (way) {
	case PORTAL_WAY_CUT:
		render_mesh_xform(&_cut, &_world);
		break;
	case PORTAL_WAY_AHEAD:
	case PORTAL_WAY_NEAR:
		_world.translation.z = (way == PORTAL_WAY_AHEAD) ? -fix16_int32_from(PORTAL_FLOOR_SIDE) : 0;
		render_mesh_xform(&_floor, &_world);
		_world.translation.z = 0;
		break;
	case PORTAL_WAY_OUTSIDE:
	case PORTAL_WAY_COMMAND:
		if (render_portal_enter(_opening)) {
			render_mesh_xform(&_corner, &_world);
			if (way == PORTAL_WAY_COMMAND) {
				_command_insert();
			}
		}
		render_portal_leave();
		break;
	default:
		if (render_portal_enter(_opening)) {
			render_mesh_xform(&_wall, &_world);
		}
		render_portal_leave();
		break;
	}
	cpu_perf_stop(&master);

	vdp1_sync_wait();
	perf_meter_update();

	cpu_perf_start(&master);
	render_end();
	cpu_perf_stop(&master);

	return cpu_perf_ticks_get(&master);
}

static void
_command_insert(void)
{
	const vdp1_cmdt_t cmdt = {
		.cmd_ctrl = COMMAND_CTRL,
		.cmd_pmod = COMMAND_PMOD,
		.cmd_colr = COMMAND_COLOR,
		.cmd_vertices = {
			{ .x = -PORTAL_COMMAND_X, .y = -PORTAL_COMMAND_Y },
			{ .x = PORTAL_COMMAND_X, .y = -PORTAL_COMMAND_Y },
			{ .x = PORTAL_COMMAND_X, .y = PORTAL_COMMAND_Y },
			{ .x = -PORTAL_COMMAND_X, .y = PORTAL_COMMAND_Y }
		}
	};

	render_cmdt_insert(&cmdt, -fix16_int32_from(PORTAL_DEPTH));
}

// The hash of the dots inside the opening (FNV-1a over 16-bit words), and how many are drawn outside it.
static uint32_t
_picture_read(uint32_t *outside)
{
	uint32_t h = 0x811C9DC5UL;

	*outside = 0;
	for (int32_t y = 0; y < HEIGHT; y++) {
		const volatile uint16_t * const row = (const volatile uint16_t *)(FRAME_BUFFER + (y * FRAME_BUFFER_PITCH));

		for (int32_t x = 0; x < WIDTH; x++) {
			const uint32_t dot = row[x];

			if ((x >= OPENING_LEFT) && (x <= OPENING_RIGHT) && (y >= OPENING_TOP) && (y <= OPENING_BOTTOM)) {
				h = (h ^ dot) * 0x01000193UL;
			} else {
				*outside += (dot != 0);
			}
		}
	}

	return h;
}

// Every dot another colour, so that one out of its place changes the hash.
static void
_texture_make(void)
{
	volatile uint16_t * const dots = (volatile uint16_t *)VDP1_VRAM(PORTAL_TEXTURE_VRAM);

	for (uint32_t i = 0; i < (PORTAL_TEXTURE_SIDE * PORTAL_TEXTURE_SIDE); i++) {
		dots[i] = 0x8000 | (0x0421 + (i * 13));
	}

	_texture.vram_index = TEXTURE_VRAM_INDEX(VDP1_VRAM(PORTAL_TEXTURE_VRAM));
	_texture.size = TEXTURE_SIZE(PORTAL_TEXTURE_SIDE, PORTAL_TEXTURE_SIDE);
	tlist_set(&_texture, 1);
}

static void
_face_set(polygon_t *polygon, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
	polygon->flags.sort_type = SORT_TYPE_CENTER;
	polygon->flags.plane_type = PLANE_TYPE_DOUBLE;
	polygon->flags.use_texture = true;
	polygon->indices.p[0] = a;
	polygon->indices.p[1] = b;
	polygon->indices.p[2] = c;
	polygon->indices.p[3] = d;
}

// The wall, or, cut, the squares the opening shows with their points past its sides on them.
static void
_grid_make(mesh_t *mesh, fix16_vec3_t *points, polygon_t *polygons, bool cut)
{
	uint32_t count = 0;

	for (int32_t r = 0; r <= PORTAL_ROWS; r++) {
		for (int32_t c = 0; c <= PORTAL_COLUMNS; c++) {
			int32_t x = (c - (PORTAL_COLUMNS / 2)) * PORTAL_SIDE;
			int32_t y = (r - (PORTAL_ROWS / 2)) * PORTAL_SIDE;

			if (cut) {
				x = clamp(x, -PORTAL_HALF_WIDTH, PORTAL_HALF_WIDTH);
				y = clamp(y, -PORTAL_HALF_HEIGHT, PORTAL_HALF_HEIGHT);
			}

			fix16_vec3_t * const point = &points[(r * (PORTAL_COLUMNS + 1)) + c];

			point->x = fix16_int32_from(x);
			point->y = fix16_int32_from(y);
			point->z = -fix16_int32_from(PORTAL_DEPTH);

			if ((r == PORTAL_ROWS) || (c == PORTAL_COLUMNS)) {
				continue;
			}
			// A square is seen when it has a side inside the opening each way
			if (cut && ((abs((c * 2) - PORTAL_COLUMNS + 1) * PORTAL_SIDE >= ((PORTAL_HALF_WIDTH * 2) + PORTAL_SIDE)) ||
			    (abs((r * 2) - PORTAL_ROWS + 1) * PORTAL_SIDE >= ((PORTAL_HALF_HEIGHT * 2) + PORTAL_SIDE)))) {
				continue;
			}

			const uint32_t first = (r * (PORTAL_COLUMNS + 1)) + c;

			_face_set(&polygons[count], first, first + 1, first + PORTAL_COLUMNS + 2, first + PORTAL_COLUMNS + 1);
			count++;
		}
	}

	mesh->points = points;
	mesh->points_count = PORTAL_POINTS;
	mesh->polygons = polygons;
	mesh->attributes = _attributes;
	mesh->polygons_count = count;
	mesh_bound_make(mesh);
}

// A row of squares across the view under the eye, from 2 units behind it on.
static void
_floor_make(void)
{
	for (uint32_t i = 0; i <= PORTAL_CROSSING; i++) {
		for (uint32_t far = 0; far < 2; far++) {
			fix16_vec3_t * const point = &_floor_points[(i * 2) + far];

			point->x = fix16_int32_from((int32_t)i - (PORTAL_CROSSING / 2)) / 2;
			point->y = fix16_int32_from(1);
			point->z = fix16_int32_from((far != 0) ? (2 - PORTAL_FLOOR_SIDE) : 2);
		}
		if (i < PORTAL_CROSSING) {
			_face_set(&_floor_polygons[i], i * 2, (i * 2) + 2, (i * 2) + 3, (i * 2) + 1);
		}
	}

	_floor.points = _floor_points;
	_floor.points_count = (PORTAL_CROSSING + 1) * 2;
	_floor.polygons = _floor_polygons;
	_floor.attributes = _attributes;
	_floor.polygons_count = PORTAL_CROSSING;
	mesh_bound_make(&_floor);
}

// The record on the screen, for a console.
static void
_page_show(void)
{
	static const char * const names[PORTAL_WAYS] = { "whole", "clip", "cut", "ahead", "near", "out", "cmd" };

	vdp2_sprite_priority_set(0, SPRITE_HIDDEN);
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1HMIC3D PORTAL FACES #1016");
	dbgio_printf("\x1b[3;1Hclock %lu, %lu counts a tick", (unsigned long)RECORD[PORTAL_W_CLOCK],
	    8UL << (2 * RECORD[PORTAL_W_CLOCK_DIV]));
	dbgio_printf("\x1b[5;1Hway     master  vdp1  cmds  dots out");
	for (uint32_t i = 0; i < (PORTAL_WAYS * PORTAL_CPUS); i++) {
		const volatile uint32_t * const row = &RECORD[PORTAL_W_ROWS + (i * PORTAL_ROW_WORDS)];

		dbgio_printf("\x1b[%lu;1H%-5s%c %7lu %5lu %5lu %6lu", (unsigned long)(6 + i + (i / PORTAL_WAYS)),
		    names[i % PORTAL_WAYS], (i < PORTAL_WAYS) ? '1' : '2', (unsigned long)row[PORTAL_ROW_MASTER],
		    (unsigned long)(row[PORTAL_ROW_VDP1] & ((1UL << PORTAL_MARK_SHIFT) - 1)),
		    (unsigned long)row[PORTAL_ROW_COMMANDS], (unsigned long)row[PORTAL_ROW_OUTSIDE]);
	}
	dbgio_printf("\x1b[27;1Hcomplete!");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}
