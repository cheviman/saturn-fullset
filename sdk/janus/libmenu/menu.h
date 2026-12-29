#ifndef _MENU_H_
#define _MENU_H_

/**
 * @file
 * @brief Declares a menu system with entries, cursor navigation, action/cycle callbacks, and input handling for
 * building interactive menus.
 *
 * Modified 29-12-2026 by Sebastian Toyos (#1166): rows drawn by the program, a list that goes around its ends, the
 * entry the back button goes to, and entries whose text is the program's.
 */

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

/** Builds a menu entry with a static label and an action callback; cycle and update are left NULL. */
#define MENU_ACTION_ENTRY(_label, _action) {                                   \
    .label        = _label,                                                    \
    .label_format = NULL,                                                      \
    .action_fn    = _action,                                                   \
    .update_fn    = NULL,                                                      \
    .cycle_fn     = NULL                                                       \
}

/** Builds an entry whose text is the program's, by pointer, with an action callback: of any length, and not copied.
 * The menu reads it only with MENU_TEXT (SCROLL_MENU_TEXT). */
#define MENU_TEXT_ENTRY(_text, _action) {                                      \
    .label        = "",                                                        \
    .label_format = NULL,                                                      \
    .action_fn    = _action,                                                   \
    .update_fn    = NULL,                                                      \
    .cycle_fn     = NULL,                                                      \
    .text         = _text                                                      \
}

/** Builds a menu entry with a format-string label, an update callback, and a cycle callback; action is left NULL. */
#define MENU_CYCLE_ENTRY(_label_format, _cycle, _update) {                     \
    .label        = "",                                                        \
    .label_format = _label_format,                                             \
    .action_fn    = NULL,                                                      \
    .update_fn    = _update,                                                   \
    .cycle_fn     = _cycle                                                     \
}

/** Builds a menu entry with a format-string label, an action callback, an update callback, and a cycle callback. */
#define MENU_ACTION_CYCLE_ENTRY(_label_format, _action, _cycle, _update) {     \
    .label        = "",                                                        \
    .label_format = _label_format,                                             \
    .action_fn    = _action,                                                   \
    .update_fn    = _update,                                                   \
    .cycle_fn     = _cycle                                                     \
}

/** A cursor counts a list's entries, past 127 too: a root folder's files, say. It was int8_t, and a list
 * of more than 128 left the bottom of a scroll menu negative, which blanked it on the first scroll (#80) */
typedef int16_t menu_cursor_t;
/** A menu: a list of entries, a cursor, and flags controlling its state. */
typedef struct menu menu_t;
/** One entry in a menu, holding a label and up to three callbacks. */
typedef struct menu_entry menu_entry_t;

/** Callback type taking a void pointer and a menu entry pointer. */
typedef void (*menu_action_t)(void *work, menu_entry_t *menu_entry);
/** Callback type taking a void pointer, a menu entry pointer, and a direction. */
typedef void (*menu_cycle_t)(void *work, menu_entry_t *menu_entry, int32_t direction);
/** Alias for menu_action_t. */
typedef menu_action_t menu_update_t;

/** Callback type taking a menu pointer. */
typedef void (*menu_input_fn_t)(menu_t *menu);

/** One entry in a menu: a label (static or formatted) and callbacks for action, cycling, and updating. */
struct menu_entry {
    /** Static label text, up to 47 characters plus NUL. */
    char label[48];
    /** Format string for dynamic labels, or NULL when label is used directly. */
    char *label_format;
    /** Action callback for the entry, or NULL. */
    menu_action_t action_fn;
    /** Cycle callback for the entry, or NULL. */
    menu_cycle_t cycle_fn;
    /** Update callback for the entry, or NULL. */
    menu_update_t update_fn;
    /** The program's own text, used in place of label when the menu has MENU_TEXT and this isn't NULL. Read only
     * then, so a program that fills entries field by field and never sets it is as before. */
    const char *text;
};

/* 48 of label and five pointers of the SH-2's 4 bytes; a PC test's pointers are of another size */
#if UINTPTR_MAX == UINT32_MAX
static_assert(sizeof(struct menu_entry) == 68);
#endif

/** Bit mask covering all defined menu flags. */
#define MENU_MASK (0x000F)

/** Flags controlling a menu's state and input handling. */
typedef enum {
    /** No flags set. */
    MENU_NONE          = 0,
    /** Enables the menu. */
    MENU_ENABLED       = 1 << 0,
    /** Enables input for the menu. */
    MENU_INPUT_ENABLED = 1 << 1,
    /** The cursor goes around the ends: up on the first entry goes to the last one, and down on the last to the
     * first. Without it the cursor stops at them. */
    MENU_WRAP          = 1 << 2,
    /** An entry with a text of the program's (menu_entry_t.text) shows it in place of its label. */
    MENU_TEXT          = 1 << 3
} menu_flags_t;

/** menu_back_set()'s "this menu has no entry for the back button", a menu's state after menu_init(). */
#define MENU_BACK_NONE (-1)

/**
 * A row callback: draw the row. work is the menu_t, or the scroll_menu_t for a scroll menu; row is the row's place in
 * the view, from 0 at the top; entry is the entry it shows, or NULL for a row past the list, to be left empty; lit is
 * true for the row the cursor is on. menu_entry_text() gives the entry's text.
 */
typedef void (*menu_row_fn_t)(void *work, menu_cursor_t row, menu_entry_t *entry, bool lit);

/** What a row showed when its callback was last called. The program gives an array of them, one a row of the view, and
 * reads and writes none of it. */
typedef struct menu_row {
    /** Private */
    const menu_entry_t *_entry;
    uint32_t _hash;
    bool _lit;
    bool _drawn;
} menu_row_t;

/** A menu: an array of entries, a cursor position, flags, and a user data pointer. */
struct menu {
    /** Pointer to the current menu entry. */
    menu_entry_t *current_entry;
    /** Pointer to the array of menu entries, or NULL when none are set. */
    menu_entry_t *entries;
    /** Bitwise combination of menu_flags_t values. */
    menu_flags_t flags;
    /** User data pointer for the menu. */
    void *data;

    /** Private */
    menu_cursor_t _cursor;
    /** Number of entries in the entries array. */
    uint16_t _entries_count;
    /** Input callback for the menu, or NULL. */
    menu_input_fn_t _input_fn;
    /** The back button's entry plus 1, so that 0 is none */
    menu_cursor_t _back;
    /** Row callback, the program's row states and how many, or NULL and 0 */
    menu_row_fn_t _row_fn;
    menu_row_t *_rows;
    uint16_t _rows_count;
};

/**
 * Puts a menu into a known state: entries NULL, flags MENU_NONE, data NULL, cursor 0, entry count 0 and no input
 * callback. current_entry is left as it was.
 *
 * @param menu The menu to initialise.
 *
 * ### Example
 * @code{.c}
 * menu_t m; menu_init(&m);
 * @endcode
 */
void menu_init(menu_t *menu);

/**
 * Points the menu at an array of entries; the count is stored only when entries is not NULL, and a NULL entries returns
 * without setting it.
 *
 * @param menu The menu to configure.
 * @param entries The array of menu entries to display.
 * @param count The number of entries in the array.
 *
 * ### Example
 * @code{.c}
 * extern menu_t menu; // the program's own, set up with menu_init
 * extern menu_entry_t my_entries[4]; // the program's own
 * menu_entries_set(&menu, my_entries, 4);
 * @endcode
 */
void menu_entries_set(menu_t *menu, menu_entry_t *entries, uint32_t count);
/**
 * Sets the callback the menu calls during update.
 *
 * @param menu The menu to configure.
 * @param input_fn The function to call during update.
 *
 * ### Example
 * @code{.c}
 * extern menu_t menu; // the program's own, set up with menu_init
 * extern void my_input_handler(menu_t *menu); // the program's own
 * menu_input_set(&menu, my_input_handler);
 * @endcode
 */
void menu_input_set(menu_t *menu, menu_input_fn_t input_fn);

/**
 * When the menu is enabled, writes each entry's label to the debug output, calling each entry's update function if it
 * is set, then calls the input handler if one is set and the flags have MENU_INPUT_ENABLED.
 *
 * @param menu The menu to update and display.
 *
 * ### Example
 * @code{.c}
 * extern menu_t menu; // the program's own, set up with menu_init
 * menu_update(&menu);
 * @endcode
 */
void menu_update(menu_t *menu);

/**
 * Returns the index of the currently highlighted entry.
 *
 * @param menu The menu to query.
 *
 * @return The cursor position as a menu_cursor_t.
 *
 * ### Example
 * @code{.c}
 * extern menu_t menu; // the program's own, set up with menu_init
 * menu_cursor_t pos = menu_cursor(&menu);
 * @endcode
 */
menu_cursor_t menu_cursor(menu_t *menu);
/**
 * When the menu is enabled, calls the internal clamp helper with -1.
 *
 * @param menu The menu to move the cursor in.
 *
 * ### Example
 * @code{.c}
 * extern menu_t menu; // the program's own, set up with menu_init
 * menu_cursor_up_move(&menu);
 * @endcode
 */
void menu_cursor_up_move(menu_t *menu);
/**
 * When the menu is enabled, calls the internal clamp helper with 1.
 *
 * @param menu The menu to move the cursor in.
 *
 * ### Example
 * @code{.c}
 * extern menu_t menu; // the program's own, set up with menu_init
 * menu_cursor_down_move(&menu);
 * @endcode
 */
void menu_cursor_down_move(menu_t *menu);
/**
 * When the menu is enabled, calls the current entry's cycle function with a direction normalized to -1 or 1.
 *
 * @param menu The menu whose current entry is cycled.
 * @param direction The raw direction value; negative becomes -1, otherwise 1.
 *
 * ### Example
 * @code{.c}
 * extern menu_t menu; // the program's own, set up with menu_init
 * menu_cycle_call(&menu, -1);
 * @endcode
 */
void menu_cycle_call(menu_t *menu, int32_t direction);
/**
 * When the menu is enabled, calls the current entry's action function if one is set.
 *
 * @param menu The menu whose current entry is activated.
 *
 * ### Example
 * @code{.c}
 * extern menu_t menu; // the program's own, set up with menu_init
 * menu_action_call(&menu);
 * @endcode
 */
void menu_action_call(menu_t *menu);

/**
 * Gives the menu a row callback: menu_rows_update() then draws with it, and writes nothing to the debug console.
 *
 * @param menu The menu.
 * @param row_fn Draws one row.
 * @param rows The program's, one a row of the view.
 * @param rows_count The view's rows. A list longer than the view takes a scroll_menu_t.
 *
 * ### Example
 * @code{.c}
 * extern menu_t menu; // the program's own, set up with menu_init
 * extern void my_row(void *work, menu_cursor_t row, menu_entry_t *entry, bool lit); // the program's own
 * static menu_row_t rows[4];
 * menu_rows_set(&menu, my_row, rows, 4);
 * @endcode
 */
void menu_rows_set(menu_t *menu, menu_row_fn_t row_fn, menu_row_t *rows, uint32_t rows_count);
/**
 * menu_update() for a menu with a row callback, once a frame: when the menu is enabled, calls the input handler (with
 * MENU_INPUT_ENABLED), then each entry's update function, then the row callback for the rows whose entry, text or lit
 * state differ from what they were last drawn with. A program that calls this and not menu_update() links no dbgio
 * for its menu.
 *
 * @param menu The menu, with menu_rows_set() done.
 *
 * ### Example
 * @code{.c}
 * extern menu_t menu; // the program's own, set up with menu_init and menu_rows_set
 * menu_rows_update(&menu);
 * @endcode
 */
void menu_rows_update(menu_t *menu);
/**
 * Has the next menu_rows_update() call the row callback for every row: after the program cleared the screen, or
 * changed something that a row draws and that isn't its entry's text.
 *
 * @param menu The menu.
 *
 * ### Example
 * @code{.c}
 * extern menu_t menu; // the program's own, set up with menu_init and menu_rows_set
 * menu_rows_redraw(&menu);
 * @endcode
 */
void menu_rows_redraw(menu_t *menu);
/**
 * An entry's text as the menu shows it: the program's, with MENU_TEXT and the entry's text set, or else its label.
 *
 * @param menu The menu.
 * @param menu_entry One of its entries.
 *
 * @return The text.
 *
 * ### Example
 * @code{.c}
 * extern menu_t menu; // the program's own, set up with menu_init
 * extern menu_entry_t my_entry; // the program's own
 * const char *text = menu_entry_text(&menu, &my_entry);
 * @endcode
 */
const char *menu_entry_text(const menu_t *menu, const menu_entry_t *menu_entry);
/**
 * Sets the entry the back button goes to.
 *
 * @param menu The menu.
 * @param cursor The entry's index, or MENU_BACK_NONE.
 *
 * ### Example
 * @code{.c}
 * extern menu_t menu; // the program's own, set up with menu_init
 * menu_back_set(&menu, 3);
 * @endcode
 */
void menu_back_set(menu_t *menu, menu_cursor_t cursor);
/**
 * Moves the cursor to the back button's entry. The library reads no pad: the program calls this on B, and
 * menu_action_call() after it if back is to choose the entry too.
 *
 * @param menu The menu.
 *
 * @return true when the menu is enabled and that entry is in the list and has a text; the cursor is then on it.
 *
 * ### Example
 * @code{.c}
 * extern menu_t menu; // the program's own, set up with menu_init and menu_back_set
 * if (menu_back_move(&menu)) {
 *         menu_action_call(&menu);
 * }
 * @endcode
 */
bool menu_back_move(menu_t *menu);

/** Private: the rows of a view, from entry first, with row lit_row lit. libmenu's own, for the scroll menu. */
void __menu_rows_draw(menu_t *menu, void *work, int32_t first, int32_t count, int32_t lit_row);

#endif /* _MENU_H_ */
