/**
 *    Name:         letters.h
 *    Description:  game2d.h's example of a font.
 *                  The names satasset gives such an asset, for doc_examples.py (#41): never linked, so no data.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

extern const uint8_t letters[];
extern const uint32_t letters_chars[];
extern const uint16_t letters_char_glyphs[];
extern const uint8_t letters_widths[];
extern const uint16_t letters_palette[];
#define LETTERS_GLYPHS		96
#define LETTERS_GLYPH_WIDTH	8
#define LETTERS_GLYPH_HEIGHT	8
#define LETTERS_GLYPH_SIZE	32
