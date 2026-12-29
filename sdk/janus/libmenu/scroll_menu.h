#ifndef _SCROLL_MENU_H
#define _SCROLL_MENU_H

/**
 * @file
 * @brief Declares a scrollable menu type that wraps a menu with cursor navigation, entry management, and configurable
 * input and update callbacks.
 *
 * The entries are the whole list (scroll_menu_entries_set()'s count above bottom_index), or, for a list made as it is
 * read, a window of view_height entries that the program fills from scroll_menu_local_cursor() on. SCROLL_MENU_WRAP,
 * SCROLL_MENU_CENTER and the back entry need the whole list.
 *
 * Modified 29-12-2026 by Sebastian Toyos (#1166).
 */

#include <stdint.h>
#include <stddef.h>

#include "menu.h"

/** A menu whose entries scroll within a fixed-height view. */
typedef struct scroll_menu scroll_menu_t;

/** A callback invoked with the scroll menu, used for input handling and per-frame updates. */
typedef void (*scroll_menu_fn_t)(scroll_menu_t *menu);

/** Bit mask covering all defined scroll menu flags. */
#define SCROLL_MENU_MASK (0x001F)

/** Flags controlling whether the scroll menu is active and whether it processes input. */
typedef enum {
        /** Scroll menu is disabled. */
        SCROLL_MENU_NONE          = 0,
        /** Scroll menu is enabled. */
        SCROLL_MENU_ENABLED       = 1 << 0,
        /** Scroll menu accepts input. */
        SCROLL_MENU_INPUT_ENABLED = 1 << 1,
        /** As MENU_WRAP: the cursor goes around the ends, and the view with it. */
        SCROLL_MENU_WRAP          = 1 << 2,
        /** As MENU_TEXT: an entry with a text of the program's shows it. */
        SCROLL_MENU_TEXT          = 1 << 3,
        /** The cursor stays in the middle of the view while there are entries on both sides of it (with an even
         * view_height, the upper of the two middle rows). Without it the view moves when the cursor reaches an edge. */
        SCROLL_MENU_CENTER        = 1 << 4
} scroll_menu_flags_t;

/**
 * A scroll menu's state: the entry array, the flags, an application data pointer, an embedded menu_t, the input and
 * update callbacks, the cursor fields _y and _gp, and view_height, top_index and bottom_index, which the program sets
 * to the size of its view and of its list.
 */
struct scroll_menu {
        /** The entries the view shows at once. The program sets it; the cursor moves read it. */
        menu_cursor_t view_height;
        /** The view's lowest first entry. The program sets it; the cursor moves read it. */
        menu_cursor_t top_index;
        /** The list's last entry, its count less 1. The program sets it; the cursor moves read it. */
        menu_cursor_t bottom_index;

        /** Array of menu entries. */
        menu_entry_t *entries;
        /** Scroll menu flags controlling enabled state and input handling. */
        scroll_menu_flags_t flags;
        /** Application-defined data pointer. */
        void *data;

        /** Private */
        menu_t _menu;
        /** Callback invoked when the menu processes input. */
        scroll_menu_fn_t _input_fn;
        /** Callback invoked each frame before the underlying menu updates. */
        scroll_menu_fn_t _update_fn;
        /**
         * The cursor field scroll_menu_local_cursor returns and scroll_menu_cursor adds to _gp; scroll_menu_init sets
         * it to 0.
         */
        menu_cursor_t _y;
        /** Cursor index used to look up the entry for action calls. */
        menu_cursor_t _gp;
};

/**
 * Puts a scroll menu into its empty state: view_height, top_index, bottom_index, _y and _gp set to 0, entries and data
 * to NULL, _input_fn and _update_fn to NULL, flags to SCROLL_MENU_NONE; it then initializes the embedded menu, gives it
 * _menu_input as its input handler and points its data back at the scroll menu.
 *
 * @param menu The scroll menu to initialize.
 *
 * ### Example
 * @code{.c}
 * static scroll_menu_t my_menu;
 * scroll_menu_init(&my_menu);
 * @endcode
 */
void scroll_menu_init(scroll_menu_t *menu);

/**
 * Sets the entry array and count for the scroll menu.
 *
 * @param menu The scroll menu.
 * @param menu_entry Pointer to the first entry in the array.
 * @param count Number of entries.
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own, set up with scroll_menu_init
 * extern menu_entry_t my_entries[10]; // the program's own
 * scroll_menu_entries_set(&my_menu, my_entries, 10);
 * @endcode
 */
void scroll_menu_entries_set(scroll_menu_t *menu, menu_entry_t *menu_entry, uint32_t count);

/**
 * Stores the callback the scroll menu keeps for input.
 *
 * @param menu The scroll menu.
 * @param input_fn The callback, stored in _input_fn; an assert stops a NULL one.
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own, set up with scroll_menu_init
 * extern void handle_input(scroll_menu_t *menu); // the program's own
 * scroll_menu_input_set(&my_menu, handle_input);
 * @endcode
 */
void scroll_menu_input_set(scroll_menu_t *menu, scroll_menu_fn_t input_fn);
/**
 * Stores the callback that scroll_menu_update calls before it runs menu_update.
 *
 * @param menu The scroll menu.
 * @param update_fn The callback, stored in _update_fn; scroll_menu_update calls it before menu_update when it is not
 * NULL.
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own, set up with scroll_menu_init
 * extern void handle_update(scroll_menu_t *menu); // the program's own
 * scroll_menu_update_set(&my_menu, handle_update);
 * @endcode
 */
void scroll_menu_update_set(scroll_menu_t *menu, scroll_menu_fn_t update_fn);

/**
 * Returns the view's first entry: the one its top row shows.
 *
 * @param menu The scroll menu.
 *
 * @return The first entry in view (_y).
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own, set up with scroll_menu_init
 * menu_cursor_t local = scroll_menu_local_cursor(&my_menu);
 * @endcode
 */
menu_cursor_t scroll_menu_local_cursor(scroll_menu_t *menu);
/**
 * Returns the global cursor index across all entries.
 *
 * @param menu The scroll menu.
 *
 * @return The global cursor index (_gp + _y).
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own, set up with scroll_menu_init
 * menu_cursor_t global = scroll_menu_cursor(&my_menu);
 * @endcode
 */
menu_cursor_t scroll_menu_cursor(scroll_menu_t *menu);
/**
 * Moves the cursor down and scrolls the view if needed.
 *
 * @param menu The scroll menu.
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own, set up with scroll_menu_init
 * scroll_menu_cursor_down(&my_menu);
 * @endcode
 */
void scroll_menu_cursor_down(scroll_menu_t *menu);
/**
 * Moves the cursor up and scrolls the view if needed.
 *
 * @param menu The scroll menu.
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own, set up with scroll_menu_init
 * scroll_menu_cursor_up(&my_menu);
 * @endcode
 */
void scroll_menu_cursor_up(scroll_menu_t *menu);
/**
 * Invokes the action callback of the entry the cursor is on, the one that the menu shows lit, if the menu is enabled and
 * the entry has an action.
 *
 * @param menu The scroll menu.
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own, set up with scroll_menu_init
 * scroll_menu_action_call(&my_menu);
 * @endcode
 */
void scroll_menu_action_call(scroll_menu_t *menu);

/**
 * Calls the update callback if set, synchronizes flags from the scroll menu to the underlying menu, and updates the
 * menu.
 *
 * @param menu The scroll menu.
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own, set up with scroll_menu_init
 * scroll_menu_update(&my_menu);
 * @endcode
 */
void scroll_menu_update(scroll_menu_t *menu);

/**
 * As menu_rows_set(), for a scroll menu: the callback's work is the scroll_menu_t, and its rows are those of the view.
 *
 * @param menu The scroll menu.
 * @param row_fn Draws one row.
 * @param rows The program's, one a row of the view.
 * @param rows_count How many, view_height or more.
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own, set up with scroll_menu_init
 * extern void my_row(void *work, menu_cursor_t row, menu_entry_t *entry, bool lit); // the program's own
 * static menu_row_t rows[9];
 * scroll_menu_rows_set(&my_menu, my_row, rows, 9);
 * @endcode
 */
void scroll_menu_rows_set(scroll_menu_t *menu, menu_row_fn_t row_fn, menu_row_t *rows, uint32_t rows_count);
/**
 * scroll_menu_update() for a scroll menu with a row callback, once a frame: when the menu is enabled, calls the input
 * callback (with SCROLL_MENU_INPUT_ENABLED), then the update callback, then each entry's update function, then the row
 * callback for the view's rows that changed. A program that calls this and not scroll_menu_update() links no dbgio for
 * its menu.
 *
 * @param menu The scroll menu, with scroll_menu_rows_set() done.
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own, set up with scroll_menu_init and scroll_menu_rows_set
 * scroll_menu_rows_update(&my_menu);
 * @endcode
 */
void scroll_menu_rows_update(scroll_menu_t *menu);
/**
 * As menu_rows_redraw(): every row is drawn by the next scroll_menu_rows_update().
 *
 * @param menu The scroll menu.
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own
 * scroll_menu_rows_redraw(&my_menu);
 * @endcode
 */
void scroll_menu_rows_redraw(scroll_menu_t *menu);
/**
 * As menu_entry_text(), for a scroll menu: the text of one of its entries as the menu shows it.
 *
 * @param menu The scroll menu.
 * @param menu_entry One of its entries.
 *
 * @return The program's text, with SCROLL_MENU_TEXT and the entry's text set, or else its label.
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own
 * extern menu_entry_t my_entry; // the program's own
 * const char *text = scroll_menu_entry_text(&my_menu, &my_entry);
 * @endcode
 */
const char *scroll_menu_entry_text(const scroll_menu_t *menu, const menu_entry_t *menu_entry);
/**
 * As menu_back_set(): the entry the back button goes to, by its index in the list.
 *
 * @param menu The scroll menu.
 * @param cursor The entry's index, or MENU_BACK_NONE.
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own, set up with scroll_menu_init
 * scroll_menu_back_set(&my_menu, 0);
 * @endcode
 */
void scroll_menu_back_set(scroll_menu_t *menu, menu_cursor_t cursor);
/**
 * As menu_back_move(), and the view goes with the cursor.
 *
 * @param menu The scroll menu, holding the whole list.
 *
 * @return true when the cursor is on the back button's entry.
 *
 * ### Example
 * @code{.c}
 * extern scroll_menu_t my_menu; // the program's own, set up with scroll_menu_back_set
 * if (scroll_menu_back_move(&my_menu)) {
 *         scroll_menu_action_call(&my_menu);
 * }
 * @endcode
 */
bool scroll_menu_back_move(scroll_menu_t *menu);

#endif /* _SCROLL_MENU_H */
