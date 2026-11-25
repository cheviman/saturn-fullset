/**
 *    Name:         scene.h
 *    Description:  What the text test draws (#38), read by main.c and by text.py (chipcheck.read_scene): the game's
 *                  strings from en.po or es.po in font.png's glyphs, as VDP1 sprites at whole pixels with each
 *                  glyph's width, and one as cells of NBG0's map, a whole cell a glyph, over the back screen.
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
 *    Author:       Sebastian Toyos
 *
 *    One "#define SCENE_<NAME> <integer>" a value and one "static const <type> scene_<name>[] = { ... };" a
 *    table, the form chipcheck.read_scene reads.
 */

#ifndef TEXT_SCENE_H
#define TEXT_SCENE_H

#include <stdint.h>

// The screen: 320 x 224 (VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224).
#define SCENE_SCREEN_WIDTH 320
#define SCENE_SCREEN_HEIGHT 224

// The back screen's colour, 5 bits a channel.
#define SCENE_BACK_R 2
#define SCENE_BACK_G 4
#define SCENE_BACK_B 10

// Dots between two glyphs of the proportional lines.
#define SCENE_SPACING 1

// The VDP1 lines: string scene_line_string[i] (its place in en.po, the first language) with the pen from
// (scene_line_x[i], scene_line_y[i]).
#define SCENE_LINES 4
static const uint16_t scene_line_string[] = { 0, 1, 2, 3 };
static const int16_t scene_line_x[] = { 16, 16, 24, 16 };
static const int16_t scene_line_y[] = { 16, 40, 64, 88 };

// The line main.c builds at run time (RUNTIME_TEXT there and in text.py): its pen, so a string the build never
// checked goes through the same decoding, a character the font lacks drawing its '?'.
#define SCENE_RUNTIME_X 16
#define SCENE_RUNTIME_Y 128

// NBG0: a map of the screen's cells, the blank glyph's upper cell everywhere, and string SCENE_PLANE_STRING
// written into it from cell (SCENE_PLANE_COLUMN, SCENE_PLANE_ROW), a glyph two cells high.
#define SCENE_PLANE_MAP_WIDTH 40
#define SCENE_PLANE_MAP_HEIGHT 28
#define SCENE_PLANE_STRING 0
#define SCENE_PLANE_COLUMN 2
#define SCENE_PLANE_ROW 20

// The sprites over NBG0 (VDP2 priorities, 1 the lowest).
#define SCENE_PLANE_PRIORITY 3
#define SCENE_SPRITE_PRIORITY 6

#endif
