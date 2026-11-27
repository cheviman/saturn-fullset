/**
 *    Name:         pattern_name.h
 *    Description:  The pattern names of a cell plane, shared by the scroll planes (#122) and the rotation planes
 *                  (#124): a map entry's palette number, whether a map can be named in one word (character number
 *                  supplement mode 0) or needs two, the pattern name word itself, and the pattern name control
 *                  register's supplement bits. Taken out of scroll_plane.c for #124 so the rules are written once.
 *    Version:      0.1.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2); each names its page, table or figure.
 */

#ifndef _LAYER2D_PATTERN_NAME_H_
#define _LAYER2D_PATTERN_NAME_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include "plane_banks.h"
#include "scroll_plane.h"

__BEGIN_DECLS

// A character number counts in 20H bytes (Table 4.2, p. 53), 15 bits of it (Figure 4.9, p. 69).
#define PATTERN_NAME_CHAR_UNIT		0x20U
#define PATTERN_NAME_CHAR_MASK		0x7FFFU

// The palette number of a map's palette index (scroll_plane.h: i at 16 colours, i << 4 at 256, Figure 4.18).
//? Figure 4.18 gives the bit map's dot colour code; Figures 10.3 and 10.4, a scroll dot's colour RAM address,
//? are pictures our copy lost. Cells take it as Table 4.6's palette bits say (7 at 16 colours, 6-4 otherwise).
extern uint32_t pattern_name_palette_number(plane_banks_colours_t colours, uint8_t palette);

// The map's part of the one-word test: no special priority or colour calculation bit and, at 16 colours, one
// value of the palette number's bits 6-4 (the supplement holds them).
extern bool pattern_name_one_word_allowed(plane_banks_colours_t colours, const plane_cell_t *map, uint32_t entries);

// The character part: every tile's character number has the supplement's bits of the first one (14-10 for 8x8
// tiles, 14-12 and 1-0 for 16x16; Figure 4.10, pp. 71-73).
extern bool pattern_name_chars_share(bool big, uint16_t tile_count, uint32_t first_char, uint32_t tile_chars);

// A map entry's pattern name: two words (Figure 4.9, p. 69) or one in supplement mode 0 (Table 4.6, p. 70;
// Figure 4.10), the tile's character number first_char + tile * tile_chars.
extern uint32_t pattern_name_word(plane_banks_colours_t colours, bool big, bool two_words, uint32_t first_char,
    uint32_t tile_chars, plane_cell_t cell);

// The pattern name control register's low 10 bits for a one-word name in supplement mode 0 (PNCN0-3 and PNCR,
// p. 77): the supplementary palette number (bits 7-5, the palette number's bits 6-4) and character number (bits
// 4-0: character bits 14-10 for 8x8 tiles; 14-12 in bits 4-2 and 1-0 in bits 1-0 for 16x16, Figure 4.10) of a
// character and a palette number; special priority and colour calculation (bits 9-8) at 0.
extern uint16_t pattern_name_supplement(bool big, uint32_t chr, uint32_t palette_number);

__END_DECLS

#endif /* !_LAYER2D_PATTERN_NAME_H_ */
