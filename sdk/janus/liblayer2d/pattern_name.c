/**
 *    Name:         pattern_name.c
 *    Description:  The pattern names of a cell plane (pattern_name.h), shared by the scroll planes (#122) and the
 *                  rotation planes (#124). Moved here from scroll_plane.c, the rules as they were.
 *    Version:      0.2.0
 *    Created:      24-11-2026
 *    Modified:     22-12-2026 (0.2.0: the word is built from what a plane fixes, pattern_name-internal.h, #944)
 *                  24-11-2026
 *                  13-12-2026 (0.1.1: the pattern name control's supplement is Janus's vdp2_fields_pnc_supplement, #671)
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2); each names its page, table or figure.
 */

#include "pattern_name-internal.h"

// The character number bits the supplement holds (Figure 4.10): 14-10 for 1x1 cells, 14-12 and 1-0 for 2x2.
#define _SUPPLEMENT_CHARS_1X1	0x7C00U
#define _SUPPLEMENT_CHARS_2X2	0x7003U
// At 16 colours, the palette number bits the supplement holds: 6-4.
#define _SUPPLEMENT_PALETTE	0x70U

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
	const pattern_name_fixed_t fixed = pattern_name_fix(colours, big, first_char, tile_chars);

	return two_words ? pattern_name_two(&fixed, cell) : pattern_name_one(&fixed, cell);
}
