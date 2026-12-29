/**
 *    Name:         menu_test.c
 *    Description:  libmenu on the PC (#1166): a scripted pad over a list longer than its view, and the rows that the
 *                  row callback is given at each step, scrolling at the edges and with the cursor in the middle, with
 *                  and without going around the ends; the action's entry once the view has moved; texts by pointer,
 *                  the back entry, the repeat of held buttons, and the debug text of a menu with no row callback.
 *                  With --control one step is expected wrong, and the test must fail.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <input.h>
#include <scroll_menu.h>

#define LIST_COUNT	6
#define VIEW_ROWS	4
#define LOG_CHARS	512
/* The pad of the script: a press and then a release for each letter */
#define SCRIPT		"DDDDDDUUUUUU"
#define STEPS		(sizeof(SCRIPT))	/* The first update, then one a letter */

static int _failures;
static char _rows_log[LOG_CHARS];
static char _text_log[LOG_CHARS];
static input_buttons_t _held;
static input_repeat_t _repeat;
static const menu_entry_t *_chosen;

void
dbgio_puts(const char *buffer)
{
	(void)strncat(_text_log, buffer, sizeof(_text_log) - strlen(_text_log) - 1);
}

static void
_check(const char *name, const char *got, const char *expected)
{
	if (strcmp(got, expected) != 0) {
		(void)printf("FAIL %s: got \"%s\", expected \"%s\"\n", name, got, expected);
		_failures++;
	}
}

static void
_check_int(const char *name, long got, long expected)
{
	if (got != expected) {
		(void)printf("FAIL %s: got %ld, expected %ld\n", name, got, expected);
		_failures++;
	}
}

/* "row text", with * when lit and - for an empty row */
static void
_row_add(menu_cursor_t row, const char *text, bool lit)
{
	const size_t length = strlen(_rows_log);

	(void)snprintf(&_rows_log[length], sizeof(_rows_log) - length, "%s%d%s%s", (length > 0) ? " " : "", row,
	    text, lit ? "*" : "");
}

static void
_row(void *work, menu_cursor_t row, menu_entry_t *entry, bool lit)
{
	_row_add(row, (entry != NULL) ? menu_entry_text(work, entry) : "-", lit);
}

static void
_scroll_row(void *work, menu_cursor_t row, menu_entry_t *entry, bool lit)
{
	_row_add(row, (entry != NULL) ? scroll_menu_entry_text(work, entry) : "-", lit);
}

static void
_action(void *work, menu_entry_t *entry)
{
	_chosen = entry;
}

static void
_scroll_input(scroll_menu_t *menu)
{
	const input_buttons_t act = input_repeat_update(&_repeat, _held, 1);

	if ((act & INPUT_DOWN) != 0) {
		scroll_menu_cursor_down(menu);
	} else if ((act & INPUT_UP) != 0) {
		scroll_menu_cursor_up(menu);
	}
}

static const char * const _names[] = { "A", "B", "C", "D", "E", "F", "G", "H", "I", "J" };

static void
_entries_fill(menu_entry_t *entries, uint32_t count)
{
	(void)memset(entries, 0, sizeof(*entries) * count);

	for (uint32_t i = 0; i < count; i++) {
		(void)snprintf(entries[i].label, sizeof(entries[i].label), "%s", _names[i]);
		entries[i].action_fn = _action;
	}
}

static void
_scroll_setup(scroll_menu_t *menu, menu_entry_t *entries, uint32_t count, uint32_t view, menu_row_t *rows,
    uint32_t flags)
{
	scroll_menu_init(menu);
	scroll_menu_entries_set(menu, entries, count);
	scroll_menu_input_set(menu, _scroll_input);
	if (rows != NULL) {
		scroll_menu_rows_set(menu, _scroll_row, rows, view);
	}
	menu->view_height = view;
	menu->bottom_index = count - 1;
	menu->flags = SCROLL_MENU_ENABLED | SCROLL_MENU_INPUT_ENABLED | flags;

	(void)memset(&_repeat, 0, sizeof(_repeat));
	_repeat.delay = 100;
	_held = 0;
}

static void
_scroll_step(scroll_menu_t *menu, input_buttons_t held)
{
	_held = held;
	_rows_log[0] = '\0';
	scroll_menu_rows_update(menu);
}

static void
_press(scroll_menu_t *menu, input_buttons_t button, uint32_t times)
{
	for (uint32_t i = 0; i < times; i++) {
		_scroll_step(menu, button);
		_scroll_step(menu, 0);
	}
}

static void
_script_run(const char *name, uint32_t flags, const char * const *expected)
{
	static menu_entry_t entries[LIST_COUNT];
	static menu_row_t rows[VIEW_ROWS];
	scroll_menu_t menu;
	char step_name[64];

	_entries_fill(entries, LIST_COUNT);
	_scroll_setup(&menu, entries, LIST_COUNT, VIEW_ROWS, rows, flags);

	for (uint32_t step = 0; step < STEPS; step++) {
		(void)snprintf(step_name, sizeof(step_name), "%s step %u", name, step);

		_scroll_step(&menu, (step == 0) ? 0 : ((SCRIPT[step - 1] == 'D') ? INPUT_DOWN : INPUT_UP));
		_check(step_name, _rows_log, expected[step]);

		/* Released, nothing changes: no row is drawn */
		_scroll_step(&menu, 0);
		_check(step_name, _rows_log, "");
	}
}

static void
_test_scroll(bool control)
{
	static const char * const edge[STEPS] = {
		"0A* 1B 2C 3D",
		"0A 1B*", "1B 2C*", "2C 3D*", "0B 1C 2D 3E*", "0C 1D 2E 3F*", "",
		"2E* 3F", "1D* 2E", "0C* 1D", "0B* 1C 2D 3E", "0A* 1B 2C 3D", ""
	};
	static const char * const edge_wrap[STEPS] = {
		"0A* 1B 2C 3D",
		"0A 1B*", "1B 2C*", "2C 3D*", "0B 1C 2D 3E*", "0C 1D 2E 3F*", "0A* 1B 2C 3D",
		"0C 1D 2E 3F*", "2E* 3F", "1D* 2E", "0C* 1D", "0B* 1C 2D 3E", "0A* 1B 2C 3D"
	};
	static const char * const center[STEPS] = {
		"0A* 1B 2C 3D",
		"0A 1B*", "0B 1C* 2D 3E", "0C 1D* 2E 3F", "1D 2E*", "2E 3F*", "",
		"2E* 3F", "1D* 2E", "0B 1C* 2D 3E", "0A 1B* 2C 3D", "0A* 1B", ""
	};
	static const char * const center_wrap[STEPS] = {
		"0A* 1B 2C 3D",
		"0A 1B*", "0B 1C* 2D 3E", "0C 1D* 2E 3F", "1D 2E*", "2E 3F*", "0A* 1B 2C 3D",
		"0C 1D 2E 3F*", "2E* 3F", "1D* 2E", "0B 1C* 2D 3E", "0A 1B* 2C 3D", "0A* 1B"
	};
	const char *wrong[STEPS];

	(void)memcpy((void *)wrong, (const void *)edge, sizeof(wrong));
	if (control) {
		wrong[4] = "0B 1C 2D* 3E";
	}

	_script_run("edge", 0, wrong);
	_script_run("edge wrap", SCROLL_MENU_WRAP, edge_wrap);
	_script_run("center", SCROLL_MENU_CENTER, center);
	_script_run("center wrap", SCROLL_MENU_CENTER | SCROLL_MENU_WRAP, center_wrap);
}

/* Which entry the action gets once the view has moved, in the two ways of holding the entries */
static void
_test_action(void)
{
	static menu_entry_t entries[10];
	static menu_row_t rows[3];
	scroll_menu_t menu;

	_entries_fill(entries, 10);
	_scroll_setup(&menu, entries, 10, 3, rows, 0);
	_scroll_step(&menu, 0);
	_press(&menu, INPUT_DOWN, 5);
	scroll_menu_action_call(&menu);
	_check_int("whole list: cursor", scroll_menu_cursor(&menu), 5);
	_check_int("whole list: view", scroll_menu_local_cursor(&menu), 3);
	_check_int("whole list: action's entry", (long)(_chosen - entries), 5);

	/* A window of 3 entries over a list of 10, as the files sample holds it: the entry is the row's */
	_entries_fill(entries, 3);
	_scroll_setup(&menu, entries, 3, 3, rows, 0);
	menu.bottom_index = 9;
	_scroll_step(&menu, 0);
	_press(&menu, INPUT_DOWN, 5);
	scroll_menu_action_call(&menu);
	_check_int("window: cursor", scroll_menu_cursor(&menu), 5);
	_check_int("window: action's entry", (long)(_chosen - entries), 2);
}

static void
_test_text_back(void)
{
	static char volume[] = "Volume 3";
	static menu_entry_t entries[] = {
		MENU_TEXT_ENTRY("An act whose name is longer than the forty-seven characters of a label", _action),
		MENU_TEXT_ENTRY(volume, _action),
		MENU_ACTION_ENTRY("Back", _action),
		MENU_ACTION_ENTRY("", NULL)
	};
	static menu_row_t rows[5];
	static menu_t menu;

	menu_init(&menu);
	menu_entries_set(&menu, entries, 4);
	menu_rows_set(&menu, _row, rows, 5);
	menu.flags = MENU_ENABLED | MENU_TEXT | MENU_WRAP;

	_rows_log[0] = '\0';
	menu_rows_update(&menu);
	_check("text: first", _rows_log,
	    "0An act whose name is longer than the forty-seven characters of a label* 1Volume 3 2Back 3 4-");

	/* The program writes in its own text: only that row */
	volume[7] = '4';
	_rows_log[0] = '\0';
	menu_rows_update(&menu);
	_check("text: value changed", _rows_log, "1Volume 4");

	_rows_log[0] = '\0';
	menu_rows_redraw(&menu);
	menu_rows_update(&menu);
	_check_int("redraw: rows", (strstr(_rows_log, "4-") != NULL) && (strstr(_rows_log, "0An") != NULL), 1);

	/* Around the ends, the entry with no text is not passed onto */
	menu_cursor_up_move(&menu);
	_check_int("wrap onto an empty entry", menu_cursor(&menu), 0);

	_check_int("back: none", menu_back_move(&menu), 0);
	menu_back_set(&menu, 2);
	_check_int("back: moved", menu_back_move(&menu), 1);
	_check_int("back: cursor", menu_cursor(&menu), 2);
	menu_back_set(&menu, MENU_BACK_NONE);
	_check_int("back: none again", menu_back_move(&menu), 0);

	static menu_entry_t list[10];
	static menu_row_t list_rows[3];
	scroll_menu_t scroll_menu;

	_entries_fill(list, 10);
	_scroll_setup(&scroll_menu, list, 10, 3, list_rows, 0);
	_scroll_step(&scroll_menu, 0);
	scroll_menu_back_set(&scroll_menu, 8);
	_check_int("scroll back: moved", scroll_menu_back_move(&scroll_menu), 1);
	_scroll_step(&scroll_menu, 0);
	_check("scroll back: rows", _rows_log, "0G 1H 2I*");
}

static void
_test_repeat(void)
{
	input_repeat_t repeat = { .delay = 3, .period = 2 };
	char fired[11];

	for (uint32_t field = 0; field < 10; field++) {
		fired[field] = (input_repeat_update(&repeat, INPUT_DOWN, 1) != 0) ? '1' : '0';
	}
	fired[10] = '\0';
	_check("repeat: held 10 fields", fired, "1001010101");

	/* Released and pressed again, and a second button: it acts alone and starts the wait again */
	_check_int("repeat: released", (long)input_repeat_update(&repeat, 0, 1), 0);
	_check_int("repeat: again", (long)input_repeat_update(&repeat, INPUT_DOWN, 1), INPUT_DOWN);
	_check_int("repeat: second", (long)input_repeat_update(&repeat, INPUT_DOWN | INPUT_A, 1), INPUT_A);
	_check_int("repeat: wait", (long)input_repeat_update(&repeat, INPUT_DOWN | INPUT_A, 2), 0);
	_check_int("repeat: both", (long)input_repeat_update(&repeat, INPUT_DOWN | INPUT_A, 1), INPUT_DOWN | INPUT_A);
}

/* A menu as before #1166: no flag of the new ones and no row callback. The text pointer is never read. */
static void
_test_dbgio(void)
{
	static menu_entry_t entries[] = {
		MENU_ACTION_ENTRY("Red", NULL),
		MENU_ACTION_ENTRY("Green", NULL)
	};
	static menu_t menu;

	entries[0].text = (const char *)&menu;	/* Left by a program that fills entries field by field */

	menu_init(&menu);
	menu_entries_set(&menu, entries, 2);
	menu.flags = MENU_ENABLED;
	menu_cursor_down_move(&menu);

	_text_log[0] = '\0';
	menu_update(&menu);
	_check("dbgio", _text_log, " Red\n\x10Green\n");
}

int
main(int argc, char **argv)
{
	const bool control = (argc > 1) && (strcmp(argv[1], "--control") == 0);

	_test_scroll(control);
	_test_action();
	_test_text_back();
	_test_repeat();
	_test_dbgio();

	(void)printf("menu_test: %d failures\n", _failures);

	return (_failures == 0) ? 0 : 1;
}
