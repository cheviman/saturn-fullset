/**
 *    Name:         scene.h
 *    Description:  The turned sprite test's scene (#573): what main.c computes and draws and what sprite_turn.py
 *                  works out on its own from these numbers alone (chipcheck.read_scene's form: one
 *                  "#define SCENE_<NAME> <integer>" a value, one "static const <type> scene_<name>[] = { ... };"
 *                  a table).
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SPRITE_TURN_SCENE_H
#define SPRITE_TURN_SCENE_H

#include <stdint.h>

// The screen: 320 x 224 (VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224).
#define SCENE_WIDTH		320
#define SCENE_HEIGHT		224

// The back screen, RGB1555 (bit 15, then blue, green, red, 5 bits each from bit 14 down): dark blue.
#define SCENE_BACK_COLOR	0xA000
// Every dot of the drawn character, MSB set (colour mode 5, ST-013-R3 6.3, p. 92): yellow.
#define SCENE_SPRITE_COLOR	0x83FF

// The grid: every corner sprite_turn_corners gives for each character size, scale pair and zoom point, at
// SCENE_GRID_ANGLES angles SCENE_GRID_ANGLE_STEP apart (every 256th angle_t), the zoom dot at
// (SCENE_GRID_X, SCENE_GRID_Y). main.c writes them to VDP1 VRAM after SCENE_GRID_MAGIC and the count, in that
// order, sizes outermost, angles innermost, each entry A, B, C, D as x and y, 16-bit words.
#define SCENE_GRID_MAGIC	0x5455524E
#define SCENE_GRID_ANGLES	256
#define SCENE_GRID_ANGLE_STEP	256
#define SCENE_GRID_X		13
#define SCENE_GRID_Y		-7

// Width and height pairs: widths are multiples of 8 (CMDSIZE's X is in 8 dots, ST-013-R3 6.6, p. 104), heights
// odd and even so the center's dropped half shows.
static const int32_t scene_grid_sizes[] = {
	24, 13,
	8, 8,
};

// Scale pairs, fix16_t: the own size, larger and uneven, mirrored across, smaller and mirrored down.
static const int32_t scene_grid_scales[] = {
	0x10000, 0x10000,
	0x28000, 0x0C000,
	-0x18000, 0x14000,
	0x04CCD, -0x20000,
};

// The nine zoom points (ST-013-R3 6.1, Figure 6.1, p. 73).
static const int32_t scene_grid_zooms[] = {
	0x5, 0x6, 0x7, 0x9, 0xA, 0xB, 0xD, 0xE, 0xF,
};

// The drawn character: SCENE_CHAR_W x SCENE_CHAR_H dots of SCENE_SPRITE_COLOR.
#define SCENE_CHAR_W		24
#define SCENE_CHAR_H		13

// The drawn sprites, one in each 106 x 112 cell of the screen, each far enough inside it that its corners
// can't reach the next: zoom dot x and y, zoom point, scale x and y (fix16_t), angle (angle_t).
#define SCENE_SPRITE_FIELDS	6
static const int32_t scene_sprites[] = {
	53, 56, 0xA, 0x10000, 0x10000, 0x1234,
	159, 56, 0x5, 0x18000, 0x10000, 0x9000,
	265, 56, 0xF, 0x10000, 0x18000, 0x5555,
	53, 168, 0x7, -0x14000, 0x14000, 0xC1C0,
	159, 168, 0xE, 0x20000, -0x10000, 0x2000,
	265, 168, 0x9, 0x0C000, 0x20000, 0xE3A0,
};

#endif /* !SPRITE_TURN_SCENE_H */
