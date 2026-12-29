/**
 *    Name:         main.c
 *    Description:  The frames' region test's program (#1183): a list of strips and a run of squares in two parts, 200
 *                  and 1,300 tables by turns, then 1,300 each. With REGION_HAND the program writes its list itself and
 *                  sends it to table 0, waiting for the VDP1. With REGION_PLACES the list is in a frames' region of its
 *                  own and the run in two fixed places of the largest frame. With REGION_SHARED list and run share a
 *                  region of 1,600 tables. Each list has its own colours.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include <janus.h>
#include <draw_list.h>

#include "scene.h"

#define SPRITE_PRIORITY		6

#define RESULT_MAGIC		0
#define RESULT_LISTS		1
#define RESULT_FIELDS		2
// The longest FRT ticks of a submit of a big list, without the wait: before SCENE_BIG_FROM.
#define RESULT_SUBMIT		3
// Whether the run that doesn't fit the region was refused, and how many refusals the list counted.
#define RESULT_REFUSED		4

// The list's own tables: the preamble, the strips, the run's two calls and the end.
#define LIST_TABLES		(DRAW_LIST_PREAMBLE_COUNT + SCENE_STRIPS + 2 + DRAW_LIST_END_COUNT)
#define RUN_PARTS		2
// The squares of a frame of tables tables: what the list and the run's own tables leave.
#define SQUARES(tables)		((tables) - LIST_TABLES - (3 * RUN_PARTS))
#define SQUARES_MAX		SQUARES(SCENE_BIG)

#define TABLE_VRAM(index)	VDP1_VRAM((index) * sizeof(vdp1_cmdt_t))

static volatile uint16_t _fields;

static const uint16_t _colors[SCENE_COLORS] = { 0x801F, 0x83E0, 0xFC00, 0x83FF, 0xFC1F, 0xFFE0 };

static vdp1_cmdt_t _squares[SQUARES_MAX] __aligned(32);

static void
_vblank_out(void *work __unused)
{
	_fields++;
}

static uint32_t
_number(uint32_t list)
{
	return (list < SCENE_LAST) ? list : SCENE_LAST;
}

static uint16_t
_color(uint32_t list)
{
	return _colors[_number(list) % SCENE_COLORS];
}

// Half of each component (RGB 555).
static uint16_t
_dark(uint16_t color)
{
	return (uint16_t)(0x8000 | ((color >> 1) & 0x3DEF));
}

static uint32_t
_squares_count(uint32_t list)
{
	return ((list >= SCENE_BIG_FROM) || ((list & 1) != 0)) ? SQUARES(SCENE_BIG) : SQUARES(SCENE_SMALL);
}

static void
_points(int16_vec2_t *points, int16_t left, int16_t top, int16_t right, int16_t bottom)
{
	points[0] = (int16_vec2_t){ .x = left, .y = top };
	points[1] = (int16_vec2_t){ .x = right, .y = top };
	points[2] = (int16_vec2_t){ .x = right, .y = bottom };
	points[3] = (int16_vec2_t){ .x = left, .y = bottom };
}

static void
_polygon(vdp1_cmdt_t *table, uint16_t color, int16_t left, int16_t top, int16_t right, int16_t bottom)
{
	*table = (vdp1_cmdt_t){ .cmd_ctrl = VDP1_CMDT_POLYGON, .cmd_pmod = 0x00C0, .cmd_colr = color };
	_points(table->cmd_vertices, left, top, right, bottom);
}

static void
_squares_make(uint32_t list, uint32_t count)
{
	const uint16_t color = _dark(_color(list));

	for (uint32_t i = 0; i < count; i++) {
		const int16_t x = (int16_t)((i % SCENE_SQUARE_COLUMNS) * SCENE_SQUARE_STEP_X);
		const int16_t y = (int16_t)((i / SCENE_SQUARE_COLUMNS) * SCENE_SQUARE_STEP_Y);

		_polygon(&_squares[i], color, x, y, (int16_t)(x + SCENE_SQUARE - 1), (int16_t)(y + SCENE_SQUARE - 1));
	}
}

static void
_count(uint32_t list)
{
	static uint16_t from;
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);

	if (list == SCENE_COUNT_FROM) {
		from = _fields;
	} else if (list == SCENE_COUNT_TO) {
		results[RESULT_FIELDS] = (uint16_t)(_fields - from);
		results[RESULT_LISTS] = SCENE_COUNT_TO - SCENE_COUNT_FROM;
		results[RESULT_MAGIC] = SCENE_RESULT_MAGIC;
	}
}

#if defined(REGION_HAND)
static vdp1_cmdt_t _tables[SCENE_BIG] __aligned(32);

static void
_init(void)
{
}

static void
_frame(uint32_t list)
{
	const vdp1_env_coords_t coords = {
		.system_clip = { .x = SCENE_WIDTH - 1, .y = SCENE_HEIGHT - 1 },
		.user_clip_ul = { .x = 0, .y = 0 },
		.user_clip_lr = { .x = SCENE_WIDTH - 1, .y = SCENE_HEIGHT - 1 },
		.local = { .x = 0, .y = 0 }
	};
	const uint32_t squares = _squares_count(list);
	uint32_t n = DRAW_LIST_PREAMBLE_COUNT;

	_squares_make(list, squares);
	vdp1_sync_put_wait();
	vdp1_env_preamble_populate(_tables, &coords);

	for (uint32_t strip = 0; strip < SCENE_STRIPS; strip++) {
		_polygon(&_tables[n++], _color(list), 0, (int16_t)(strip * SCENE_STRIP_HEIGHT), SCENE_WIDTH - 1,
		    (int16_t)(((strip + 1) * SCENE_STRIP_HEIGHT) - 1));
	}

	for (uint32_t i = 0; i < squares; i++) {
		_tables[n++] = _squares[i];
	}

	_tables[n] = (vdp1_cmdt_t){ 0 };
	vdp1_cmdt_end_set(&_tables[n]);
	n++;

	vdp1_sync_cmdt_put(_tables, (uint16_t)n, 0);
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();
}
#else
static draw_list_run_t _run;
static draw_list_run_t _too_big;

static void
_init(void)
{
	draw_list_init();
	draw_list_mode_set(DRAW_LIST_MODE_REFUSE);
#if defined(REGION_PLACES)
	// The run's two places of the largest frame after a region that holds two of the list.
	draw_list_frames_set(TABLE_VRAM(1), 2 * LIST_TABLES);
	draw_list_run_parts_init(&_run, TABLE_VRAM(1 + (2 * LIST_TABLES)), SQUARES_MAX, 2, RUN_PARTS);
#else
	draw_list_frames_set(TABLE_VRAM(1), SCENE_REGION);
	draw_list_run_region_init(&_run, RUN_PARTS);
	draw_list_run_region_init(&_too_big, 1);
#endif
}

static void
_frame(uint32_t list)
{
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);
	static uint16_t longest;
	const uint32_t squares = _squares_count(list);

	_squares_make(list, squares);

	draw_list_begin(NULL);

	for (uint32_t strip = 0; strip < SCENE_STRIPS; strip++) {
		draw_list_shape_t shape = { .kind = DRAW_LIST_SHAPE_POLYGON, .color = _color(list) };

		_points(shape.points, 0, (int16_t)(strip * SCENE_STRIP_HEIGHT), SCENE_WIDTH - 1,
		    (int16_t)(((strip + 1) * SCENE_STRIP_HEIGHT) - 1));
		(void)draw_list_shape_add(&shape, 10);
	}

#if !defined(REGION_PLACES)
	// The room is taken before the adds in some lists and after them in others.
	if ((list & 2) != 0) {
		(void)draw_list_run_room_take(&_run, (uint16_t)squares);
	}
#endif

	(void)draw_list_run_part_add(&_run, 0, 2);
	(void)draw_list_run_part_add(&_run, 1, 1);

#if !defined(REGION_PLACES)
	if ((list & 2) == 0) {
		(void)draw_list_run_room_take(&_run, (uint16_t)squares);
	}

	// A run longer than the whole region: refused, and its call draws nothing.
	if (list == SCENE_COUNT_FROM) {
		(void)draw_list_run_add(&_too_big, 0);

		const bool took = draw_list_run_room_take(&_too_big, SCENE_REGION);
		const bool put = draw_list_run_put(&_too_big, _squares, 16);

		results[RESULT_REFUSED] = (uint16_t)((!took && !put) ? draw_list_refused_get() : 0);
		// The list has one call more: not one of a frame that is counted against the region's size.
	}
#endif

	(void)draw_list_run_cut_put(&_run, _squares, (uint16_t)squares, (uint16_t)(squares / 2));

	const uint16_t from = cpu_frt_count_get();

	draw_list_submit();

	const uint16_t ticks = (uint16_t)(cpu_frt_count_get() - from);

	if (list < SCENE_BIG_FROM) {
		longest = (ticks > longest) ? ticks : longest;
		results[RESULT_SUBMIT] = longest;
	}

	draw_list_show();
}
#endif /* REGION_HAND */

void
main(void)
{
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	vdp_sync_vblank_out_set(_vblank_out, NULL);
	vdp1_sync_interval_set(-1);

	_init();

	for (uint32_t list = 0; ; list++) {
		_frame(list);
		_count(list);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), (rgb1555_t){ .raw = SCENE_BACK_COLOR });
	vdp2_tvmd_display_set();
}
