/**
 *    Name:         pattern_name.h
 *    Description:  The pattern names of a cell plane, shared by the scroll planes (#122) and the rotation planes
 *                  (#124): a map entry's palette number, whether a map can be named in one word (character number
 *                  supplement mode 0) or needs two, the pattern name word itself, and the pattern name control
 *                  register's supplement bits. Taken out of scroll_plane.c for #124 so the rules are written once.
 *    Version:      0.1.1
 *    Created:      24-11-2026
 *    Modified:     13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  24-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2); each names its page, table or figure.
 */

/**
 * @file
 * @brief The pattern names of a cell plane, shared by the scroll planes (#122) and the rotation planes (#124): a map
 * entry's palette number, whether a map can be named in one word (character number supplement mode 0) or needs two, the
 * pattern name word itself, and the pattern name control register's supplement bits. Taken out of scroll_plane.c for
 * #124 so the rules are written once.
 */

#ifndef _LAYER2D_PATTERN_NAME_H_
#define _LAYER2D_PATTERN_NAME_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include "plane_banks.h"
#include "scroll_plane.h"

__BEGIN_DECLS

/// A character number counts in 20H bytes (Table 4.2, p. 53), 15 bits of it (Figure 4.9, p. 69).
#define PATTERN_NAME_CHAR_UNIT		0x20U
/** The bits a character number can use: 15 bits wide, as Figure 4.9 (p. 69) of the VDP2 User's Manual shows. */
#define PATTERN_NAME_CHAR_MASK		0x7FFFU

/// The palette number of a map's palette index (scroll_plane.h: i at 16 colours, i << 4 at 256, Figure 4.18).
/// //? Figure 4.18 gives the bit map's dot colour code; Figures 10.3 and 10.4, a scroll dot's colour RAM address,
/// //? are pictures our copy lost. Cells take it as Table 4.6's palette bits say (7 at 16 colours, 6-4 otherwise).
///
/// @param colours The colour depth of the scroll plane, 16 or 256 colours.
/// @param palette The map's palette index.
/// @return The palette number for the colour RAM address.
extern uint32_t pattern_name_palette_number(plane_banks_colours_t colours, uint8_t palette);

/// The map's part of the one-word test: no special priority or colour calculation bit and, at 16 colours, one
/// value of the palette number's bits 6-4 (the supplement holds them).
///
/// @param colours The colour depth of the scroll plane.
/// @param map The array of map cells to check.
/// @param entries The number of cells in the map.
/// @return true when every cell can share a single-word pattern name.
extern bool pattern_name_one_word_allowed(plane_banks_colours_t colours, const plane_cell_t *map, uint32_t entries);

/// The character part: every tile's character number has the supplement's bits of the first one (14-10 for 8x8
/// tiles, 14-12 and 1-0 for 16x16; Figure 4.10, pp. 71-73).
///
/// @param big true for 16x16 tiles, false for 8x8 tiles.
/// @param tile_count The number of tiles in the run.
/// @param first_char The character number of the first tile.
/// @param tile_chars The character number step between consecutive tiles.
/// @return true when every tile's character number agrees in the supplement bits.
extern bool pattern_name_chars_share(bool big, uint16_t tile_count, uint32_t first_char, uint32_t tile_chars);

/// A map entry's pattern name: two words (Figure 4.9, p. 69) or one in supplement mode 0 (Table 4.6, p. 70;
/// Figure 4.10), the tile's character number first_char + tile * tile_chars.
///
/// @param colours The colour depth of the scroll plane.
/// @param big true for 16x16 tiles, false for 8x8 tiles.
/// @param two_words true for a two-word pattern name, false for one-word supplement mode 0.
/// @param first_char The character number of the first tile in the run.
/// @param tile_chars The character number step between consecutive tiles.
/// @param cell The map cell whose pattern name word to build.
/// @return The pattern name word for the cell.
extern uint32_t pattern_name_word(plane_banks_colours_t colours, bool big, bool two_words, uint32_t first_char,
    uint32_t tile_chars, plane_cell_t cell);

/// The pattern name control register's low 10 bits for a one-word name in supplement mode 0 (PNCN0-3 and PNCR,
/// p. 77): the supplementary palette number (bits 7-5, the palette number's bits 6-4) and character number (bits
/// 4-0: character bits 14-10 for 8x8 tiles; 14-12 in bits 4-2 and 1-0 in bits 1-0 for 16x16, Figure 4.10) of a
/// character and a palette number; special priority and colour calculation (bits 9-8) at 0.
///
/// @param big true for 16x16 tiles, false for 8x8 tiles.
/// @param chr The character number to encode.
/// @param palette_number The palette number to encode.
/// @return The 10-bit pattern name control register value for supplement mode 0.
extern uint16_t pattern_name_supplement(bool big, uint32_t chr, uint32_t palette_number);

__END_DECLS

#endif /* !_LAYER2D_PATTERN_NAME_H_ */
