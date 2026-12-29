/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 *
 * Modified 29-12-2026 by Sebastian Toyos (#1166): the view derived from the cursor when the entries are the whole
 * list, around the ends, the cursor in the middle, rows drawn by the program; the action is the lit entry's.
 */

#include <assert.h>
#include <stdlib.h>

#include <gamemath/defs.h>

#include "scroll_menu.h"

static void _move(scroll_menu_t *menu, int8_t direction);
static void _scroll(scroll_menu_t *menu, int8_t direction);
static void _view(scroll_menu_t *menu);
static bool _whole_list(const scroll_menu_t *menu);
static void _flags_sync(scroll_menu_t *menu);

static void _menu_input(menu_t *menu);

void
scroll_menu_init(scroll_menu_t *scroll_menu)
{
        scroll_menu->view_height = 0;
        scroll_menu->top_index = 0;
        scroll_menu->bottom_index = 0;

        scroll_menu->entries = NULL;
        scroll_menu->flags = SCROLL_MENU_NONE;
        scroll_menu->data = NULL;

        scroll_menu->_y = 0;
        scroll_menu->_gp = 0;
        scroll_menu->_input_fn = NULL;
        scroll_menu->_update_fn = NULL;

        menu_t *menu;
        menu = &scroll_menu->_menu;

        menu_init(menu);
        menu_input_set(menu, _menu_input);

        menu->data = scroll_menu;
}

void
scroll_menu_input_set(scroll_menu_t *menu, scroll_menu_fn_t input_fn)
{
        menu->_input_fn = input_fn;

        assert(menu->_input_fn != NULL);
}

void
scroll_menu_update_set(scroll_menu_t *menu, scroll_menu_fn_t update_fn)
{
        menu->_update_fn = update_fn;
}

void
scroll_menu_entries_set(scroll_menu_t *scroll_menu, menu_entry_t *entries,
    uint32_t count)
{
        scroll_menu->entries = entries;

        menu_t * const menu = &scroll_menu->_menu;

        menu_entries_set(menu, entries, count);
}

menu_cursor_t
scroll_menu_local_cursor(scroll_menu_t *menu)
{
        return menu->_y;
}

menu_cursor_t
scroll_menu_cursor(scroll_menu_t *menu)
{
        return menu->_gp + menu->_y;
}

void
scroll_menu_cursor_up(scroll_menu_t *menu)
{
        _move(menu, -1);
}

void
scroll_menu_cursor_down(scroll_menu_t *menu)
{
        _move(menu, 1);
}

void
scroll_menu_action_call(scroll_menu_t *menu)
{
        if ((menu->flags & SCROLL_MENU_ENABLED) != SCROLL_MENU_ENABLED) {
                return;
        }

        /* The entry with the cursor mark, in both ways of holding entries: in a window of the list its row, in the
         * whole list its index. It was _gp, the row, which in a whole list is another entry once the view has moved */
        const menu_cursor_t cursor = min(menu->_menu._cursor, menu->bottom_index);

        menu_entry_t *menu_entry = &menu->entries[cursor];
        menu_action_t action = menu_entry->action_fn;

        if (action != NULL) {
                action(menu, menu_entry);
        }
}

void
scroll_menu_update(scroll_menu_t *scroll_menu)
{
        if (scroll_menu->_update_fn != NULL) {
                scroll_menu->_update_fn(scroll_menu);
        }

        menu_t *menu;
        menu = &scroll_menu->_menu;

        _flags_sync(scroll_menu);

        menu_update(menu);
}

void
scroll_menu_rows_set(scroll_menu_t *scroll_menu, menu_row_fn_t row_fn, menu_row_t *rows, uint32_t rows_count)
{
        menu_rows_set(&scroll_menu->_menu, row_fn, rows, rows_count);
}

void
scroll_menu_rows_redraw(scroll_menu_t *scroll_menu)
{
        menu_rows_redraw(&scroll_menu->_menu);
}

void
scroll_menu_rows_update(scroll_menu_t *scroll_menu)
{
        if ((scroll_menu->flags & SCROLL_MENU_ENABLED) != SCROLL_MENU_ENABLED) {
                return;
        }

        menu_t * const menu = &scroll_menu->_menu;

        _flags_sync(scroll_menu);

        if (((scroll_menu->flags & SCROLL_MENU_INPUT_ENABLED) == SCROLL_MENU_INPUT_ENABLED) &&
            (scroll_menu->_input_fn != NULL)) {
                scroll_menu->_input_fn(scroll_menu);
        }

        /* The input may have left this menu for another one */
        if ((scroll_menu->flags & SCROLL_MENU_ENABLED) != SCROLL_MENU_ENABLED) {
                return;
        }

        /* After the input: a window of the list is filled from where the view is now */
        if (scroll_menu->_update_fn != NULL) {
                scroll_menu->_update_fn(scroll_menu);
        }

        _flags_sync(scroll_menu);

        for (menu_cursor_t cursor = 0; cursor < menu->_entries_count; cursor++) {
                menu_entry_t * const menu_entry = &menu->entries[cursor];

                if (menu_entry->update_fn != NULL) {
                        menu_entry->update_fn(menu, menu_entry);
                }
        }

        menu->current_entry = &menu->entries[menu->_cursor];

        const bool whole_list = _whole_list(scroll_menu);

        if (whole_list) {
                _view(scroll_menu);
        }

        const int32_t count = min(scroll_menu->view_height, (menu_cursor_t)menu->_rows_count);

        __menu_rows_draw(menu, scroll_menu, whole_list ? scroll_menu->_y : 0, count,
            whole_list ? scroll_menu->_gp : menu->_cursor);
}

const char *
scroll_menu_entry_text(const scroll_menu_t *scroll_menu, const menu_entry_t *menu_entry)
{
        /* The flag of the scroll menu's own, which the menu under it gets at the next update or move */
        if (((scroll_menu->flags & SCROLL_MENU_TEXT) == SCROLL_MENU_TEXT) && (menu_entry->text != NULL)) {
                return menu_entry->text;
        }

        return menu_entry->label;
}

void
scroll_menu_back_set(scroll_menu_t *scroll_menu, menu_cursor_t cursor)
{
        menu_back_set(&scroll_menu->_menu, cursor);
}

bool
scroll_menu_back_move(scroll_menu_t *scroll_menu)
{
        if (!_whole_list(scroll_menu)) {
                return false;
        }

        _flags_sync(scroll_menu);

        if (!menu_back_move(&scroll_menu->_menu)) {
                return false;
        }

        _view(scroll_menu);

        return true;
}

/* Whether the entries are the whole list, and not a window of it that the program fills */
static bool
_whole_list(const scroll_menu_t *menu)
{
        return menu->_menu._entries_count > menu->bottom_index;
}

/* The scroll menu's flags to the menu under it, before anything reads them: a cursor moved before the first update
 * moved the view and not the cursor */
static void
_flags_sync(scroll_menu_t *menu)
{
        menu->_menu.flags &= ~MENU_MASK;
        menu->_menu.flags |= menu->flags & MENU_MASK;

        /* Around the ends of a window would be around the ends of the view */
        if (!_whole_list(menu)) {
                menu->_menu.flags &= ~MENU_WRAP;
        }
}

static void
_move(scroll_menu_t *menu, int8_t direction)
{
        _flags_sync(menu);

        if (direction < 0) {
                menu_cursor_up_move(&menu->_menu);
        } else {
                menu_cursor_down_move(&menu->_menu);
        }

        if (!_whole_list(menu)) {
                _scroll(menu, direction);
        } else if ((menu->flags & SCROLL_MENU_ENABLED) == SCROLL_MENU_ENABLED) {
                _view(menu);
        }
}

/* The view and the cursor's row from the cursor's index, with the whole list: the two can't part, as they did when the
 * cursor stopped at an entry with no text and the view moved on */
static void
_view(scroll_menu_t *menu)
{
        menu_t * const under = &menu->_menu;

        const menu_cursor_t height = max(menu->view_height, 1);
        const menu_cursor_t first_min = menu->top_index;
        const menu_cursor_t first_max = max((menu_cursor_t)(menu->bottom_index - height + 1), first_min);

        under->_cursor = max(under->_cursor, first_min);

        const menu_cursor_t cursor = under->_cursor;
        menu_cursor_t first = menu->_y;

        if ((menu->flags & SCROLL_MENU_CENTER) == SCROLL_MENU_CENTER) {
                first = cursor - ((height - 1) / 2);
        } else if (cursor < first) {
                first = cursor;
        } else if (cursor >= (first + height)) {
                first = cursor - height + 1;
        }

        menu->_y = clamp(first, first_min, first_max);
        /* Entries past bottom_index aren't of the list: its cursor doesn't count them */
        menu->_gp = min(cursor, menu->bottom_index) - menu->_y;
}

static void
_scroll(scroll_menu_t *menu, int8_t direction)
{
        menu->_gp += direction;

        const menu_cursor_t height_index = menu->view_height - 1;

        if (menu->_gp < 0) {
                menu->_gp = 0;
                menu->_y += direction;
        } else {
                if (menu->view_height > menu->bottom_index) {
                        menu->_gp = min(menu->_gp, menu->bottom_index);
                } else {
                        if (menu->_gp > height_index) {
                                menu->_gp = height_index;
                                menu->_y += direction;
                        }
                }
        }

        const menu_cursor_t y_min = menu->top_index;
        menu_cursor_t y_max;

        if (menu->view_height > menu->bottom_index) {
                y_max = menu->bottom_index;
        } else {
                y_max = menu->bottom_index - height_index;
        }

        menu->_y = clamp(menu->_y, y_min, y_max);
}

static void
_menu_input(menu_t *menu)
{
        scroll_menu_t *scroll_menu;
        scroll_menu = menu->data;

        if (scroll_menu->_input_fn != NULL) {
                scroll_menu->_input_fn(scroll_menu);
        }
}
