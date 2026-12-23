/**
 *    Name:         pattern_name-internal.h
 *    Description:  A pattern name from what a plane fixes, worked out once (#944): the pattern name rules of
 *                  pattern_name_word, inline, so the scroll planes' streaming pays no call and repeats no test per
 *                  tile. pattern_name_word is these two, so the rules are written once. Not installed.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2); each names its page, table or figure.
 */

#ifndef _LAYER2D_PATTERN_NAME_INTERNAL_H_
#define _LAYER2D_PATTERN_NAME_INTERNAL_H_

#include "pattern_name.h"

// Two-word pattern name data (Figure 4.9, p. 69): vertical flip bit 31, horizontal 30, special priority 29,
// special colour calculation 28, palette number bits 22-16, character number bits 14-0.
#define _PN2_FLIP_V		31
#define _PN2_FLIP_H		30
#define _PN2_PR			29
#define _PN2_CC			28
#define _PN2_PALETTE		16
// One-word pattern name data, supplement mode 0 (Table 4.6, p. 70; Figure 4.10 (1), (3), (5), (7), pp. 71-73):
// palette bits 15-12 (bits 3-0 of the number at 16 colours, bits 6-4 otherwise, in 14-12), vertical flip 11,
// horizontal 10, character number bits 9-0 (bits 9-0 of the number for 1x1 cells, bits 11-2 for 2x2).
#define _PN1_PALETTE		12
#define _PN1_FLIP_H		10
#define _PN1_CHAR_MASK		0x3FFU
// A map entry's flags (scroll_plane.h) as the two-word name's bits: PLANE_FLIP_H 01H, _FLIP_V 02H, the special
// priority 04H and colour calculation 08H.
#define _PN2_FLAGS(f)		((((f) & PLANE_FLIP_H) ? (1U << _PN2_FLIP_H) : 0U) |                          \
	(((f) & PLANE_FLIP_V) ? (1U << _PN2_FLIP_V) : 0U) |                                                    \
	(((f) & PLANE_SPECIAL_PRIORITY) ? (1U << _PN2_PR) : 0U) |                                              \
	(((f) & PLANE_SPECIAL_COLOR) ? (1U << _PN2_CC) : 0U))
// The entry's flag bits the names take.
#define _CELL_FLAGS_MASK	0x0FU
#define _CELL_FLIPS_MASK	0x03U
// Where a map entry holds its palette (bits 23-16) and flags (31-24, scroll_plane.h PLANE_CELL).
#define _CELL_PALETTE		16
#define _CELL_FLAGS		24

static const uint32_t _PN2_FLAG_BITS[_CELL_FLAGS_MASK + 1] = {
	_PN2_FLAGS(0x0), _PN2_FLAGS(0x1), _PN2_FLAGS(0x2), _PN2_FLAGS(0x3),
	_PN2_FLAGS(0x4), _PN2_FLAGS(0x5), _PN2_FLAGS(0x6), _PN2_FLAGS(0x7),
	_PN2_FLAGS(0x8), _PN2_FLAGS(0x9), _PN2_FLAGS(0xA), _PN2_FLAGS(0xB),
	_PN2_FLAGS(0xC), _PN2_FLAGS(0xD), _PN2_FLAGS(0xE), _PN2_FLAGS(0xF)
};

// What a plane fixes in its names.
typedef struct pattern_name_fixed {
	// The first tile's character number and the step between tiles (15 bits, Figure 4.9).
	uint16_t first_char;
	uint16_t tile_chars;
	// The bits of the entry's palette byte the two-word name takes, and what they are times in it: palette i at
	// 16 colours, i << 4 at 256, none otherwise (pattern_name_palette_number).
	uint32_t palette2_mask;
	uint32_t palette2_scale;
	// The bits of the entry's palette byte the one-word name's bits 15-12 take.
	uint32_t palette1_mask;
	bool big;
} pattern_name_fixed_t;

static inline pattern_name_fixed_t __always_inline
pattern_name_fix(plane_banks_colours_t colours, bool big, uint32_t first_char, uint32_t tile_chars)
{
	pattern_name_fixed_t fixed = {
		.first_char = (uint16_t)first_char,
		.tile_chars = (uint16_t)tile_chars,
		.palette2_mask = 0,
		.palette2_scale = 1,
		.palette1_mask = 0,
		.big = big
	};

	if (colours == PLANE_BANKS_COLOURS_16) {
		// Palette number bits 6-0 (Figure 4.9); in one word, bits 3-0 (Figure 4.10).
		fixed.palette2_mask = 0x7F;
		fixed.palette1_mask = 0x0F;
	} else if (colours == PLANE_BANKS_COLOURS_256) {
		// The palette number is i << 4: bits 6-4 of it are i's 2-0 (Figure 4.18).
		fixed.palette2_mask = 0x07;
		fixed.palette2_scale = 16;
		fixed.palette1_mask = 0x07;
	}
	return fixed;
}

static inline uint32_t __always_inline
pattern_name_chr(const pattern_name_fixed_t *fixed, plane_cell_t cell)
{
	// 16 bits by 16 bits, so the multiply is MULU.W.
	return ((uint32_t)fixed->first_char + (uint32_t)PLANE_CELL_TILE(cell) * (uint32_t)fixed->tile_chars) &
	    PATTERN_NAME_CHAR_MASK;
}

// The two-word name of a map entry (Figure 4.9).
static inline uint32_t __always_inline
pattern_name_two(const pattern_name_fixed_t *fixed, plane_cell_t cell)
{
	const uint32_t palette = (cell >> _CELL_PALETTE) & fixed->palette2_mask;

	return _PN2_FLAG_BITS[(cell >> _CELL_FLAGS) & _CELL_FLAGS_MASK] |
	    ((palette * fixed->palette2_scale) << _PN2_PALETTE) | pattern_name_chr(fixed, cell);
}

// The one-word name, supplement mode 0 (Table 4.6): a map that asks for it has no special bits.
static inline uint32_t __always_inline
pattern_name_one(const pattern_name_fixed_t *fixed, plane_cell_t cell)
{
	const uint32_t chr = pattern_name_chr(fixed, cell);
	const uint32_t chr_field = (fixed->big ? (chr >> 2) : chr) & _PN1_CHAR_MASK;

	return (((cell >> _CELL_PALETTE) & fixed->palette1_mask) << _PN1_PALETTE) |
	    (((cell >> _CELL_FLAGS) & _CELL_FLIPS_MASK) << _PN1_FLIP_H) | chr_field;
}

#endif /* !_LAYER2D_PATTERN_NAME_INTERNAL_H_ */
