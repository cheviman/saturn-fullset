#ifndef _MENU_H_
#define _MENU_H_

/**
 * @file
 * @brief Declares a menu system with entries, cursor navigation, action/cycle callbacks, and input handling for
 * building interactive menus.
 */

#include <sys/cdefs.h>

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
};

static_assert(sizeof(struct menu_entry) == 64);

/** Bit mask covering all defined menu flags. */
#define MENU_MASK (0x0003)

/** Flags controlling a menu's state and input handling. */
typedef enum {
    /** No flags set. */
    MENU_NONE          = 0,
    /** Enables the menu. */
    MENU_ENABLED       = 1 << 0,
    /** Enables input for the menu. */
    MENU_INPUT_ENABLED = 1 << 1
} menu_flags_t;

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

#endif /* _MENU_H_ */
