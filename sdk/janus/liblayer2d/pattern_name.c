/**
 *    Name:         pattern_name.c
 *    Description:  The pattern names of a cell plane (pattern_name.h), shared by the scroll planes (#122) and the
 *                  rotation planes (#124). Moved here from scroll_plane.c, the rules as they were.
 *    Version:      0.1.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2); each names its page, table or figure.
 */

#include "pattern_name.h"

// Two-word pattern name data (Figure 4.9, p. 69): vertical flip bit 31, horizontal 30, special priority 29,
// special colour calculation 28, palette number bits 22-16, character number bits 14-0.
#define _PN2_FLIP_V		31
#define _PN2_FLIP_H		30
#define _PN2_PR			29
#define _PN2_CC			28
#define _PN2_PALETTE		16
#define _PN2_PALETTE_MASK	0x7FU
// One-word pattern name data, supplement mode 0 (Table 4.6, p. 70; Figure 4.10 (1), (3), (5), (7), pp. 71-73):
// palette bits 15-12 (bits 3-0 of the number at 16 colours, bits 6-4 otherwise, in 14-12), vertical flip 11,
// horizontal 10, character number bits 9-0 (bits 9-0 of the number for 1x1 cells, bits 11-2 for 2x2).
#define _PN1_PALETTE		12
#define _PN1_FLIP_V		11
#define _PN1_FLIP_H		10
#define _PN1_CHAR_MASK		0x3FFU
// The character number bits the supplement holds (Figure 4.10): 14-10 for 1x1 cells, 14-12 and 1-0 for 2x2.
#define _SUPPLEMENT_CHARS_1X1	0x7C00U
#define _SUPPLEMENT_CHARS_2X2	0x7003U
// At 16 colours, the palette number bits the supplement holds: 6-4.
#define _SUPPLEMENT_PALETTE	0x70U
// The pattern name control register (p. 77): supplementary palette number bits 7-5 (palette bits 6-4) and
// character number bits 4-0.
#define _PNC_SPLT_SHIFT		5
#define _PNC_SPLT_MASK		0x7U
#define _PNC_SCN_MASK		0x1FU
// 1x1 cells: SCN is character bits 14-10. 2x2: SCN bits 4-2 are character bits 14-12, bits 1-0 are bits 1-0.
#define _PNC_SCN_1X1_SHIFT	10
#define _PNC_SCN_2X2_HIGH_SHIFT	12
#define _PNC_SCN_2X2_HIGH_MASK	0x7U
#define _PNC_SCN_2X2_LOW_MASK	0x3U

uint32_t
pattern_name_palette_number(plane_banks_colours_t colours, uint8_t palette)
{
	switch (colours) {
	case PLANE_BANKS_COLOURS_16:
		return palette;
	case PLANE_BANKS_COLOURS_256:
		return (uint32_t)palette << 4;
	default:
		return 0;
	}
}

bool
pattern_name_one_word_allowed(plane_banks_colours_t colours, const plane_cell_t *map, uint32_t entries)
{
	const uint32_t high = pattern_name_palette_number(colours, PLANE_CELL_PALETTE(map[0])) & _SUPPLEMENT_PALETTE;

	for (uint32_t i = 0; i < entries; i++) {
		const plane_cell_t cell = map[i];

		if ((PLANE_CELL_FLAGS(cell) & (PLANE_SPECIAL_PRIORITY | PLANE_SPECIAL_COLOR)) != 0) {
			return false;
		}
		if ((colours == PLANE_BANKS_COLOURS_16) &&
		    ((pattern_name_palette_number(colours, PLANE_CELL_PALETTE(cell)) & _SUPPLEMENT_PALETTE) != high)) {
			return false;
		}
	}
	return true;
}

bool
pattern_name_chars_share(bool big, uint16_t tile_count, uint32_t first_char, uint32_t tile_chars)
{
	const uint32_t bits = big ? _SUPPLEMENT_CHARS_2X2 : _SUPPLEMENT_CHARS_1X1;
	const uint32_t last = first_char + (uint32_t)(tile_count - 1) * tile_chars;

	for (uint32_t c = first_char; c <= last; c += tile_chars) {
		if ((c & bits) != (first_char & bits)) {
			return false;
		}
	}
	return true;
}

uint32_t
pattern_name_word(plane_banks_colours_t colours, bool big, bool two_words, uint32_t first_char, uint32_t tile_chars,
    plane_cell_t cell)
{
	const uint32_t flags = PLANE_CELL_FLAGS(cell);
	const uint32_t flip_h = ((flags & PLANE_FLIP_H) != 0) ? 1 : 0;
	const uint32_t flip_v = ((flags & PLANE_FLIP_V) != 0) ? 1 : 0;
	const uint32_t palette = pattern_name_palette_number(colours, PLANE_CELL_PALETTE(cell));
	const uint32_t chr = (first_char + (uint32_t)PLANE_CELL_TILE(cell) * tile_chars) & PATTERN_NAME_CHAR_MASK;

	if (two_words) {
		return (flip_v << _PN2_FLIP_V) | (flip_h << _PN2_FLIP_H) |
		    ((((flags & PLANE_SPECIAL_PRIORITY) != 0) ? 1U : 0U) << _PN2_PR) |
		    ((((flags & PLANE_SPECIAL_COLOR) != 0) ? 1U : 0U) << _PN2_CC) |
		    ((palette & _PN2_PALETTE_MASK) << _PN2_PALETTE) | chr;
	}
	const uint32_t pal_field = (colours == PLANE_BANKS_COLOURS_16) ? (palette & 0x0F) : ((palette >> 4) & 0x07);
	const uint32_t chr_field = big ? ((chr >> 2) & _PN1_CHAR_MASK) : (chr & _PN1_CHAR_MASK);

	return (pal_field << _PN1_PALETTE) | (flip_v << _PN1_FLIP_V) | (flip_h << _PN1_FLIP_H) | chr_field;
}

uint16_t
pattern_name_supplement(bool big, uint32_t chr, uint32_t palette_number)
{
	const uint32_t splt = ((palette_number & _SUPPLEMENT_PALETTE) >> 4) & _PNC_SPLT_MASK;
	const uint32_t scn = big ?
	    ((((chr >> _PNC_SCN_2X2_HIGH_SHIFT) & _PNC_SCN_2X2_HIGH_MASK) << 2) | (chr & _PNC_SCN_2X2_LOW_MASK)) :
	    ((chr >> _PNC_SCN_1X1_SHIFT) & _PNC_SCN_MASK);

	return (uint16_t)((splt << _PNC_SPLT_SHIFT) | (scn & _PNC_SCN_MASK));
}
