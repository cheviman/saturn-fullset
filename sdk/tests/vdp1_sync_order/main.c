/**
 *    Name:         main.c
 *    Description:  The sync order disc (#1137): the VDP1 sync's calls out of put, render, sync. In the automatic,
 *                  fixed and variable intervals: a list synced with no vdp1_sync_render(), rendered after its sync,
 *                  and two puts in the V blank where the synced list ended or around its end. Every sync is given a
 *                  number of fields to end, and each list is read back from its frame buffer, as
 *                  vdp1_sync_order_test.h has them. Shown on the screen for a console and left in VDP2 VRAM for
 *                  sdk/tests/vdp1_sync_order.py.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "vdp1_sync_order_test.h"

#define VERSION "vdp1_sync_order 0.1.0 (#1137)"

// The frame buffer's row, in dots
#define FB_WIDTH	512
// The polygon's table, after the preamble's three
#define POLYGON_INDEX	3

#define STRINGIFY(x)	#x
#define AT(row, col)	"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR		"\x1b[2J"

static volatile uint32_t _fields;
static volatile uint32_t _renders;
static volatile uint32_t _sent;

static uint32_t _record[SO_RECORD_WORDS];
// Two lists, each long: the next one is written while the last one's transfer may be going
static vdp1_cmdt_t _lists[2][SO_LONG_COUNT];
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

static void
_put(void *work __unused)
{
	_sent++;
}

static rgb1555_t
_color(uint32_t picture)
{
	return (rgb1555_t)RGB1555(1, (picture + 1) & 31, (picture * 7) & 31, 31 - (picture & 31));
}

// The next picture's list, in the list whose transfer is over. Returns its picture
static const vdp1_cmdt_t *
_list_next(uint32_t *picture)
{
	vdp1_sync_put_wait();

	vdp1_cmdt_t * const list = _lists[_next];

	_next ^= 1;
	*picture = _picture++;
	vdp1_cmdt_color_set(&list[POLYGON_INDEX], _color(*picture));

	return list;
}

// Whether the sync ends in the fields given it
static bool
_sync_ends(void)
{
	const uint32_t start = _fields;

	while (vdp1_sync_busy()) {
		if ((_fields - start) >= SO_LIMIT_FIELDS) {
			return false;
		}
	}

	return true;
}

// Waits for the sync, and counts a hang. A hung one is rescued with the render it lacks, so the cases go on
static void
_sync_end(uint32_t *result)
{
	if (_sync_ends()) {
		return;
	}

	result[SO_S_HUNG]++;

	vdp1_sync_render();
	(void)_sync_ends();
}

// Put, rendered and synced, the calls in order, and waited for. Returns its picture
static uint32_t
_list_show(uint32_t *result)
{
	uint32_t picture;
	const vdp1_cmdt_t * const list = _list_next(&picture);

	vdp1_sync_cmdt_put(list, SO_LIST_COUNT, 0);
	result[SO_S_PUTS]++;
	vdp1_sync_render();
	result[SO_S_ASKED]++;
	vdp1_sync();
	_sync_end(result);

	return picture;
}

// Whether the buffer now drawn on, the one two changes ago, holds the picture
static bool
_picture_shown(uint32_t picture)
{
	static const uint16_t columns[] = { 4, 100, 200, SO_SCREEN_WIDTH - 5 };
	static const uint16_t rows[] = { 4, 80, 150, SO_SCREEN_HEIGHT - 5 };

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

// Waits for the V-blank-in that ends the list just synced: its sync goes on until the VBLANK-OUT
static void
_list_end_wait(uint32_t renders)
{
	const uint32_t start = _fields;

	while ((_renders == renders) && ((_fields - start) < SO_LIMIT_FIELDS)) {
	}
}

// The case under test. Returns the picture that has to be in its buffer
static uint32_t
_case_body(uint32_t mode, uint32_t scase, uint32_t *result)
{
	uint32_t picture;
	const vdp1_cmdt_t *list;

	switch (scase) {
	case SO_CASE_NORMAL:
		return _list_show(result);
	case SO_CASE_NO_RENDER:
	case SO_CASE_RENDER_AFTER:
		list = _list_next(&picture);
		vdp1_sync_cmdt_put(list, SO_LIST_COUNT, 0);
		result[SO_S_PUTS]++;
		vdp1_sync();

		if (scase == SO_CASE_RENDER_AFTER) {
			vdp1_sync_render();
		}

		// The automatic interval's sync ends with no render, and then there is no render callback
		if ((mode != SO_MODE_AUTO) || (scase == SO_CASE_RENDER_AFTER)) {
			result[SO_S_ASKED]++;
		}

		_sync_end(result);

		return picture;
	case SO_CASE_STREAM:
		for (uint32_t i = 0; i < SO_STREAM_PICTURES; i++) {
			list = _list_next(&picture);
			vdp1_sync_cmdt_put(list, SO_LIST_COUNT, 0);
			result[SO_S_PUTS]++;
			vdp1_sync();

			if (mode != SO_MODE_AUTO) {
				result[SO_S_ASKED]++;
			}
		}

		_sync_end(result);

		return picture;
	default:
		break;
	}

	// The window cases: A first, put, rendered and synced
	const uint32_t renders = _renders;

	list = _list_next(&picture);
	vdp1_sync_cmdt_put(list, SO_LIST_COUNT, 0);
	result[SO_S_PUTS]++;
	vdp1_sync_render();
	result[SO_S_ASKED]++;
	vdp1_sync();

	// B, or B's first list, written before the window
	list = _list_next(&picture);

	_list_end_wait(renders);

	// The fixed interval's change comes fields after the list's end: the long put goes in the change's own V blank, so
	// that its VBLANK-OUT comes while it is sent
	if ((scase == SO_CASE_ACROSS) && (mode == SO_MODE_FIXED)) {
		const uint32_t ended = _fields;

		while ((_fields - ended) < SO_FIXED_CHANGE_FIELDS) {
		}
	}

	if (scase == SO_CASE_WINDOW) {
		vdp1_sync_cmdt_put(list, SO_LIST_COUNT, 0);
		result[SO_S_PUTS]++;
		result[SO_S_INSIDE] += vdp1_sync_busy() ? 1 : 0;
		vdp1_sync();

		if (mode != SO_MODE_AUTO) {
			result[SO_S_ASKED]++;
		}

		_sync_end(result);

		return picture;
	}

	const bool across = (scase == SO_CASE_ACROSS);
	const uint16_t count = across ? SO_LONG_COUNT : SO_LIST_COUNT;

	vdp1_sync_cmdt_put(list, count, 0);
	result[SO_S_PUTS]++;

	// The second list, in the other buffer: the first one's may still be read
	vdp1_cmdt_t * const second = _lists[_next];

	_next ^= 1;
	picture = _picture++;
	vdp1_cmdt_color_set(&second[POLYGON_INDEX], _color(picture));

	if (across) {
		// VBLANK-OUT ends A's sync, and clears the first put's request with it
		(void)_sync_ends();
		result[SO_S_INSIDE] += scu_dma_level_busy(0) ? 1 : 0;
	} else {
		result[SO_S_INSIDE] += vdp1_sync_busy() ? 1 : 0;
	}

	vdp1_sync_cmdt_put(second, count, 0);
	result[SO_S_PUTS]++;
	vdp1_sync_render();
	result[SO_S_PARTIAL] += scu_dma_level_busy(0) ? 1 : 0;
	result[SO_S_ASKED]++;
	vdp1_sync();
	_sync_end(result);

	return picture;
}

static void
_case_run(uint32_t mode, uint32_t scase)
{
	static const int8_t intervals[SO_MODES] = { 0, 2, -1 };

	uint32_t * const result = &_record[SO_W_CASES + (((mode * SO_CASES) + scase) * SO_CASE_WORDS)];

	vdp1_sync_interval_set(intervals[mode]);
	vdp2_tvmd_vblank_in_next_wait(2);
	vdp2_tvmd_vblank_out_wait();

	_renders = 0;
	_sent = 0;

	const uint32_t fields = _fields;

	for (uint32_t trial = 0; trial < SO_TRIALS; trial++) {
		const uint32_t picture = _case_body(mode, scase, result);

		// C, so that the case's buffer is the one drawn on
		(void)_list_show(result);

		if (mode != SO_MODE_AUTO) {
			result[SO_S_CHECKED]++;
			result[SO_S_LOST] += _picture_shown(picture) ? 0 : 1;
		}
	}

	vdp1_sync_put_wait();

	result[SO_S_RENDERS] = _renders;
	result[SO_S_SENT] = _sent;
	result[SO_S_FIELDS] = _fields - fields;
}

// A list the automatic interval synced with no render, then the variable one and a vdp1_sync() with no put
static void
_leftover_run(void)
{
	uint32_t result[SO_CASE_WORDS] = { 0 };
	uint32_t picture;

	vdp1_sync_interval_set(0);

	vdp1_sync_cmdt_put(_list_next(&picture), SO_LIST_COUNT, 0);
	vdp1_sync();
	_sync_end(result);

	vdp1_sync_interval_set(-1);

	_renders = 0;
	vdp1_sync();
	_sync_end(result);

	_record[SO_W_LEFTOVER] = _renders;
}

int
main(void)
{
	static const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(SO_SCREEN_WIDTH - 1, SO_SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SO_SCREEN_WIDTH - 1, SO_SCREEN_HEIGHT - 1),
		.local        = INT16_VEC2_INITIALIZER(0, 0)
	};
	static const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(0, 0),
		INT16_VEC2_INITIALIZER(SO_SCREEN_WIDTH - 1, 0),
		INT16_VEC2_INITIALIZER(SO_SCREEN_WIDTH - 1, SO_SCREEN_HEIGHT - 1),
		INT16_VEC2_INITIALIZER(0, SO_SCREEN_HEIGHT - 1)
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
	vdp1_sync_put_set(_put, NULL);

	for (uint32_t i = 0; i < 2; i++) {
		vdp1_env_preamble_populate(_lists[i], &env_coords);
		vdp1_cmdt_polygon_set(&_lists[i][POLYGON_INDEX]);
		vdp1_cmdt_draw_mode_set(&_lists[i][POLYGON_INDEX], draw_mode);
		vdp1_cmdt_vtx_set(&_lists[i][POLYGON_INDEX], points);
		vdp1_cmdt_end_set(&_lists[i][POLYGON_INDEX + 1]);
	}

	/* Nothing is erased: a frame buffer keeps its picture until a list is drawn on it */
	vdp1_sync_mode_set(VDP1_SYNC_MODE_CHANGE_ONLY);

	_record[SO_W_MAGIC] = SO_MAGIC;

	for (uint32_t mode = 0; mode < SO_MODES; mode++) {
		for (uint32_t scase = 0; scase < SO_CASES; scase++) {
			_case_run(mode, scase);
		}
	}

	_leftover_run();

	vdp1_sync_interval_set(0);
	vdp1_sync_mode_set(VDP1_SYNC_MODE_ERASE_CHANGE);
	_record[SO_RECORD_WORDS - 1] = SO_DONE;

	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, SO_RECORD_OFFSET);

	for (uint32_t w = 0; w < SO_RECORD_WORDS; w++) {
		record[w] = _record[w];
	}

	dbgio_printf(CLEAR AT(5, 1) VERSION AT(6, 1) "mode case: rend/ask hung lost part");

	for (uint32_t k = 0; k < (SO_MODES * SO_CASES); k++) {
		const uint32_t * const result = &_record[SO_W_CASES + (k * SO_CASE_WORDS)];

		dbgio_printf("\n%lu %lu: %lu/%lu %lu %lu %lu", (unsigned long)(k / SO_CASES), (unsigned long)(k % SO_CASES),
		    (unsigned long)result[SO_S_RENDERS], (unsigned long)result[SO_S_ASKED],
		    (unsigned long)result[SO_S_HUNG], (unsigned long)result[SO_S_LOST],
		    (unsigned long)result[SO_S_PARTIAL]);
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
