# libmenu

Text menus on the debug console (dbgio): a list of entries with a cursor, drawn a line an entry, for a test disc, a
debug screen or an options page. The library keeps the cursor and calls the entries' functions; it reads no pad and
draws nothing but text. The program reads the input, in a function of its own the menu calls each frame, and decides
what moves the cursor or chooses an entry.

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
- **The cursor** stops at the first and last entries, and won't move onto an entry whose label is empty: such an
  entry is a line the cursor can't pass.
- **Longer lists:** `scroll_menu_t` (`scroll_menu.h`) shows `view_height` lines of a longer list and scrolls them
  with the cursor; the files sample ([`sdk/samples/files`](../../samples/files/main.c)) lists a disc's root folder with
  it.

The functions, one by one: the reference, [`menu.h`](menu.h) and [`scroll_menu.h`](scroll_menu.h).
