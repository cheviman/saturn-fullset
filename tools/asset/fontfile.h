/**
 *    Name:         fontfile.h
 *    Description:  A font file as satasset's font format takes it (#695): a BDF bitmap font read as it is, or a
 *                  TrueType/OpenType outline font rasterized at a size in dots by stb_truetype, each glyph of the
 *                  characters file placed in one cell on a shared baseline, its dots as palette indices.
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_FONTFILE_H
#define SATASSET_FONTFILE_H

#include <stdint.h>

#include "chars.h"

// The levels a rasterized dot is cut to: 1 bit (on or off at the threshold) or the 4-bit dot's 16.
#define FONTFILE_LEVELS_1BIT 2
#define FONTFILE_LEVELS_4BIT 16
// A dot's coverage, as stb_truetype gives it: 0 none to 255 whole. A BDF dot is one or the other.
#define FONTFILE_COVERAGE_FULL 255
// The 1-bit threshold by default: a dot at least half covered is on.
#define FONTFILE_THRESHOLD_DEFAULT 128

// A glyph is a VDP1 character: CMDSIZE holds its width divided by 8 in bits 13-8 and its height in bits 7-0
// (ST-013-R3, Figure 6.19 CMDSIZE, p. 104), so the width is a multiple of 8 and the height at most 255 rows. The
// width's own limit, 63 * 8, is past what text.h's text_font_t holds: its glyph_width is a byte, so the widest glyph
// is the last multiple of 8 under 256.
#define FONT_GLYPH_STEP 8
#define FONT_GLYPH_WIDTH_MAX 248
#define FONT_GLYPH_HEIGHT_MAX 255
// text.h's advance (text_font_t.widths) is a byte.
#define FONT_ADVANCE_MAX 255

// How satasset was asked to place and cut the glyphs.
typedef struct {
	int cell_w;          // the glyph's cell, or 0 for the smallest that holds every glyph (cell_w a multiple of 8)
	int cell_h;
	int size;            // TrueType/OpenType: dots to the em
	int levels;          // TrueType/OpenType: FONTFILE_LEVELS_1BIT or FONTFILE_LEVELS_4BIT
	int threshold;       // TrueType/OpenType at 1 bit: the coverage from which a dot is on, 1 to 255
} FontFileOptions;

// The font's glyphs, glyph i the character at place i of the characters file.
typedef struct {
	int count;
	int cell_w;          // a multiple of 8, as a VDP1 character's width is
	int cell_h;
	int baseline;        // the cell's row the baseline is under: a glyph's dots above it are rows 0 to baseline - 1
	int origin_x;        // the column of the cell where the pen is: dots left of it are the glyph's left bearing
	uint8_t *dots;       // count cells of cell_w x cell_h palette indices, rows top to bottom
	int *advance;        // each glyph's advance in dots, as the file gives it
	uint16_t palette[FONTFILE_LEVELS_4BIT];
} FontFile;

// 1 when path's extension names a font file this reader takes (.bdf, .ttf, .otf, any case), else 0.
int fontfile_is_bdf(const char *path);
int fontfile_is_outline(const char *path);

// Reads the font file at path for the characters of chars (read from chars_path), fills font and returns 0; or
// prints "satasset: <path>: <why>" to stderr, naming the character and its place in chars_path when one is the
// reason, and returns 1. Refused: a character the font has no glyph for, a glyph whose dots don't fit the cell
// asked for, a cell wider or taller than a VDP1 character can be, and an advance a byte doesn't hold.
int fontfile_read(const char *path, const char *chars_path, const Chars *chars, const FontFileOptions *options,
    FontFile *font);

void fontfile_free(FontFile *font);

#endif
