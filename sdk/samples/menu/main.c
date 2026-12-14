/**
 *    Name:         main.c
 *    Description:  The libmenu sample (#738): a menu of three colours driven by the pad, Red, Green, Blue; choosing
 *                  an entry with A paints the back screen its colour. The frame check presses Down then A, so Green
 *                  is chosen; the same disc run with no input is a control, which keeps the dark blue, and so is the
 *                  disc built with MENU_CONTROL, whose menu lacks MENU_INPUT_ENABLED: its input function is never
 *                  called (#768).
 *    Version:      0.1.1
 *    Created:      13-12-2026
 *    Modified:     14-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <menu.h>

// 1 in menu_control, the disc whose menu doesn't take input.
#ifndef MENU_CONTROL
#define MENU_CONTROL		0
#endif

// What expected.json checks: change one, change the other. Dark blue is the back screen before any entry is chosen.
#define COLOUR_START		RGB1555(1, 0, 3, 15)
#define COLOUR_RED		RGB1555(1, 31, 0, 0)
#define COLOUR_GREEN		RGB1555(1, 0, 31, 0)
#define COLOUR_BLUE		RGB1555(1, 0, 0, 31)

// The back screen's single colour, in VDP2 VRAM bank B1 at the word the samples keep it in.
#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x01FFFE)

// The port the pad is read from: port 1, where the frame check's input goes.
#define PAD_PORT		1

// The menu prints one line per entry, and every frame starts at the top of a cleared screen.
#define ESC_CURSOR_HOME		"\x1b[H"
#define ESC_CLEAR		"\x1b[2J"

static rgb1555_t _background = COLOUR_START;
static smpc_peripheral_digital_t _digital;

static void _colour_choose(void *work, menu_entry_t *entry);

// One line per entry: menu_update prints the cursor glyph, the label and a newline. Every entry has the same action,
// which tells them apart by the entry it is given.
static menu_entry_t _entries[] = {
	MENU_ACTION_ENTRY("Red", _colour_choose),
	MENU_ACTION_ENTRY("Green", _colour_choose),
	MENU_ACTION_ENTRY("Blue", _colour_choose)
};

// The colour of each entry, in the entries' order.
static const rgb1555_t _colours[] = {
	COLOUR_RED,
	COLOUR_GREEN,
	COLOUR_BLUE
};

#define ENTRY_COUNT		(sizeof(_entries) / sizeof(_entries[0]))

_Static_assert((sizeof(_colours) / sizeof(_colours[0])) == ENTRY_COUNT, "a colour for every entry");

// An entry's action: work is the menu_t that called it (menu_action_call passes the menu), entry the entry chosen.
static void
_colour_choose(void *work __unused, menu_entry_t *entry)
{
	_background = _colours[entry - _entries];
}

// A press is a button down now and not down the frame before: the pad is held for many frames and the cursor must
// move once a press.
static bool
_pressed(bool now, bool before)
{
	return now && !before;
}

// The menu's callback: it runs once per frame, after the entries have been printed.
static void
_menu_input(menu_t *menu)
{
	if (_pressed(_digital.pressed.button.down, _digital.previous.pressed.button.down)) {
		menu_cursor_down_move(menu);
	}

	if (_pressed(_digital.pressed.button.up, _digital.previous.pressed.button.up)) {
		menu_cursor_up_move(menu);
	}

	if (_pressed(_digital.pressed.button.a, _digital.previous.pressed.button.a)) {
		menu_action_call(menu);
	}
}

void
main(void)
{
	static menu_t _menu;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	menu_init(&_menu);
	menu_entries_set(&_menu, _entries, ENTRY_COUNT);
	menu_input_set(&_menu, _menu_input);
	// menu_update calls _menu_input only with MENU_INPUT_ENABLED.
#if MENU_CONTROL
	_menu.flags = MENU_ENABLED;
#else
	_menu.flags = MENU_ENABLED | MENU_INPUT_ENABLED;
#endif

	while (true) {
		smpc_peripheral_process();
		smpc_peripheral_digital_port(PAD_PORT, &_digital);

		// Cursor home and clear: the menu is drawn again every frame, so a stale line would stay on screen.
		dbgio_puts(ESC_CURSOR_HOME ESC_CLEAR);
		menu_update(&_menu);

		vdp2_scrn_back_color_set(BACK_VRAM, _background);
		dbgio_flush();

		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, _background);
	smpc_peripheral_init();
	vdp2_tvmd_display_set();
}
