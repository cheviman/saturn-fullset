/**
 *    Name:         main.c
 *    Description:  The window put disc (#1131): a list put between the V-blank-in that ends the synced list and the
 *                  VBLANK-OUT that ends its sync, and rendered. In the automatic, fixed and variable intervals, it
 *                  counts the render callbacks and reads each list back from its frame buffer, as
 *                  vdp1_window_put_test.h has them. Shown on the screen for a console and left in VDP2 VRAM for
 *                  sdk/tests/vdp1_window_put.py.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "vdp1_window_put_test.h"

#define VERSION "vdp1_window_put 0.1.0 (#1131)"

// The frame buffer's row, in dots
#define FB_WIDTH	512
// The polygon's table, after the preamble's three
#define POLYGON_INDEX	3

#define STRINGIFY(x)	#x
#define AT(row, col)	"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR		"\x1b[2J"

static volatile uint32_t _fields;
static volatile uint32_t _renders;

static uint32_t _record[WP_RECORD_WORDS];
// Two lists, so that the next one is written while the last one's transfer may be going
static vdp1_cmdt_t _lists[2][WP_LONG_COUNT];
static uint32_t _next;
static uint32_t _picture;

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

static void
_render(void *work __unused)
{
	_renders++;
}

static rgb1555_t
_color(uint32_t picture)
{
	return (rgb1555_t)RGB1555(1, (picture + 1) & 31, (picture * 7) & 31, 31 - (picture & 31));
}

// The next picture's list, in the list whose transfer is over. Returns its picture
static vdp1_cmdt_t *
_list_next(uint32_t *picture)
{
	vdp1_sync_put_wait();

	vdp1_cmdt_t * const list = _lists[_next];

	_next ^= 1;
	*picture = _picture++;
	vdp1_cmdt_color_set(&list[POLYGON_INDEX], _color(*picture));

	return list;
}

// Put, rendered and synced, with no wait for the sync before. Counts in inside a put made while it ran, when inside
// isn't NULL. Returns its picture
static uint32_t
_list_show(uint32_t *inside)
{
	uint32_t picture;
	const vdp1_cmdt_t * const list = _list_next(&picture);

	vdp1_sync_cmdt_put(list, WP_LIST_COUNT, 0);

	if (inside != NULL) {
		*inside += vdp1_sync_busy() ? 1 : 0;
	}

	vdp1_sync_render();
	vdp1_sync();

	return picture;
}

// Whether the buffer now drawn on, the one two changes ago, holds the picture
static bool
_picture_shown(uint32_t picture)
{
	static const uint16_t columns[] = { 4, 100, 200, WP_SCREEN_WIDTH - 5 };
	static const uint16_t rows[] = { 4, 80, 150, WP_SCREEN_HEIGHT - 5 };

	const uint16_t expected = _color(picture).raw;

	for (uint32_t r = 0; r < 4; r++) {
		for (uint32_t c = 0; c < 4; c++) {
			const uint32_t at = (rows[r] * FB_WIDTH) + columns[c];

			if (*(volatile uint16_t *)VDP1_FB(at * sizeof(uint16_t)) != expected) {
				return false;
			}
		}
	}

	return true;
}

// A trial: A put, rendered and synced; B where the case has it; and C after, so that B's buffer is the one drawn on
static void
_trial(uint32_t mode, uint32_t scase, uint32_t trial, uint32_t *result)
{
	const uint32_t renders = _renders;

	(void)_list_show(NULL);

	uint32_t picture;
	const vdp1_cmdt_t * const list = _list_next(&picture);
	const uint16_t count = (scase == WP_CASE_ACROSS) ? WP_LONG_COUNT : WP_LIST_COUNT;

	if (scase == WP_CASE_NORMAL) {
		vdp1_sync_wait();
	} else {
		// The V-blank-in: A has ended, and its sync goes on until the VBLANK-OUT
		while (_renders == renders) {
		}

		if (scase == WP_CASE_ACROSS) {
			const uint16_t start = cpu_frt_count_get();

			while ((uint16_t)(cpu_frt_count_get() - start) < (trial * WP_ACROSS_TICKS)) {
			}
		}
	}

	vdp1_sync_cmdt_put(list, count, 0);

	result[WP_S_PUT]++;
	result[WP_S_INSIDE] += vdp1_sync_busy() ? 1 : 0;

	if (scase == WP_CASE_LATE) {
		vdp1_sync_wait();
	}

	vdp1_sync_render();
	vdp1_sync();

	vdp1_sync_put_wait();
	result[WP_S_EARLY] += scu_dma_level_busy(0) ? 1 : 0;

	vdp1_sync_wait();

	(void)_list_show(NULL);
	vdp1_sync_wait();

	result[WP_S_ASKED] += 3;

	if (mode != WP_MODE_AUTO) {
		result[WP_S_CHECKED]++;
		result[WP_S_LOST] += _picture_shown(picture) ? 0 : 1;
	}
}

static void
_case_run(uint32_t mode, uint32_t scase)
{
	static const int8_t intervals[WP_MODES] = { 0, 2, -1 };

	uint32_t * const result = &_record[WP_W_CASES + (((mode * WP_CASES) + scase) * WP_CASE_WORDS)];

	vdp1_sync_interval_set(intervals[mode]);
	vdp2_tvmd_vblank_in_next_wait(2);
	vdp2_tvmd_vblank_out_wait();

	_renders = 0;

	const uint32_t fields = _fields;

	if (scase == WP_CASE_STREAM) {
		for (uint32_t i = 0; i < WP_STREAM_PICTURES; i++) {
			(void)_list_show(&result[WP_S_INSIDE]);

			result[WP_S_PUT]++;
			result[WP_S_ASKED]++;
		}

		vdp1_sync_wait();
	} else {
		const uint32_t trials = (scase == WP_CASE_ACROSS) ? WP_ACROSS_TRIALS : WP_TRIALS;

		for (uint32_t trial = 0; trial < trials; trial++) {
			_trial(mode, scase, trial, result);
		}
	}

	result[WP_S_RENDERS] = _renders;
	result[WP_S_FIELDS] = _fields - fields;
}

int
main(void)
{
	static const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(WP_SCREEN_WIDTH - 1, WP_SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(WP_SCREEN_WIDTH - 1, WP_SCREEN_HEIGHT - 1),
		.local        = INT16_VEC2_INITIALIZER(0, 0)
	};
	static const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(0, 0),
		INT16_VEC2_INITIALIZER(WP_SCREEN_WIDTH - 1, 0),
		INT16_VEC2_INITIALIZER(WP_SCREEN_WIDTH - 1, WP_SCREEN_HEIGHT - 1),
		INT16_VEC2_INITIALIZER(0, WP_SCREEN_HEIGHT - 1)
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf(CLEAR AT(5, 1) VERSION AT(6, 1) "measuring...");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	vdp_sync_vblank_in_set(_vblank_in, NULL);
	vdp1_sync_render_set(_render, NULL);

	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);

	for (uint32_t i = 0; i < 2; i++) {
		vdp1_env_preamble_populate(_lists[i], &env_coords);
		vdp1_cmdt_polygon_set(&_lists[i][POLYGON_INDEX]);
		vdp1_cmdt_draw_mode_set(&_lists[i][POLYGON_INDEX], draw_mode);
		vdp1_cmdt_vtx_set(&_lists[i][POLYGON_INDEX], points);
		vdp1_cmdt_end_set(&_lists[i][POLYGON_INDEX + 1]);
	}

	/* Nothing is erased: a frame buffer keeps its picture until a list is drawn on it */
	vdp1_sync_mode_set(VDP1_SYNC_MODE_CHANGE_ONLY);

	_record[WP_W_MAGIC] = WP_MAGIC;

	for (uint32_t mode = 0; mode < WP_MODES; mode++) {
		for (uint32_t scase = 0; scase < WP_CASES; scase++) {
			_case_run(mode, scase);
		}
	}

	vdp1_sync_interval_set(0);
	vdp1_sync_mode_set(VDP1_SYNC_MODE_ERASE_CHANGE);
	_record[WP_W_DONE] = WP_DONE;

	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, WP_RECORD_OFFSET);

	for (uint32_t w = 0; w < WP_RECORD_WORDS; w++) {
		record[w] = _record[w];
	}

	dbgio_printf(CLEAR AT(5, 1) VERSION AT(6, 1) "renders/asked lost/checked");

	for (uint32_t k = 0; k < (WP_MODES * WP_CASES); k++) {
		const uint32_t * const result = &_record[WP_W_CASES + (k * WP_CASE_WORDS)];

		dbgio_printf("\nmode %lu case %lu: %lu/%lu %lu/%lu", (unsigned long)(k / WP_CASES),
		    (unsigned long)(k % WP_CASES), (unsigned long)result[WP_S_RENDERS],
		    (unsigned long)result[WP_S_ASKED], (unsigned long)result[WP_S_LOST],
		    (unsigned long)result[WP_S_CHECKED]);
	}

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 12));
	vdp2_sprite_priority_set(0, 1);
	vdp1_env_default_set();
	vdp2_tvmd_display_set();
}
