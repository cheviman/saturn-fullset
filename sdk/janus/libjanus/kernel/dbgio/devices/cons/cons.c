/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <sys/cdefs.h>

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <gamemath/defs.h>

#include "cons-internal.h"

#include "vt_parse.inc"
#include "utf8.inc"

/* ASCII from the space to 0x7F, what the VT100 parser prints as it is in its "ground" state */
#define PRINTABLE_FIRST 0x20
#define PRINTABLE_COUNT 0x60

static void _action_character_print(char ch);
static void _action_escape_character_print(char ch);
static void _action_csi_dispatch_print(char ch, const uint8_t *params,
  uint32_t num_params);
static inline bool _cursor_column_exceeded(int16_t x) __always_inline;
static inline bool _cursor_row_exceeded(uint16_t y) __always_inline;
static inline void _cursor_column_advance(int16_t x) __always_inline;
static inline void _cursor_column_set(int16_t x) __always_inline;
static inline void _cursor_row_advance(uint16_t y) __always_inline;
static inline bool _cursor_row_cond_set(int16_t row) __always_inline __unused;
static inline void _cursor_row_set(int16_t y) __always_inline;

static void _vt_parser_callback(vt_parse_t *parser, vt_parse_action_t action,
  char ch);

typedef struct {
    uint16_t cols;
    uint16_t rows;

    struct {
        int16_t col;
        int16_t row;
    } cursor;

    cons_ops_t ops;

    vt_parse_t vt_parser;

    utf8_t utf8;
} cons_t;

static cons_t _cons;

void
__cons_init(const cons_ops_t *ops, uint16_t cols, uint16_t rows)
{
    assert(ops != NULL);

    _cons.ops.clear = ops->clear;
    _cons.ops.area_clear = ops->area_clear;
    _cons.ops.line_clear = ops->line_clear;
    /* "Erase in line" from a column other than 0 calls it (_action_csi_k).
     * libyaul never copied it, so \x1b[K past column 0 jumped to address 0
     * (#383) */
    _cons.ops.line_partial_clear = ops->line_partial_clear;
    _cons.ops.write = ops->write;

    assert(_cons.ops.clear != NULL);
    assert(_cons.ops.area_clear != NULL);
    assert(_cons.ops.line_clear != NULL);
    assert(_cons.ops.line_partial_clear != NULL);
    assert(_cons.ops.write != NULL);

    _cons.cols = 0;
    _cons.rows = 0;

    _cons.cursor.col = 0;
    _cons.cursor.row = 0;

    __cons_resize(cols, rows);

    ops->clear();

    _vt_parse_init(&_cons.vt_parser, _vt_parser_callback);

    _utf8_init(&_cons.utf8);
}

void
__cons_resize(uint16_t cols, uint16_t rows)
{
    assert((cols >= CONS_COLS_MIN) && (cols <= CONS_COLS_MAX));
    assert((rows >= CONS_ROWS_MIN) && (rows <= CONS_ROWS_MAX));

    _cons.cols = cols;
    _cons.rows = rows;

    _cons.cursor.col = clamp(_cons.cursor.col, 0, cols - 1);
    _cons.cursor.row = clamp(_cons.cursor.row, 0, rows - 1);
}

// The text comes in as UTF-8 (#38): every byte goes through utf8.inc's decoder, which hands ASCII to the
// VT100 parser and draws the rest. The parser no longer sees a byte from 0x80: in UTF-8 those are parts
// of characters, so its 8-bit C1 controls (0x80-0x9F) are not taken; ESC's 7-bit forms are.
//ok, 24-11-2026
static void
_utf8_ascii(uint8_t ch)
{
    _vt_char_parse(&_cons.vt_parser, (char)ch);
}

static void
_utf8_glyph(uint8_t glyph)
{
    _action_character_print((char)glyph);
}

// A printable character (0x20 to 0x7F) outside a UTF-8 sequence and an escape sequence is drawn at once (#942).
// The two machines draw it too: _vt_parse_state_table has nothing for it in "anywhere" and PRINT, with no change of
// state, in "ground". They are most of what a program prints, and going through both took 100 of a character's cycles.
static inline void __always_inline
_byte_put(uint8_t byte)
{
    if (((uint8_t)(byte - PRINTABLE_FIRST) < PRINTABLE_COUNT) && (_cons.utf8.cont_left == 0) &&
        (_cons.vt_parser.state == VT_PARSE_STATE_GROUND)) {
        _action_character_print((char)byte);
        return;
    }

    _utf8_byte(&_cons.utf8, byte, _utf8_ascii, _utf8_glyph);
}

void
__cons_putc(char ch)
{
    _byte_put((uint8_t)ch);
}

void
__cons_puts(const char *buffer)
{
    assert(buffer != NULL);

    for (const char *p = buffer; *p != '\0'; p++) {
        _byte_put((uint8_t)*p);
    }
}

void
__cons_write(const char *buffer, size_t len)
{
    for (uint32_t i = 0; i < len; i++) {
        _byte_put((uint8_t)buffer[i]);
    }
}

// A flush draws what a sequence still holds: a program that ends its text on a lead byte ("\xC3", code
// page 437's ├) sees it, as it would any byte that is not UTF-8. A character split across a flush is drawn
// as its bytes.
//ok, 24-11-2026
void
__cons_flush(void)
{
    _utf8_held_draw(&_cons.utf8, _utf8_glyph);
}

static void
_vt_parser_callback(vt_parse_t *parser, vt_parse_action_t action, char ch)
{
    switch (action) {
    case VT_PARSE_ACTION_PRINT:
    case VT_PARSE_ACTION_IGNORE:
    case VT_PARSE_ACTION_INVALID:
        _action_character_print(ch);
        break;
    case VT_PARSE_ACTION_EXECUTE:
        _action_escape_character_print(ch);
        break;
    case VT_PARSE_ACTION_CSI_DISPATCH:
        _action_csi_dispatch_print(ch, &parser->params[0],
          parser->num_params);
        break;
    default:
        break;
    }
}

/*
 * Return true if the current cursor position plus an X amount of columns is out
 * of bounds.
 */
static inline bool __always_inline
_cursor_column_exceeded(int16_t x)
{
    const int16_t col = _cons.cursor.col + x;

    return (col < 0) || (col >= _cons.cols);
}

/*
 * Return true if the current cursor position plus an Y amount of rows is out of
 * bounds.
 */
static inline bool __always_inline
_cursor_row_exceeded(uint16_t y)
{
    const int16_t row = _cons.cursor.row + y;

    return (row < 0) || (row >= _cons.rows);
}

/*
 * Advance the cursor an Y amount of rows.
 */
static inline void __always_inline
_cursor_row_advance(uint16_t y)
{
    _cons.cursor.row += y;
}

/*
 * Set the cursor an Y amount of rows.
 */
static inline void __always_inline
_cursor_row_set(int16_t y)
{
    _cons.cursor.row = y;
}

/*
 * Set the cursor to ROW and return TRUE iff the ROW has not been exceeded.
 */
static inline bool __always_inline
_cursor_row_cond_set(int16_t row)
{
    if ((row >= 0) && (row <= _cons.rows)) {
        _cons.cursor.row = row;
        return true;
    }

    return false;
}

/*
 * Advance the cursor an X amount of columns.
 */
static inline void __always_inline
_cursor_column_advance(int16_t x)
{
    _cons.cursor.col += x;
}

/*
 * Set the cursor an X amount of columns iff it does not exceed _cons.cols.
 */
static inline void __always_inline
_cursor_column_set(int16_t x)
{
    _cons.cursor.col = x;
}

static void
_action_character_print(char ch)
{
    if (_cursor_column_exceeded(0)) {
        _cursor_column_set(0);
        _cursor_row_advance(1);
    }

    if (_cursor_row_exceeded(0)) {
        return;
    }

    _cons.ops.write(_cons.cursor.col, _cons.cursor.row, ch);

    _cursor_column_advance(1);
}

static void
_action_escape_character_print(char ch)
{
    int16_t tab;

    switch (ch) {
    case '\0':
    case '\a':
    case '\f':
        break;
    case '\b':
        if (!_cursor_column_exceeded(-1)) {
            _cursor_column_advance(-1);
        }
        break;
    case '\n':
        _cursor_column_set(0);
        _cursor_row_advance(1);
        break;
    case '\r':
        _cursor_column_set(0);
        break;
    case '\t':
        tab = CONS_TAB_WIDTH;

        if (_cursor_column_exceeded(CONS_TAB_WIDTH)) {
            if ((tab = (_cons.cols - _cons.cursor.col - 1)) < 0) {
                break;
            }
        }

        _cursor_column_advance(tab);
        break;
    case '\v':
        _cursor_row_advance(1);
        break;
    default:
        _action_character_print(ch);
        break;
    }
}

static void
_action_csi_a(const uint8_t *params, const uint8_t num_params)
{
    /* A parameter value of zero or one moves the active
     * position one line upward */
    if (num_params == 0) {
        return;
    }

    int16_t row;
    row = (params[0] == 0) ? 1 : params[0];

    if (_cursor_row_exceeded(-row)) {
        row = _cons.cursor.row;
    }

    _cursor_row_advance(-row);
}


static void
_action_csi_b(const uint8_t *params, const uint8_t num_params)
{
    /* A parameter value of zero or one moves the active position one line
     * downward */
    if (num_params == 0) {
        return;
    }

    int16_t row;
    row = (params[0] == 0) ? 1 : params[0];

    if (_cursor_row_exceeded(row)) {
        row = _cons.rows - _cons.cursor.row - 1;
    }

    _cursor_row_advance(row);
}

static void
_action_csi_c(const uint8_t *params, const uint8_t num_params)
{
    /* A parameter value of zero or one moves the active position one
     * position to the right. A parameter value of n moves the active
     * position n positions to the right */

    if (num_params == 0) {
        return;
    }

    int16_t col;
    col = (params[0] == 0) ? 1 : params[0];

    if (_cursor_column_exceeded(col)) {
        col = _cons.cols - _cons.cursor.col - 1;
    }

    _cursor_column_advance(col);
}

static void
_action_csi_d(const uint8_t *params, const uint8_t num_params)
{
    /* A parameter value of zero or one moves the active position one
     * position to the left. A parameter value of n moves the active
     * position n positions to the left */

    if (num_params == 0) {
        return;
    }

    int16_t col;
    col = (params[0] == 0) ? 1 : params[0];

    if (_cursor_column_exceeded(-col)) {
        col = _cons.cursor.col;
    }

    _cursor_column_advance(-col);
}

static void
_action_csi_h(const uint8_t *params, const uint8_t num_params)
{
    /* Both parameters are absolute: [0.._cons.cols] and [0.._cons.rows].
     * However, relative to the user, the values range from (0.._cons.cols]
     * and (0.._cons.rows]. */

    /* This sequence has two parameter values, the first specifying the line
     * position and the second specifying the column position */
    if (num_params == 0) {
        _cursor_column_set(0);
        _cursor_row_set(0);

        return;
    }

    if (((num_params & 1) != 0) || (num_params > 2)) {
        return;
    }

    int16_t col;
    col = ((params[1] - 1) < 0) ? 0 : params[1] - 1;
    int16_t row;
    row = ((params[0] - 1) < 0) ? 0 : params[0] - 1;

    /* Don't bother clamping */
    _cursor_column_set(col);
    _cursor_row_set(row);
}

static void
_action_csi_j(const uint8_t *params, const uint8_t num_params)
{
    int16_t col;
    col = _cons.cursor.col;
    int16_t row;
    row = _cons.cursor.row;

    uint8_t number;
    number = (num_params > 0) ? params[0] : 0;

    switch (number) {
    case 0:
        /* Erase from the active position to the end of the screen,
         * inclusive (default). */

        /* If the cursor is at the top left, just clear the entire
         * screen */
        if ((col == 0) && (row == 0)) {
            _cons.ops.clear();
            break;
        }

        /* If the column or row difference is zero, don't erase */
        if (((_cons.cols - col) <= 0) ||
          ((_cons.rows - row) <= 0)) {
            break;
        }

        _cons.ops.area_clear(col, _cons.cols, row, _cons.rows);
        break;
    case 1:
        /* Erase from start of the screen to the active position,
         * inclusive. */
        if ((col == 0) || (row == 0)) {
            break;
        }

        if (_cursor_column_exceeded(0)) {
            col = _cons.cols;
        }

        if (_cursor_row_exceeded(0)) {
            row = _cons.rows;
        }

        _cons.ops.area_clear(0, col, 0, row);
        break;
    case 2:
        /* Erase all of the display -- all lines are erased, changed to
         * single-width, and the cursor does not move. */
        _cons.ops.clear();
        break;
    default:
        break;
    }
}

static void
_action_csi_k(const uint8_t *params, const uint8_t num_params)
{
    if (_cursor_row_exceeded(0)) {
        return;
    }

    uint8_t number;
    number = (num_params > 0) ? params[0] : 0;

    int16_t col;
    col = _cons.cursor.col;
    int16_t row;
    row = _cons.cursor.row;

    switch (number) {
    case 0:
        /* Erase from the active position to the end of the line,
         * inclusive (default) */

        /* If the column is zero, or exceeded screen, don't erase */
        if ((_cons.cols - col) <= 0) {
            break;
        }

        if (col == 0) {
            _cons.ops.line_clear(row);
        } else {
            _cons.ops.line_partial_clear(col, _cons.cols, row);
        }
        break;
    case 1:
        /* Erase from the start of the line to the active position,
         * inclusive: ECMA-48 (5th edition, 8.3.41, EL) puts "the character
         * positions from the beginning of the line up to and including the
         * active presentation position" into the erased state. libyaul erased
         * up to the cell before the cursor, and nothing in column 0 (#383) */
        col = (_cursor_column_exceeded(0)) ? _cons.cols : (col + 1);

        _cons.ops.line_partial_clear(0, col, row);
        break;
    case 2:
        /* Erase all of the line, inclusive */
        _cons.ops.line_clear(row);
        break;
    default:
        break;
    }
}

static void
_action_csi_dispatch_print(char ch, const uint8_t *params, uint32_t num_params)
{
    switch (ch) {
    case 'A':
        /* ESC [ Pn A */
        _action_csi_a(params, num_params);
        break;
    case 'B':
        /* ESC [ Pn B */
        _action_csi_b(params, num_params);
        break;
    case 'C':
        /* ESC [ Pn C */
        _action_csi_c(params, num_params);
        break;
    case 'D':
        /* ESC [ Pn D */
        _action_csi_d(params, num_params);
        break;
    case 'H':
        /* ESC [ Pn ; Pn H */
        _action_csi_h(params, num_params);
        break;
    case 'J':
        /* ESC [ Ps J */
        _action_csi_j(params, num_params);
        break;
    case 'K':
        /* ESC [ Ps K */
        _action_csi_k(params, num_params);
        break;
    case 'm':
        /* ESC [ Ps ; . . . ; Ps m */
        break;
    }
}
