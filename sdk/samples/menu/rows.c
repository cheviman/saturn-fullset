/**
 *    Name:         rows.c
 *    Description:  libmenu's menu drawn by the program (#1166): a list of nine acts and Back in a view of five, in the
 *                  program's own letters on NBG0, the lit one in yellow and kept in the middle, around the ends, with
 *                  Up and Down repeating when held. A paints the back screen the lit entry's colour and B goes to
 *                  Back. The frame check presses Up twice and A, so Act 9 is chosen; menu_rows_control's menu doesn't
 *                  go around the ends, so Up does nothing and A chooses Act 1. No dbgio is linked for it.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <scroll_menu.h>
#include <scroll_plane.h>
#include <text.h>

#include "letters.h"

// 1 in menu_rows_control, the disc whose list stops at its ends.
#ifndef MENU_CONTROL
#define MENU_CONTROL		0
#endif

// The view's rows, the fields from a press to its first repeat, and between repeats.
#define VIEW_ROWS		5
#define REPEAT_DELAY		15
#define REPEAT_PERIOD		4

// The plane's map in cells, sides that divide 64, and where the list is on it: a glyph of 8 x 16 dots is one cell
// across and two down.
#define MAP_WIDTH		64
#define MAP_HEIGHT		32
#define LIST_COLUMN		16
#define LIST_ROW		6
#define GLYPH_ROWS		2
#define LIST_COLUMNS		8	// The widest entry's characters

// The palettes of the plane: the font's, and the lit entry's.
#define PALETTE_PLAIN		0
#define PALETTE_LIT		1
#define PALETTE_COLOURS		16
#define COLOUR_LIT		RGB1555(1, 31, 31, 0)

#define TEXT_PRIORITY		6

// The back screen's one colour, in the word the samples keep it in, and what expected-rows.json checks: the chosen
// entry's place in the list gives it, red up and green down a step each.
#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x01FFFE)
#define COLOUR_START		RGB1555(1, 0, 3, 15)
#define COLOUR_STEP		3
#define COLOUR_CHOSEN(i)	RGB1555(1, (i) * COLOUR_STEP, 31 - ((i) * COLOUR_STEP), 0)

static void _choose(void *work, menu_entry_t *entry);

static menu_entry_t _entries[] = {
	MENU_TEXT_ENTRY("Act 1", _choose),
	MENU_TEXT_ENTRY("Act 2", _choose),
	MENU_TEXT_ENTRY("Act 3", _choose),
	MENU_TEXT_ENTRY("Act 4", _choose),
	MENU_TEXT_ENTRY("Act 5", _choose),
	MENU_TEXT_ENTRY("Act 6", _choose),
	MENU_TEXT_ENTRY("Act 7", _choose),
	MENU_TEXT_ENTRY("Act 8", _choose),
	MENU_TEXT_ENTRY("Act 9", _choose),
	MENU_TEXT_ENTRY("Back", _choose)
};

#define ENTRY_COUNT		(sizeof(_entries) / sizeof(_entries[0]))

static const text_font_t _font = TEXT_FONT(letters, LETTERS, NULL);
static plane_cell_t _map[MAP_WIDTH * MAP_HEIGHT];
static uint16_t _palettes[2][PALETTE_COLOURS];
static plane_layer_t _layer;
static menu_row_t _rows[VIEW_ROWS];
static scroll_menu_t _menu;
static input_repeat_t _repeat = { .delay = REPEAT_DELAY, .period = REPEAT_PERIOD };
// A row was drawn into the map: it goes to VRAM in the next vertical blank.
static bool _changed;

static void
_choose(void *work __unused, menu_entry_t *entry)
{
	const uint32_t index = entry - _entries;

	vdp2_scrn_back_color_set(BACK_VRAM, COLOUR_CHOSEN(index));
}

// One row of the view: the entry's text padded over what the row had, or spaces for a row past the list.
static void
_row_draw(void *work, menu_cursor_t row, menu_entry_t *entry, bool lit)
{
	char text[LIST_COLUMNS + 1];
	const char *source = (entry != NULL) ? scroll_menu_entry_text(work, entry) : "";

	for (uint32_t i = 0; i < LIST_COLUMNS; i++) {
		text[i] = (*source != '\0') ? *source++ : ' ';
	}
	text[LIST_COLUMNS] = '\0';

	text_vdp2_write(&_font, _map, MAP_WIDTH, MAP_HEIGHT, LIST_COLUMN, LIST_ROW + (row * GLYPH_ROWS),
	    lit ? PALETTE_LIT : PALETTE_PLAIN, text);

	_changed = true;
}

static void
_menu_input(scroll_menu_t *menu)
{
	const input_device_t * const pad = input_find(1, 0);

	if (pad == NULL) {
		return;
	}

	const input_buttons_t act = input_repeat_update(&_repeat, pad->held, 1);

	if ((act & INPUT_DOWN) != 0) {
		scroll_menu_cursor_down(menu);
	} else if ((act & INPUT_UP) != 0) {
		scroll_menu_cursor_up(menu);
	}

	if ((pad->pressed & INPUT_A) != 0) {
		scroll_menu_action_call(menu);
	} else if ((pad->pressed & INPUT_B) != 0) {
		(void)scroll_menu_back_move(menu);
	}
}

static const plane_t _plane = {
	.screen = VDP2_SCRN_NBG0,
	.colours = PLANE_BANKS_COLOURS_16,
	.tiles = letters,
	.tile_count = LETTERS_GLYPHS * GLYPH_ROWS,
	.map = _map,
	.map_width = MAP_WIDTH,
	.map_height = MAP_HEIGHT,
	.palettes = _palettes[0],
	.palette_count = 2,
	.priority = TEXT_PRIORITY,
	.pn_bank = PLANE_BANKS_ANY,
	.cg_bank = PLANE_BANKS_ANY
};

void
main(void)
{
	plane_layer_config_t config = PLANE_LAYER_CONFIG_DEFAULT;

	for (uint32_t i = 0; i < PALETTE_COLOURS; i++) {
		_palettes[PALETTE_PLAIN][i] = letters_palette[i];
		_palettes[PALETTE_LIT][i] = COLOUR_LIT.raw;
	}

	plane_layer_set(&_layer, &_plane, 1, &config);

	input_init();

	scroll_menu_init(&_menu);
	scroll_menu_entries_set(&_menu, _entries, ENTRY_COUNT);
	scroll_menu_input_set(&_menu, _menu_input);
	scroll_menu_rows_set(&_menu, _row_draw, _rows, VIEW_ROWS);
	scroll_menu_back_set(&_menu, ENTRY_COUNT - 1);
	_menu.view_height = VIEW_ROWS;
	_menu.bottom_index = ENTRY_COUNT - 1;
	_menu.flags = SCROLL_MENU_ENABLED | SCROLL_MENU_INPUT_ENABLED | SCROLL_MENU_TEXT | SCROLL_MENU_CENTER;
#if !MENU_CONTROL
	_menu.flags |= SCROLL_MENU_WRAP;
#endif

	while (true) {
		input_update();
		scroll_menu_rows_update(&_menu);

		vdp2_sync();
		vdp2_sync_wait();

		// In the vertical blank: the list's box of the map.
		if (_changed) {
			plane_map_update(&_layer, VDP2_SCRN_NBG0, LIST_COLUMN, LIST_ROW, LIST_COLUMNS,
			    VIEW_ROWS * GLYPH_ROWS);
			_changed = false;
		}
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, COLOUR_START);
	vdp2_tvmd_display_set();
}
