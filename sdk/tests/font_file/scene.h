/**
 *    Name:         scene.h
 *    Description:  What the font file test draws (#695), read by main.c and by font_file.py (chipcheck.read_scene):
 *                  the bitmap discs draw bitmap.po's strings in a BDF font's glyphs or in the sheet made from it,
 *                  a whole glyph a character; the outline discs draw outline.po's string in a TrueType font at
 *                  two sizes, each glyph moving the pen by its advance, and under it each of its characters alone
 *                  in a slot of its own.
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 *
 *    One "#define SCENE_<NAME> <integer>" a value and one "static const <type> scene_<name>[] = { ... };" a
 *    table, the form chipcheck.read_scene reads.
 */

#ifndef FONT_FILE_SCENE_H
#define FONT_FILE_SCENE_H

#include <stdint.h>

// The screen: 320 x 224 (VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224).
#define SCENE_SCREEN_WIDTH 320
#define SCENE_SCREEN_HEIGHT 224

// The back screen's colour, 5 bits a channel: no grey, so no glyph's colour is it.
#define SCENE_BACK_R 2
#define SCENE_BACK_G 4
#define SCENE_BACK_B 10

// The bitmap discs: string i of bitmap.po with the pen from (scene_bitmap_x[i], scene_bitmap_y[i]), a whole glyph
// a character (no widths).
#define SCENE_BITMAP_LINES 5
static const int16_t scene_bitmap_x[] = { 8, 8, 8, 8, 8 };
static const int16_t scene_bitmap_y[] = { 8, 40, 72, 104, 136 };

// The outline discs: outline.po's string SCENE_OUTLINE_STRING in font i (0 at 16 dots to the em, 1 at 24), its pen
// from (SCENE_OUTLINE_X, scene_outline_y[i]); then each of its characters alone, the pen at the left of slot k of
// SCENE_OUTLINE_SLOT dots, SCENE_OUTLINE_SLOTS_ACROSS slots a row, the first row's top at scene_outline_lone_y[i]
// and each row scene_outline_lone_step[i] under the one before. A slot is wider than any glyph's cell, so the glyph
// alone in it is its shape with nothing of a neighbour's.
#define SCENE_OUTLINE_FONTS 2
#define SCENE_OUTLINE_STRING 0
#define SCENE_OUTLINE_X 8
#define SCENE_OUTLINE_SLOT 36
#define SCENE_OUTLINE_SLOTS_ACROSS 8
static const int16_t scene_outline_y[] = { 4, 104 };
static const int16_t scene_outline_lone_y[] = { 30, 140 };
static const int16_t scene_outline_lone_step[] = { 24, 36 };

// Dots between two glyphs of the outline string: 0, the advance alone. The control disc adds one.
#ifndef SCENE_OUTLINE_SPACING
#define SCENE_OUTLINE_SPACING 0
#endif

#endif
