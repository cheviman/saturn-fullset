/**
 *    Name:         main.c
 *    Description:  The interval discs (#1060, #1063, #1066): sets the VDP1's interval over each mode and says whether the lists
 *                  after it end, and what the first one's frame buffer held, as vdp1_interval_test.h has them. Shown on
 *                  the screen for a console and left in VDP2 VRAM for sdk/tests/vdp1_interval.py.
 *    Version:      0.2.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026 (0.2.0: the fixed mode's first list, #1066)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "vdp1_interval_test.h"

#define VERSION "vdp1_interval 0.2.0 (#1060, #1063, #1066)"

// The preamble's commands: system clip, user clip, local coordinates (vdp1_env.c)
#define PREAMBLE_COUNT	3
#define POLYGONS_MAX	VI_BUSY_POLYGONS
#define LIST_COUNT	(PREAMBLE_COUNT + POLYGONS_MAX + 1)

#define IS_DOUBLE	(VI_DISC == VI_DISC_DOUBLE)
#define LIST_HEIGHT	(IS_DOUBLE ? (VI_SCREEN_HEIGHT * 2) : VI_SCREEN_HEIGHT)

// ST-013-R3 4.2, FBCR: DIE, with FCM and FCT at 0: the automatic mode's write in double-density interlace
#define FBCR_DIE	0x0008
// The frame buffer's row, in dots
#define FB_WIDTH	512

#define FILL_COLOR	RGB1555(1, 31, 0, 0)

#define STRINGIFY(x)	#x
#define AT(row, col)	"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR		"\x1b[2J"

static volatile uint32_t _fields;
static volatile uint32_t _callbacks;

static uint32_t _record[VI_RECORD_WORDS];
static vdp1_cmdt_list_t *_list;

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

static void
_render(void *work __unused)
{
	_callbacks++;
}

static uint32_t *
_step(uint32_t step)
{
	return &_record[VI_W_STEPS + (step * VI_STEP_WORDS)];
}

// The list: count polygons of the whole screen, or with 0 the covering polygon alone
static void
_list_set(uint32_t count)
{
	const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(VI_SCREEN_WIDTH - 1, LIST_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(VI_SCREEN_WIDTH - 1, LIST_HEIGHT - 1),
		.local        = INT16_VEC2_INITIALIZER(0, 0)
	};
	const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(0, 0),
		INT16_VEC2_INITIALIZER(VI_SCREEN_WIDTH - 1, 0),
		INT16_VEC2_INITIALIZER(VI_SCREEN_WIDTH - 1, LIST_HEIGHT - 1),
		INT16_VEC2_INITIALIZER(0, LIST_HEIGHT - 1)
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };
	const int16_vec2_t origin = INT16_VEC2_INITIALIZER(0, 0);

	vdp1_env_preamble_populate(_list->cmdts, &env_coords);

	uint32_t last;
	last = PREAMBLE_COUNT;

	if (count == 0) {
		(void)vdp1_sync_erase_cover_set(&_list->cmdts[last], origin);
		vdp1_cmdt_link_type_set(&_list->cmdts[last], VDP1_CMDT_LINK_TYPE_JUMP_NEXT);
		last++;
	}

	for (uint32_t i = 0; i < count; i++) {
		vdp1_cmdt_t * const cmdt = &_list->cmdts[last];

		vdp1_cmdt_polygon_set(cmdt);
		vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
		vdp1_cmdt_color_set(cmdt, FILL_COLOR);
		vdp1_cmdt_link_type_set(cmdt, VDP1_CMDT_LINK_TYPE_JUMP_NEXT);
		vdp1_cmdt_vtx_set(cmdt, points);
		last++;
	}

	vdp1_cmdt_end_set(&_list->cmdts[last]);
	_list->count = last + 1;
}

// Waits for the sync to end; false when it doesn't in VI_STUCK_FIELDS
static bool
_sync_end(void)
{
	const uint32_t start = _fields;

	while (vdp1_sync_busy()) {
		if ((_fields - start) >= VI_STUCK_FIELDS) {
			return false;
		}
	}

	return true;
}

#if VI_DISC != VI_DISC_DOUBLE
static bool
_list_sync(void)
{
	vdp1_sync_cmdt_list_put(_list, 0);
	vdp1_sync_render();
	vdp1_sync();

	return _sync_end();
}
#endif

#if VI_DISC == VI_DISC_DOUBLE
static void
_run(void)
{
	static const int8_t intervals[VI_DOUBLE_STEPS] = { -1, 1, 3, -1 };

	_list_set(VI_POLYGONS);

	for (uint32_t step = 0; step < VI_DOUBLE_STEPS; step++) {
		uint32_t * const result = _step(step);

		vdp1_sync_interval_set(0);
		vdp2_tvmd_vblank_in_next_wait(4);

		vdp1_sync_interval_set(intervals[step]);

		if (step == VI_DOUBLE_CONTROL) {
			volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

			vdp1_ioregs->fbcr = FBCR_DIE;
		}

		result[1] = UINT32_MAX;

		uint32_t last;
		last = _fields;

		for (uint32_t i = 0; i < VI_LISTS; i++) {
			vdp1_sync_cmdt_list_put(_list, 0);
			vdp2_tvmd_vcount_wait(VI_START_LINE);
			vdp1_sync_render();
			vdp1_sync();

			// A list that never ends leaves its sync for good: the next step's mode finds it
			if (!_sync_end()) {
				break;
			}

			const uint32_t now = _fields;
			const uint32_t took = now - last;

			last = now;
			result[0]++;

			if (i > 0) {
				result[1] = (took < result[1]) ? took : result[1];
				result[2] = (took > result[2]) ? took : result[2];
			}
		}
	}
}
#elif VI_DISC == VI_DISC_ERASE
static uint32_t
_fill_count(uint32_t first, uint32_t end)
{
	const uint16_t color = FILL_COLOR.raw;
	uint32_t dots;
	dots = 0;

	for (uint32_t y = first; y < end; y++) {
		const volatile uint16_t * const row = (volatile uint16_t *)VDP1_FB(y * FB_WIDTH * sizeof(uint16_t));

		for (uint32_t x = 0; x < VI_SCREEN_WIDTH; x++) {
			dots += (row[x] == color) ? 1 : 0;
		}
	}

	return dots;
}

static void
_run(void)
{
	const uint32_t rows = vdp1_sync_erase_rows_get();

	for (uint32_t step = 0; step < VI_ERASE_STEPS; step++) {
		uint32_t * const result = _step(step);

		vdp1_sync_interval_set(-1);

		// Both buffers filled, and nothing of the sync's erases them: another program's pictures
		vdp1_sync_mode_set(VDP1_SYNC_MODE_CHANGE_ONLY);
		_list_set(1);
		(void)_list_sync();
		(void)_list_sync();
		result[2] = _fill_count(0, VI_SCREEN_HEIGHT);

		if (step != VI_ERASE_CONTROL) {
			vdp1_sync_mode_set(VDP1_SYNC_MODE_ERASE_CHANGE);
		}

		if (step == VI_ERASE_FIXED_VBLANK) {
			vdp2_tvmd_vblank_in_next_wait(1);
		} else {
			vdp2_tvmd_vcount_wait(VI_ERASE_CALL_LINE);
		}

		const uint32_t before = _fields;

		vdp1_sync_interval_set((step < VI_ERASE_FIXED) ? -1 : 1);
		result[3] = _fields - before;

		_list_set(0);
		vdp1_sync_cmdt_list_put(_list, 0);
		vdp1_sync_render();
		// A list of one polygon ends well before this
		vdp2_tvmd_vblank_in_next_wait(2);

		result[0] = _fill_count(0, rows);
		result[1] = _fill_count(rows, VI_SCREEN_HEIGHT);

		vdp1_sync();
		(void)_sync_end();
	}
}
#else
static void
_run(void)
{
	static const int8_t pairs[VI_BUSY_STEPS][2] = { VI_BUSY_PAIRS };

	for (uint32_t step = 0; step < VI_BUSY_STEPS; step++) {
		uint32_t * const result = _step(step);

		vdp1_sync_interval_set(pairs[step][0]);
		vdp2_tvmd_vblank_in_next_wait(4);
		vdp2_tvmd_vblank_out_wait();

		_list_set(VI_BUSY_POLYGONS);
		_callbacks = 0;

		vdp1_sync_cmdt_list_put(_list, 0);
		vdp1_sync_render();
		vdp1_sync();

		vdp1_sync_interval_set(pairs[step][1]);

		if (!_sync_end()) {
			break;
		}

		result[0] = 1;
		result[1] = _callbacks;

		_list_set(1);

		while ((result[2] < VI_BUSY_LISTS) && _list_sync()) {
			result[2]++;
		}

		if (result[2] < VI_BUSY_LISTS) {
			break;
		}
	}
}
#endif

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf(CLEAR AT(5, 1) VERSION AT(6, 1) "measuring, about 15 seconds...");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	vdp_sync_vblank_in_set(_vblank_in, NULL);
	vdp1_sync_render_set(_render, NULL);

	_list = vdp1_cmdt_list_alloc(LIST_COUNT);

	_record[VI_W_MAGIC] = VI_MAGIC;
	_record[VI_W_DISC] = VI_DISC;
	_record[VI_W_ROWS] = vdp1_sync_erase_rows_get();

	_run();

	_record[VI_W_DONE] = VI_DONE;

	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, VI_RECORD_OFFSET);

	for (uint32_t w = 0; w < VI_RECORD_WORDS; w++) {
		record[w] = _record[w];
	}

	dbgio_printf(CLEAR AT(5, 1) VERSION AT(6, 1) "disc %u, rows %lu", VI_DISC, (unsigned long)_record[VI_W_ROWS]);

	for (uint32_t step = 0; step < VI_STEPS_MAX; step++) {
		const uint32_t * const result = _step(step);

		dbgio_printf("\nstep %lu: %ld %ld %ld %ld", (unsigned long)step, (long)result[0], (long)result[1],
		    (long)result[2], (long)result[3]);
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
	vdp2_tvmd_display_res_set(IS_DOUBLE ? VDP2_TVMD_INTERLACE_DOUBLE : VDP2_TVMD_INTERLACE_NONE,
	    VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 12));
	vdp2_sprite_priority_set(0, 1);
	vdp1_env_default_set();
	vdp2_tvmd_display_set();
}
