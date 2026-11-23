/**
 *    Name:         scenes.h
 *    Description:  The scenes of the fades and windows test (#127): one striped cell plane (NBG0), one sprite
 *                  over it, the back screen, and in each scene a fade step, a window or a back colour a line.
 *                  main.c draws scene FX_SCENE; fx.py reads this file, and only this file, to work out each
 *                  scene's frame by the VDP2 manual's rules.
 *    Version:      0.1.0
 *    Created:      23-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is layer2d's scene.h's, so chipcheck.read_scene reads it: each value is one
 *    "#define SCENE_<NAME> <integer>" line and each table one "static const <type> scene_<name>[] = { ... };" of
 *    integer literals. Addresses are offsets inside their memory (VDP2 VRAM, colour RAM). Coordinates are the
 *    display's dots and lines, both ends included.
 */

#ifndef SCENES_H
#define SCENES_H

#include <stdint.h>

// The display: 320x224, non-interlaced (TVMD HRESO 0, VRESO 0, LSMD 0).
#define SCENE_TV_WIDTH 320
#define SCENE_TV_HEIGHT 224

// The back screen in one colour (BKCLMD 0), its word at this VDP2 VRAM offset, at the end of bank B1. 5-bit RGB:
#define SCENE_BACK_VRAM 0x7FFFE
#define SCENE_BACK_R 4
#define SCENE_BACK_G 8
#define SCENE_BACK_B 12

// The back screen a colour a line (BKCLMD 1, the back scene): back_gradient_fill's table from TOP on line 0 to
// BOTTOM on line SCENE_TV_HEIGHT - 1, at this VRAM offset (SCENE_TV_HEIGHT words).
#define SCENE_BACK_LINES_VRAM 0x7FC00
#define SCENE_BACK_TOP_R 31
#define SCENE_BACK_TOP_G 0
#define SCENE_BACK_TOP_B 4
#define SCENE_BACK_BOTTOM_R 0
#define SCENE_BACK_BOTTOM_G 24
#define SCENE_BACK_BOTTOM_B 31

// NBG0: 8x8 cells of 16 colours, palette 0 (colour RAM words 0 to 15), one-page plane, no scroll. Five cells,
// cell k with every dot k; the map puts cell (x / STRIPE_DOTS) % STRIPES under dot x, on every line, so the
// display shows five vertical stripes, the first of dot 0: transparent, the back screen shows through it.
#define SCENE_NBG0_PRIORITY 4
#define SCENE_NBG0_CHAR_VRAM 0x00000
#define SCENE_NBG0_PAGE_VRAM 0x40000
#define SCENE_NBG0_STRIPE_DOTS 64
#define SCENE_NBG0_STRIPES 5
// The palette's RGB555 words (0BBBBBGGGGGRRRRR): 1 (31, 16, 2), 2 (0, 31, 8), 3 (20, 4, 31), 4 (31, 31, 31).
static const uint16_t scene_nbg0_palette[] = {
	0x0000, 0x0A1F, 0x23E0, 0x7C94, 0x7FFF, 0x0000, 0x0000, 0x0000,
	0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000
};

// The sprites: 16-bit frame buffer, all palette data (SPCLMD 0), sprite type 2 (bit 15 SD, bit 14 PR0, bits 13-11
// CC, bits 10-0 the dot's colour RAM address, ST-058-R2 Figure 9.1, p. 200), colour RAM offset 0. A dot with
// PR0 0 takes sprite register 0's priority (PRISA S0PRIN), one with PR0 1 register 1's (S1PRIN).
#define SCENE_SPRITE_TYPE 2
#define SCENE_SPRITE_PRIORITY 6
#define SCENE_MASK_PRIORITY 0
// The sprite: a polygon of this word (SD 0, PR0 0, colour RAM 0x20), above NBG0 (6 > 4).
#define SCENE_SPRITE_WORD 0x0020
#define SCENE_SPRITE_X0 150
#define SCENE_SPRITE_Y0 60
#define SCENE_SPRITE_X1 299
#define SCENE_SPRITE_Y1 170
// The sprite window's mask, drawn only in the scenes that use the sprite window: a polygon of this word (SD 1,
// PR0 1, colour RAM 0x21), priority 0 so it never shows (p. 224). It does not touch the sprite.
#define SCENE_MASK_WORD 0xC021
#define SCENE_MASK_X0 8
#define SCENE_MASK_Y0 120
#define SCENE_MASK_X1 119
#define SCENE_MASK_Y1 215
// The sprites' colour RAM words: 0x20 (2, 20, 31), 0x21 (31, 0, 31).
#define SCENE_SPRITE_CRAM 0x20
#define SCENE_SPRITE_COLOR 0x7E82
#define SCENE_MASK_CRAM 0x21
#define SCENE_MASK_COLOR 0x7C1F

// The windows. W0 and W1 as rectangles:
#define SCENE_W0_X0 40
#define SCENE_W0_Y0 32
#define SCENE_W0_X1 199
#define SCENE_W0_Y1 143
#define SCENE_W1_X0 120
#define SCENE_W1_Y0 96
#define SCENE_W1_X1 279
#define SCENE_W1_Y1 191
// W0 as a line window over lines LW_Y0 to LW_Y0 + LW_COUNT - 1: line y's span is
// LW_X0 + ((y - LW_Y0) >> 1) to LW_X1 - ((y - LW_Y0) >> 2). The table goes to this VRAM offset.
#define SCENE_LW_Y0 40
#define SCENE_LW_COUNT 144
#define SCENE_LW_X0 40
#define SCENE_LW_X1 280
#define SCENE_LW_VRAM 0x7E000

// The fades: colour offset A on NBG0, the sprite and the back screen, from 0 to FADE_TO_BLACK (-255) or
// FADE_TO_WHITE (255) in SCENE_FADE_STEPS steps; a scene runs fade_step FADE_RUN times and stops there.
#define SCENE_FADE_STEPS 4

// The control (FX_CONTROL_WIDER): the window scene SCENE_CONTROL_SCENE drawn with W0 one dot wider on the right,
// SCENE_W0_X1 + 1, against that scene's frame: it must differ in that column only.
#define SCENE_CONTROL_SCENE 9

// The scenes, one row each, SCENE_FIELDS fields:
//   kind: 0 the plane and the sprite as they are (with windows, if any), 1 a fade, 2 the back screen a colour
//     a line with no plane and no sprite.
//   target: the screen the windows hide: 0 NBG0, 1 the sprite layer.
//   w0, w0_area, w1, w1_area, sw, sw_area: whether the screen uses W0, W1 and the sprite window, and the area of
//     each: 0 the inside, 1 the outside (the area is hidden).
//   logic: 0 OR (hidden in any area), 1 AND (hidden where all the areas are).
//   lines: W0 is the line window instead of the rectangle.
//   fade_to: 0 none, 1 black, 2 white. fade_run: the fade_step calls after fade_start.
#define SCENE_FIELDS 12
#define SCENE_COUNT 29
static const int16_t scene_rows[] = {
	// kind target w0 w0a w1 w1a sw swa logic lines fade_to fade_run
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0: plain
	1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, // 1: fade to black, step 1 of 4
	1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, // 2: step 2
	1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 3, // 3: step 3
	1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 4, // 4: step 4, the end
	1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 1, // 5: fade to white, step 1 of 4
	1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 2, // 6: step 2
	1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 3, // 7: step 3
	1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 4, // 8: step 4, the end
	0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 9: NBG0 hidden inside W0
	0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, // 10: NBG0 hidden outside W0
	0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, // 11: NBG0 hidden inside W1
	0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, // 12: NBG0 hidden outside W1
	0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, // 13: NBG0 hidden inside the sprite window
	0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, // 14: NBG0 hidden outside the sprite window
	0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, // 15: NBG0 hidden inside W0 OR inside W1
	0, 0, 1, 0, 1, 0, 0, 0, 1, 0, 0, 0, // 16: NBG0 hidden inside W0 AND inside W1
	0, 0, 1, 1, 0, 0, 1, 0, 1, 0, 0, 0, // 17: NBG0 hidden outside W0 AND inside the sprite window
	0, 0, 1, 0, 0, 0, 1, 1, 0, 0, 0, 0, // 18: NBG0 hidden inside W0 OR outside the sprite window
	0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, // 19: NBG0 hidden inside the line window
	0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 0, // 20: NBG0 hidden outside the line window
	0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 21: the sprite hidden inside W0
	0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, // 22: the sprite hidden outside W1
	0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, // 23: the sprite hidden inside the sprite window
	0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, // 24: the sprite hidden outside the sprite window
	0, 1, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, // 25: the sprite hidden inside W0 OR inside W1
	0, 1, 1, 0, 1, 0, 0, 0, 1, 0, 0, 0, // 26: the sprite hidden inside W0 AND inside W1
	0, 1, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, // 27: the sprite hidden inside the line window
	2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0  // 28: the back screen a colour a line
};

#endif /* SCENES_H */
