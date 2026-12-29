# libmenu

Menus: a list of entries with a cursor, drawn as text on the debug console (dbgio) or row by row by the program, in
its own letters, for a test disc, a pause, an options page or a title's menu. The library keeps the cursor and the
view and calls the entries' functions; it reads no pad. The program reads the input, in a function of its own the menu
calls each frame, and decides what moves the cursor or chooses an entry.

A program takes it with `LIBRARIES menu` in `saturn_add_disc`, or `janus add menu`, and `#include <menu.h>` (or
`<scroll_menu.h>`).

## The example

[`sdk/samples/menu`](../../samples/menu/main.c): three entries, Red, Green and Blue, moved through with the D-pad;
A paints the back screen the colour of the entry under the cursor.

```c
#include <menu.h>

#define ENTRY_COUNT 3
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

static void _colour_choose(void *work, menu_entry_t *entry);

static menu_entry_t _entries[ENTRY_COUNT] = {
	MENU_ACTION_ENTRY("Red", _colour_choose),
	MENU_ACTION_ENTRY("Green", _colour_choose),
	MENU_ACTION_ENTRY("Blue", _colour_choose)
};

static const rgb1555_t _colours[ENTRY_COUNT] = {
	RGB1555(1, 31, 0, 0), RGB1555(1, 0, 31, 0), RGB1555(1, 0, 0, 31)
};

static rgb1555_t _background = RGB1555(1, 0, 0, 0);
static smpc_peripheral_digital_t _digital;

// work is the menu that called it, entry the entry chosen.
static void
_colour_choose(void *work __unused, menu_entry_t *entry)
{
	_background = _colours[entry - _entries];
}

// A press is a button down now and not the frame before.
static bool
_pressed(bool now, bool before)
{
	return now && !before;
}

// Called by menu_update once a frame.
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
	_menu.flags = MENU_ENABLED | MENU_INPUT_ENABLED;

	while (true) {
		smpc_peripheral_process();
		smpc_peripheral_digital_port(1, &_digital);

		dbgio_puts("\x1b[H\x1b[2J");	// home and clear: the menu is drawn again every frame
		menu_update(&_menu);
		vdp2_scrn_back_color_set(BACK_VRAM, _background);

		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
	}
}
```

The input reads a press, not a held button: the pad stays down for several frames, and a cursor moved on every one
of them would run to the end of the list.

The check presses Down and then A (`input.json`, at frames 900 and 960), so Green is chosen. The same disc with no
input is a control: the back screen keeps its dark blue and the check fails. So does `menu_control`, the sample built
with a menu without `MENU_INPUT_ENABLED`, with the same input: its input function is never called. So does a menu
whose cursor moved on every frame Down was held: it ends on Blue (measured, with the press read as a level).

```
py sdk/tests/framecheck.py build/sdk/samples/menu/menu.cue sdk/samples/menu/expected.json --input sdk/samples/menu/input.json
py sdk/tests/framecheck.py build/sdk/samples/menu/menu.cue sdk/samples/menu/expected.json
py sdk/tests/framecheck.py build/sdk/samples/menu/menu_control.cue sdk/samples/menu/expected.json --input sdk/samples/menu/input.json
```

## Drawn by the program

A menu in the game's own letters, on a plane or with sprites, gives a **row callback** (`menu_rows_set`,
`scroll_menu_rows_set`) and is updated with `menu_rows_update` or `scroll_menu_rows_update` in place of `menu_update`
or `scroll_menu_update`. The callback gets the row's place in the view, its entry (NULL for a row past the list, to
be left empty) and whether it is lit, and is called only for the rows that changed: another entry, another text or lit
or no longer lit. A menu nobody touches calls it for none. The program gives the menu an array of `menu_row_t`, one a
row, and calls `menu_rows_redraw` after clearing the screen or when something a row shows besides its text changed.

[`rows.c`](../../samples/menu/rows.c) is such a menu: ten entries in a view of five, on NBG0, the lit one in yellow.
Its core:

```c
// LIBRARIES menu
#include <scroll_menu.h>

#define VIEW_ROWS 5

static menu_entry_t _entries[] = {
	MENU_TEXT_ENTRY("Act 1", NULL), MENU_TEXT_ENTRY("Act 2", NULL), MENU_TEXT_ENTRY("Act 3", NULL),
	MENU_TEXT_ENTRY("Act 4", NULL), MENU_TEXT_ENTRY("Act 5", NULL), MENU_TEXT_ENTRY("Act 6", NULL)
};

static menu_row_t _rows[VIEW_ROWS];
static scroll_menu_t _menu;
static input_repeat_t _repeat = { .delay = 15, .period = 4 };

// The program's own letters.
static void
_row(void *work, menu_cursor_t row, menu_entry_t *entry, bool lit)
{
	const char * const text = (entry != NULL) ? scroll_menu_entry_text(work, entry) : "";

	(void)row;
	(void)text;
	(void)lit;
}

static void
_input(scroll_menu_t *menu)
{
	const input_device_t * const pad = input_find(1, 0);

	if (pad == NULL) {
		return;
	}

	// A step on the press, again after 15 fields held and then every 4.
	const input_buttons_t act = input_repeat_update(&_repeat, pad->held, 1);

	if ((act & INPUT_DOWN) != 0) {
		scroll_menu_cursor_down(menu);
	} else if ((act & INPUT_UP) != 0) {
		scroll_menu_cursor_up(menu);
	}
	if ((pad->pressed & INPUT_B) != 0) {
		(void)scroll_menu_back_move(menu);
	}
}

static void
_setup(void)
{
	scroll_menu_init(&_menu);
	scroll_menu_entries_set(&_menu, _entries, 6);
	scroll_menu_input_set(&_menu, _input);
	scroll_menu_rows_set(&_menu, _row, _rows, VIEW_ROWS);
	scroll_menu_back_set(&_menu, 5);
	_menu.view_height = VIEW_ROWS;
	_menu.bottom_index = 5;
	_menu.flags = SCROLL_MENU_ENABLED | SCROLL_MENU_INPUT_ENABLED | SCROLL_MENU_TEXT | SCROLL_MENU_WRAP |
	    SCROLL_MENU_CENTER;
}

// Once a frame, after input_update().
static void
_frame(void)
{
	scroll_menu_rows_update(&_menu);
}
```

The options, all off unless set:

| option | what it does |
| --- | --- |
| `MENU_WRAP`, `SCROLL_MENU_WRAP` | the cursor goes around the ends, the view with it |
| `SCROLL_MENU_CENTER` | the lit entry stays in the middle of the view while there are entries on both sides |
| `MENU_TEXT`, `SCROLL_MENU_TEXT` | an entry's `text`, the program's by pointer (`MENU_TEXT_ENTRY`), in place of its 48-byte label |
| `menu_back_set()`, `scroll_menu_back_set()` | the entry `menu_back_move()` goes to, on the program's B |

`menu_rows_update` and `scroll_menu_rows_update` call the input function first and then draw, so a step is on the
screen in the frame it was taken. A program that calls them, and not `menu_update`, links none of dbgio for its menu:
the linker drops `menu_update` with the calls it makes (in the sample's map, `menu.c.obj` still names `dbgio_puts`, and
the program has no such symbol). `input_repeat_update` is [`input.h`](../libjanus/kernel/input/input.h)'s: it takes the
held buttons, from the input layer or the program's own, and returns those that act.

The PC test ([`tests/libmenu`](../../tests/libmenu/menu_test.c)) plays a scripted pad over a list longer than its view
and compares the rows each step gives, at the edges and in the middle, with and without going around the ends.

## What to know

- **`menu_update` draws and then reads.** For each entry it prints the cursor (glyph 10H of the debug font, an arrow,
  on the cursor's line; a space on the others), calls the entry's update function if it has one, and prints the label
  and a newline; then it calls the input function. It prints where the console's cursor is, so a program clears or
  homes it first.
- **Nothing happens without `MENU_ENABLED`**: `menu_update`, the cursor moves and the calls all return at once.
  **The input function runs only with `MENU_INPUT_ENABLED`** too: a menu without it is drawn and keeps its cursor, but
  takes no input, as a menu behind the one that has the pad. A `scroll_menu_t` carries the same two flags
  (`SCROLL_MENU_ENABLED`, `SCROLL_MENU_INPUT_ENABLED`).
- **The entries.** `MENU_ACTION_ENTRY(label, action)` is an entry that does something when chosen
  (`menu_action_call`). `MENU_CYCLE_ENTRY(format, cycle, update)` is a setting that steps through values
  (`menu_cycle_call` with a direction, -1 or 1, for Left and Right). Its label starts empty: `menu_update` calls its
  update function before printing it, which is where the program writes the label into the entry's 48 characters,
  from the format and the value. `MENU_ACTION_CYCLE_ENTRY` is both.
- **The cursor** stops at the first and last entries (unless the menu goes around them), and won't move onto an entry
  whose text is empty: such an entry is a line the cursor can't pass.
- **Longer lists:** `scroll_menu_t` (`scroll_menu.h`) keeps a view of `view_height` rows of a longer list and scrolls
  it with the cursor. Its entries are the whole list, or, for one made as it is read, a window of `view_height` entries
  the program fills: the files sample ([`sdk/samples/files`](../../samples/files/main.c)) lists a disc's root folder
  that way. Around the ends, the middle and the back entry need the whole list. Its text drawing writes every entry it
  holds; the view is what a row callback draws.

The functions, one by one: the reference, [`menu.h`](menu.h) and [`scroll_menu.h`](scroll_menu.h).
