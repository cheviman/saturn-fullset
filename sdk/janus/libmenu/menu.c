/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 *
 * Modified 29-12-2026 by Sebastian Toyos (#1166): rows drawn by the program, around the ends, back entry, texts by
 * pointer.
 */

#include <sys/cdefs.h>

#include <assert.h>
#include <stdlib.h>

#include <janus.h>

#include "menu.h"

/* FNV-1a, 32 bits (the constants are the algorithm's): tells a row's text from the one it was drawn with */
#define MENU_HASH_BASIS (2166136261UL)
#define MENU_HASH_PRIME (16777619UL)

static uint32_t
_menu_text_hash(const char *text)
{
    uint32_t hash = MENU_HASH_BASIS;

    for (; *text != '\0'; text++) {
        hash = (hash ^ (uint8_t)*text) * MENU_HASH_PRIME;
    }

    return hash;
}

const char *
menu_entry_text(const menu_t *menu, const menu_entry_t *menu_entry)
{
    if (((menu->flags & MENU_TEXT) == MENU_TEXT) && (menu_entry->text != NULL)) {
        return menu_entry->text;
    }

    return menu_entry->label;
}

static inline void __always_inline
_menu_cursor_clamp(menu_t *menu, int8_t direction)
{
    menu_cursor_t cursor = menu->_cursor + direction;

    const bool wrap = ((menu->flags & MENU_WRAP) == MENU_WRAP) && (menu->_entries_count > 0);
    bool clamped = false;

    if (cursor < 0) {
        cursor = wrap ? (menu->_entries_count - 1) : 0;
        clamped = !wrap;
    } else if (cursor >= menu->_entries_count) {
        cursor = wrap ? 0 : (menu->_entries_count - 1);
        clamped = !wrap;
    }

    if (!clamped && (*menu_entry_text(menu, &menu->entries[cursor]) == '\0')) {
        cursor = menu->_cursor;
    }

    menu->_cursor = cursor;
}

void
menu_init(menu_t *menu)
{
    menu->entries = NULL;
    menu->flags = MENU_NONE;
    menu->data = NULL;

    menu->_cursor = 0;
    menu->_entries_count = 0;
    menu->_input_fn = NULL;
    menu->_back = 0;
    menu->_row_fn = NULL;
    menu->_rows = NULL;
    menu->_rows_count = 0;
}

void
menu_input_set(menu_t *menu, menu_input_fn_t input_fn)
{
    menu->_input_fn = input_fn;
}

void
menu_entries_set(menu_t *menu, menu_entry_t *entries, uint32_t count)
{
    menu->entries = entries;

    if (menu->entries == NULL) {
        return;
    }

    menu->_entries_count = count;
}

void
menu_update(menu_t *menu)
{
    if ((menu->flags & MENU_ENABLED) != MENU_ENABLED) {
        return;
    }

    menu->current_entry = &menu->entries[menu->_cursor];

    for (menu_cursor_t cursor = 0; cursor < menu->_entries_count; cursor++) {
        menu_entry_t * const menu_entry = &menu->entries[cursor];

        const char cursor_buffer[2] = {
            (menu->_cursor == cursor) ? '' : ' ',
            '\0'
        };

        dbgio_puts(cursor_buffer);

        if (menu_entry->update_fn != NULL) {
            menu_entry->update_fn(menu, menu_entry);
        }

        dbgio_puts(menu_entry_text(menu, menu_entry));
        dbgio_puts("\n");
    }

    /* A menu drawn but not driven, one behind the menu that has the pad, takes no input (#768) */
    if (((menu->flags & MENU_INPUT_ENABLED) == MENU_INPUT_ENABLED) &&
        (menu->_input_fn != NULL)) {
        menu->_input_fn(menu);
    }
}

void
menu_rows_set(menu_t *menu, menu_row_fn_t row_fn, menu_row_t *rows, uint32_t rows_count)
{
    assert((row_fn != NULL) && (rows != NULL));

    menu->_row_fn = row_fn;
    menu->_rows = rows;
    menu->_rows_count = rows_count;

    menu_rows_redraw(menu);
}

void
menu_rows_redraw(menu_t *menu)
{
    for (uint32_t row = 0; row < menu->_rows_count; row++) {
        menu->_rows[row]._drawn = false;
    }
}

void
__menu_rows_draw(menu_t *menu, void *work, int32_t first, int32_t count, int32_t lit_row)
{
    assert(menu->_row_fn != NULL);

    for (int32_t row = 0; row < count; row++) {
        const int32_t index = first + row;

        menu_entry_t * const menu_entry = ((index >= 0) && (index < menu->_entries_count)) ?
            &menu->entries[index] : NULL;

        const bool lit = (menu_entry != NULL) && (row == lit_row);
        const uint32_t hash = (menu_entry != NULL) ?
            _menu_text_hash(menu_entry_text(menu, menu_entry)) : 0;

        menu_row_t * const state = &menu->_rows[row];

        if (state->_drawn && (state->_entry == menu_entry) && (state->_hash == hash) && (state->_lit == lit)) {
            continue;
        }

        state->_entry = menu_entry;
        state->_hash = hash;
        state->_lit = lit;
        state->_drawn = true;

        menu->_row_fn(work, row, menu_entry, lit);
    }
}

void
menu_rows_update(menu_t *menu)
{
    if ((menu->flags & MENU_ENABLED) != MENU_ENABLED) {
        return;
    }

    menu->current_entry = &menu->entries[menu->_cursor];

    /* The input before the drawing: what it moves or changes is on the screen this frame */
    if (((menu->flags & MENU_INPUT_ENABLED) == MENU_INPUT_ENABLED) &&
        (menu->_input_fn != NULL)) {
        menu->_input_fn(menu);
    }

    /* The input may have left this menu for another one */
    if ((menu->flags & MENU_ENABLED) != MENU_ENABLED) {
        return;
    }

    menu->current_entry = &menu->entries[menu->_cursor];

    /* Every entry's, in view or not: the cursor passes only onto an entry with a text, which its update writes */
    for (menu_cursor_t cursor = 0; cursor < menu->_entries_count; cursor++) {
        menu_entry_t * const menu_entry = &menu->entries[cursor];

        if (menu_entry->update_fn != NULL) {
            menu_entry->update_fn(menu, menu_entry);
        }
    }

    __menu_rows_draw(menu, menu, 0, menu->_rows_count, menu->_cursor);
}

void
menu_back_set(menu_t *menu, menu_cursor_t cursor)
{
    menu->_back = cursor + 1;
}

bool
menu_back_move(menu_t *menu)
{
    const menu_cursor_t cursor = menu->_back - 1;

    if (((menu->flags & MENU_ENABLED) != MENU_ENABLED) || (cursor < 0) || (cursor >= menu->_entries_count) ||
        (*menu_entry_text(menu, &menu->entries[cursor]) == '\0')) {
        return false;
    }

    menu->_cursor = cursor;

    return true;
}

menu_cursor_t
menu_cursor(menu_t *menu)
{
    return menu->_cursor;
}

void
menu_cursor_up_move(menu_t *menu)
{
    if ((menu->flags & MENU_ENABLED) != MENU_ENABLED) {
        return;
    }

    _menu_cursor_clamp(menu, -1);
}

void
menu_cursor_down_move(menu_t *menu)
{
    if ((menu->flags & MENU_ENABLED) != MENU_ENABLED) {
        return;
    }

    _menu_cursor_clamp(menu, 1);
}

void
menu_cycle_call(menu_t *menu, int32_t direction)
{
    if ((menu->flags & MENU_ENABLED) != MENU_ENABLED) {
        return;
    }

    menu_entry_t * const menu_entry = &menu->entries[menu->_cursor];
    menu_cycle_t cycle = menu_entry->cycle_fn;

    if (cycle != NULL) {
        cycle(menu, menu_entry, (direction < 0) ? -1 : 1);
    }
}

void
menu_action_call(menu_t *menu)
{
    if ((menu->flags & MENU_ENABLED) != MENU_ENABLED) {
        return;
    }

    menu_entry_t * const menu_entry = &menu->entries[menu->_cursor];
    menu_action_t action = menu_entry->action_fn;

    if (action != NULL) {
        action(menu, menu_entry);
    }
}
