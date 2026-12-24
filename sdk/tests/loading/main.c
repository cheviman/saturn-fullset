/**
 *    Name:         main.c
 *    Description:  The loading screen's test (#914): a picture on the screen, and for each pass of loading_test.h
 *                  loading_start, a blocking fs_load() of LT_FILE_BYTES and loading_stop. It prints where each part
 *                  begins, which loading.py matches with the frames' pictures, and at the end the passes' counts on
 *                  the screen, for the console: the V-blank-ins of the load (counted here) and the ones it moved in.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    LOADING_STILL: the control, the same disc without loading_start.
 *    LOADING_CONSOLE: the rates a person can judge, and the passes again and again.
 */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <fs_load.h>

#include <draw_list.h>
#include <loading.h>
#include <scroll_plane.h>
#include <sprite_vram.h>

#include "loading_test.h"

#ifndef LOADING_STILL
#define LOADING_STILL		0
#endif
#ifndef LOADING_CONSOLE
#define LOADING_CONSOLE		0
#endif

// Fields a step: every field moves the picture for loading.py, and a blink a person can see for the console.
#define STEP_FIELDS		1
#define STEP_FIELDS_SLOW	(LOADING_CONSOLE ? 20 : 1)

#define PASS_ENUM(name, text)	name,
#define PASS_TEXT(name, text)	text,
enum { LOADING_PASSES(PASS_ENUM) LT_PASSES };
static const char * const _pass_text[] = { LOADING_PASSES(PASS_TEXT) };

// NBG0's one tile: a colour of 1 to 15 a dot, no two alike beside or under each other, so a dot of scroll, a turn of
// the colours and a flip all change the picture. NBG2's: one dot of a cell.
#define TILE_ROWS		8
static const uint32_t _tile_back[TILE_ROWS] = {
	0x12345678, 0x456789AB, 0x789ABCDE, 0xABCDEF12, 0xDEF12345, 0x12345678, 0x456789AB, 0x789ABCDE
};
static const uint32_t _tile_front[TILE_ROWS] = { 0, 0, 0x00110000, 0x00110000, 0, 0, 0, 0 };
static const plane_cell_t _map[1] = { PLANE_CELL(0, 0, 0) };

#define COLOURS			16
// The console's text goes over the picture, so its colours are darker there.
#define DIM			(LOADING_CONSOLE ? 4 : 1)
static uint16_t _colours_back[COLOURS];
static uint16_t _colours_front[COLOURS];

// The sprite: a polygon in the middle, over both planes.
#define SPRITE_LEFT		120
#define SPRITE_TOP		80
#define SPRITE_RIGHT		200
#define SPRITE_BOTTOM		140
#define SPRITE_PRIORITY		7

static plane_t _planes[2];
static plane_layer_t _layer;

// A row of NBG0's names on the screen, flipped or not: 64 cells of two words, or two rows of one-word names.
#define NAMES			LOADING_WORDS_MAX
#define NAMES_ROW		64
#define NAMES_SCREEN_ROW	6
#define PAGE_ROWS		64
#define CELL_DOTS		8
static uint16_t _names[2 * NAMES];
static uint16_t _names_saved[NAMES];

static volatile uint32_t _vblanks;
static volatile bool _commits;

static struct {
	uint32_t load;
	uint32_t moved;
	bool back;
	fs_load_status_t status;
} _result[LT_PASSES];

static void
_vblank_in(void *work)
{
	(void)work;

	_vblanks++;
	// The program's own commit in every field of LT_COMMITS: the shadow's registers go in, and the piece's over them.
	if (_commits) {
		vdp2_sync();
	}
}

static void
_fields_wait(uint32_t count)
{
	const uint32_t first = _vblanks;

	while ((_vblanks - first) < count) {
	}
}

static void
_picture_set(void)
{
	plane_layer_config_t config = PLANE_LAYER_CONFIG_DEFAULT;
	vdp1_env_t env;

	for (uint32_t k = 0; k < COLOURS; k++) {
		_colours_back[k] = RGB1555(1, ((k * 2) & 31) / DIM, (31 - (k * 2)) / DIM, ((k * 5) & 31) / DIM).raw;
		_colours_front[k] = RGB1555(1, 31, 31, 31).raw;
	}
	_planes[0] = (plane_t){
		.screen = VDP2_SCRN_NBG0, .colours = PLANE_BANKS_COLOURS_16, .tiles = _tile_back, .tile_count = 1,
		.map = _map, .map_width = 1, .map_height = 1, .palettes = _colours_back, .palette_count = 1,
		.priority = 1, .pn_bank = PLANE_BANKS_ANY, .cg_bank = PLANE_BANKS_ANY
	};
	_planes[1] = _planes[0];
	_planes[1].screen = VDP2_SCRN_NBG2;
	_planes[1].tiles = _tile_front;
	_planes[1].palettes = _colours_front;
	_planes[1].priority = 2;

	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	plane_layer_set(&_layer, _planes, 2, &config);
	// A start that isn't (0, 0): the screen goes back to it, not to 0.
	plane_scroll_set(&_layer, VDP2_SCRN_NBG0, FIX16(3.0f), FIX16(5.0f));
	plane_scroll_set(&_layer, VDP2_SCRN_NBG2, FIX16(2.0f), FIX16(1.0f));

	vdp1_env_default_init(&env);
	vdp1_env_set(&env);
	for (uint32_t k = 0; k < 8; k++) {
		vdp2_sprite_priority_set(k, SPRITE_PRIORITY);
	}
	sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);
	draw_list_init();

	const draw_list_shape_t shape = {
		.kind = DRAW_LIST_SHAPE_POLYGON,
		.color = RGB1555(1, 31, 0, 8).raw,
		.points = {
			{ .x = SPRITE_LEFT, .y = SPRITE_TOP }, { .x = SPRITE_RIGHT, .y = SPRITE_TOP },
			{ .x = SPRITE_RIGHT, .y = SPRITE_BOTTOM }, { .x = SPRITE_LEFT, .y = SPRITE_BOTTOM }
		}
	};

	draw_list_begin(NULL);
	draw_list_shape_add(&shape, 1);
	draw_list_submit();
	vdp1_sync();
	vdp1_sync_wait();

	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();
	_fields_wait(LT_STILL_FIELDS);
}

// The row's address in the plane's page: the screen's top is at the scroll's row, which the layer chose.
static volatile uint16_t *
_names_address(void)
{
	const uint32_t top = (uint32_t)vdp2_regs_shadow.sc0.y >> 16;
	const uint32_t row = ((top / CELL_DOTS) + NAMES_SCREEN_ROW) % PAGE_ROWS;

	return (volatile uint16_t *)VDP2_VRAM_ADDR(0, _layer.nbg[0].pn_vram) +
	    (row * NAMES_ROW * (_layer.nbg[0].two_words ? 2 : 1));
}

// A checksum of what a piece writes outside the registers: colour RAM and NBG0's names.
static uint32_t
_memory_sum(void)
{
	const volatile uint16_t * const cram = (const volatile uint16_t *)VDP2_CRAM_ADDR(0);
	const volatile uint16_t * const names = _names_address();
	uint32_t sum = 0;

	for (uint32_t k = 0; k < (VDP2_CRAM_SIZE / sizeof(uint16_t)); k++) {
		sum = (sum << 5) + (sum >> 27) + cram[k];
	}
	for (uint32_t k = 0; k < NAMES; k++) {
		sum = (sum << 5) + (sum >> 27) + names[k];
	}

	return sum;
}

// The words of LT_WORDS: a row of names flipped left to right, and as it is. The flip is bit 30 of a two-word name
// (its first word's 14) and bit 10 of a one-word one in the 10-bit character mode (ST-058-R2, Figure 4.9, pp. 69-70).
static void
_names_fill(void)
{
	const volatile uint16_t * const names = _names_address();
	const bool two = _layer.nbg[0].two_words;

	for (uint32_t k = 0; k < NAMES; k++) {
		const uint16_t flip = two ? (((k & 1) == 0) ? 0x4000 : 0) : 0x0400;

		_names[k] = names[k] ^ flip;
		_names[NAMES + k] = names[k];
	}
}

static uint32_t
_pieces_fill(uint32_t pass, loading_piece_t *pieces)
{
	volatile uint16_t *names;

	switch (pass) {
	case LT_SCROLL:
	case LT_COMMITS:
		pieces[0] = (loading_piece_t)LOADING_SCROLL(VDP2_SCRN_NBG0, STEP_FIELDS, FIX16(1.0f), FIX16(0.5f));
		return 1;
	case LT_DOTS:
		pieces[0] = (loading_piece_t)LOADING_SCROLL(VDP2_SCRN_NBG2, STEP_FIELDS, FIX16(-1.0f), 0);
		return 1;
	case LT_COLOURS:
		pieces[0] = (loading_piece_t)LOADING_COLOURS(VDP2_CRAM_ADDR(_layer.nbg[0].cram_region + 1), COLOURS - 1,
		    LOADING_CONSOLE ? 4 : 1);
		return 1;
	case LT_BLINK:
		pieces[0] = (loading_piece_t)LOADING_BLINK(VDP2_SCRN_NBG0, STEP_FIELDS_SLOW);
		return 1;
	case LT_SPRITES:
		pieces[0] = (loading_piece_t)LOADING_BLINK(VDP2_SCRN_SPRITE, STEP_FIELDS_SLOW);
		return 1;
	default:
		names = _names_address();
		pieces[0] = (loading_piece_t)LOADING_WORDS((uintptr_t)names, NAMES, _names, 2, _names_saved,
		    STEP_FIELDS_SLOW);
		return 1;
	}
}

static void
_pass(uint32_t pass)
{
	static loading_piece_t pieces[1];
	const uint32_t count = _pieces_fill(pass, pieces);
	const uint32_t sum = _memory_sum();
	size_t size = 0;

	printf("STILL %lu\n", (unsigned long)pass);
	_fields_wait(LT_STILL_FIELDS);

	_commits = (pass == LT_COMMITS);
	if (!LOADING_STILL) {
		loading_start(pieces, count);
	}
	printf("LOAD %lu\n", (unsigned long)pass);

	const uint32_t moved = loading_fields_get();
	const uint32_t first = _vblanks;

	_result[pass].status = fs_load("LOAD.BIN", (void *)LWRAM(0), LT_FILE_BYTES, &size);
	_result[pass].load = _vblanks - first;
	_result[pass].moved = loading_fields_get() - moved;
	printf("LOADED %lu\n", (unsigned long)pass);
	loading_stop();
	_commits = false;

	_result[pass].back = (_memory_sum() == sum) && !loading_on();
	_fields_wait(LT_STILL_FIELDS);
	printf("BACK %lu fields %lu moved %lu memory %u size %lu %s\n", (unsigned long)pass,
	    (unsigned long)_result[pass].load, (unsigned long)_result[pass].moved, _result[pass].back,
	    (unsigned long)size, fs_load_status_name(_result[pass].status));
}

#if LOADING_CONSOLE
// The counts on the screen, between two passes.
#define TEXT_ROW	4
#define TEXT_TITLE	"loading 0.1.0 (#914)"
static void
_console_row(uint32_t pass, const char *state)
{
	dbgio_printf("\x1b[%lu;2H%-15s %s", (unsigned long)(TEXT_ROW + pass), _pass_text[pass], state);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}
#endif

int
main(void)
{
	vdp_sync_vblank_in_set(_vblank_in, NULL);
	_picture_set();
	_names_fill();

#if LOADING_CONSOLE
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2;2H%s", TEXT_TITLE);

	while (true) {
		for (uint32_t pass = 0; pass < LT_PASSES; pass++) {
			char state[40];

			_console_row(pass, "loading           ");
			_pass(pass);
			snprintf(state, sizeof(state), "%lu of %lu %s", (unsigned long)_result[pass].moved,
			    (unsigned long)_result[pass].load, (_result[pass].back &&
			    (_result[pass].status == FS_LOAD_OK) && (_result[pass].moved == _result[pass].load)) ? "ok  " : "FAIL");
			_console_row(pass, state);
		}
	}
#else
	for (uint32_t pass = 0; pass < LT_PASSES; pass++) {
		printf("PASS %lu %s\n", (unsigned long)pass, _pass_text[pass]);
		_pass(pass);
	}
	printf("DONE\n");

	while (true) {
	}
#endif
}
