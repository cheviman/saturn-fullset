#ifndef _SCROLL_MENU_H
#define _SCROLL_MENU_H

/**
 * @file
 * @brief Declares a scrollable menu type that wraps a menu with cursor navigation, entry management, and configurable
 * input and update callbacks.
 */

#include <stdint.h>
#include <stddef.h>

#include "menu.h"

/** A menu whose entries scroll within a fixed-height view. */
typedef struct scroll_menu scroll_menu_t;

/** A callback invoked with the scroll menu, used for input handling and per-frame updates. */
typedef void (*scroll_menu_fn_t)(scroll_menu_t *menu);

/** Bit mask covering all defined scroll menu flags. */
#define SCROLL_MENU_MASK (0x0003)

/** Flags controlling whether the scroll menu is active and whether it processes input. */
typedef enum {
        /** Scroll menu is disabled. */
        SCROLL_MENU_NONE          = 0,
        /** Scroll menu is enabled. */
        SCROLL_MENU_ENABLED       = 1 << 0,
        /** Scroll menu accepts input. */
        SCROLL_MENU_INPUT_ENABLED = 1 << 1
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
 * to NULL, flags to SCROLL_MENU_NONE; it then initializes the embedded menu, gives it _menu_input as its input handler
 * and points its data back at the scroll menu. _input_fn and _update_fn are left untouched.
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
 * Returns the local cursor position within the visible window.
 *
 * @param menu The scroll menu.
 *
 * @return The local cursor index (_y).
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
 * Invokes the action callback of the entry at the cursor position stored in _gp, if the menu is enabled and the entry
 * has an action.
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

#endif /* _SCROLL_MENU_H */
