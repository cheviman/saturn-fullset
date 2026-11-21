/**
 *    Name:         scene.h
 *    Description:  The 2D layer test's scene (#119): one sprite through the VDP1 and two cell planes on the
 *                  VDP2, as a program writes them by hand today. main.c draws it; layer2d.py reads this file,
 *                  and only this file, to work out the command list, the VDP2 registers, VRAM, colour RAM and
 *                  the frame. #120 to #129 extend the scene here.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is kept simple so layer2d.py can read it without a C parser: each value is one
 *    "#define SCENE_<NAME> <integer>" line, and each table one "static const <type> scene_<name>[] = { ... };"
 *    of integer literals. Addresses are offsets inside their memory (VDP1 VRAM, VDP2 VRAM, colour RAM).
 */

#ifndef SCENE_H
#define SCENE_H

#include <stdint.h>

// The display: 320x224, non-interlaced (TVMD HRESO 0, VRESO 0, LSMD 0).
#define SCENE_TV_WIDTH 320
#define SCENE_TV_HEIGHT 224

// The back screen: one colour for the whole screen (BKCLMD 0), read from this VDP2 VRAM offset, at the
// end of bank B1 where nothing else of the scene lives. Its 5-bit RGB:
#define SCENE_BACK_VRAM 0x7FFFE
#define SCENE_BACK_R 4
#define SCENE_BACK_G 6
#define SCENE_BACK_B 10

// The VDP1 command list: put at table 0 of VDP1 VRAM every frame. Tables 0 to 2 are the system clip, the
// user clip and the local coordinates; the sprites follow; the end closes it.
#define SCENE_SYSTEM_CLIP_X 319
#define SCENE_SYSTEM_CLIP_Y 223
#define SCENE_USER_CLIP_X0 0
#define SCENE_USER_CLIP_Y0 0
#define SCENE_USER_CLIP_X1 319
#define SCENE_USER_CLIP_Y1 223
#define SCENE_LOCAL_X 0
#define SCENE_LOCAL_Y 0

// Sprite 0: a normal sprite (no scaling), 16x16, RGB colour mode (CMDPMOD colour mode 5), drawn with
// replace (colour calculation 0), transparent pixels on (SPD 0) and end codes off (ECD 1), flipped
// horizontally. Its character goes at this VDP1 VRAM offset (CMDSRCA counts in 8 bytes).
#define SCENE_SPRITE0_CHAR_VRAM 0x10000
#define SCENE_SPRITE0_WIDTH 16
#define SCENE_SPRITE0_HEIGHT 16
#define SCENE_SPRITE0_X 100
#define SCENE_SPRITE0_Y 60
#define SCENE_SPRITE0_HFLIP 1
#define SCENE_SPRITE0_VFLIP 0
// The sprite layer's priority for an RGB pixel (PRISA S0PRIN): above both planes.
#define SCENE_SPRITE_PRIORITY 5

// NBG0: cells of 8x8 dots, 16 colours, two-word pattern name data, one-page planes, the four planes on
// the same page. Characters in bank A0, the page in bank B0. The map below is repeated over the 64x64
// cells of the page; each entry is a character of scene_nbg0_cells.
#define SCENE_NBG0_CHAR_VRAM 0x00000
#define SCENE_NBG0_PAGE_VRAM 0x40000
#define SCENE_NBG0_CELL_COUNT 2
#define SCENE_NBG0_PALETTE 1
#define SCENE_NBG0_PRIORITY 3
#define SCENE_NBG0_SCROLL_X 0
#define SCENE_NBG0_SCROLL_Y 0
#define SCENE_NBG0_MAP_WIDTH 4
#define SCENE_NBG0_MAP_HEIGHT 4

// NBG1: the same form, characters in bank A1, the page in bank B1, scrolled.
#define SCENE_NBG1_CHAR_VRAM 0x20000
#define SCENE_NBG1_PAGE_VRAM 0x60000
#define SCENE_NBG1_CELL_COUNT 2
#define SCENE_NBG1_PALETTE 2
#define SCENE_NBG1_PRIORITY 2
#define SCENE_NBG1_SCROLL_X 4
#define SCENE_NBG1_SCROLL_Y 3
#define SCENE_NBG1_MAP_WIDTH 2
#define SCENE_NBG1_MAP_HEIGHT 2

// Sprite 0's character, row by row, RGB1555 with the MSB set (the VDP2 shows a sprite pixel with the MSB
// set as RGB, SPCTL SPCLMD 1); 0x0000 is the transparent code. Red border, a yellow diagonal, a green
// block on the left that the horizontal flip puts on the right. No word is 0x7FFF or 0xFFFF, so the end
// code doesn't matter whichever of the two it is.
static const uint16_t scene_sprite0_char[] = {
	0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F,
	0x801F, 0xBFFF, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x801F,
	0x801F, 0x0000, 0xBFFF, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x801F,
	0x801F, 0x0000, 0x0000, 0xBFFF, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x801F,
	0x801F, 0x83E0, 0x83E0, 0x83E0, 0xBFFF, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x801F,
	0x801F, 0x83E0, 0x83E0, 0x83E0, 0x0000, 0xBFFF, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x801F,
	0x801F, 0x83E0, 0x83E0, 0x83E0, 0x0000, 0x0000, 0xBFFF, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x801F,
	0x801F, 0x83E0, 0x83E0, 0x83E0, 0x0000, 0x0000, 0x0000, 0xBFFF, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x801F,
	0x801F, 0x83E0, 0x83E0, 0x83E0, 0x0000, 0x0000, 0x0000, 0x0000, 0xBFFF, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x801F,
	0x801F, 0x83E0, 0x83E0, 0x83E0, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0xBFFF, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x801F,
	0x801F, 0x83E0, 0x83E0, 0x83E0, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0xBFFF, 0x0000, 0x0000, 0x0000, 0x0000, 0x801F,
	0x801F, 0x83E0, 0x83E0, 0x83E0, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0xBFFF, 0x0000, 0x0000, 0x0000, 0x801F,
	0x801F, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0xBFFF, 0x0000, 0x0000, 0x801F,
	0x801F, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0xBFFF, 0x0000, 0x801F,
	0x801F, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0xBFFF, 0x801F,
	0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F, 0x801F,
};

// NBG0's characters, one 32-bit word per row of 8 dots, 4 bits a dot, the leftmost dot in the top
// nibble. Character 0 is all transparent (dot 0); character 1 a border of dot 1 and diagonals of dot 2.
static const uint32_t scene_nbg0_cells[] = {
	0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	0x11111111, 0x10200201, 0x12002001, 0x10020021, 0x10200201, 0x12002001, 0x10020021, 0x11111111,
};

// NBG0's map: a checkerboard of the two characters.
static const uint16_t scene_nbg0_map[] = {
	0, 1, 0, 1,
	1, 0, 1, 0,
	0, 1, 0, 1,
	1, 0, 1, 0,
};

// NBG0's 16-colour palette, RGB555 (colour RAM mode 0): dot 1 yellow, dot 2 magenta.
static const uint16_t scene_nbg0_palette[] = {
	0x0000, 0x03FF, 0x7C1F, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
	0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
};

// NBG1's characters: character 0 all transparent, character 1 rows of dot 3 and dot 4.
static const uint32_t scene_nbg1_cells[] = {
	0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	0x33333333, 0x44444444, 0x33333333, 0x44444444, 0x33333333, 0x44444444, 0x33333333, 0x44444444,
};

// NBG1's map: three cells of character 1 and one transparent, where the back screen shows.
static const uint16_t scene_nbg1_map[] = {
	1, 1,
	1, 0,
};

// NBG1's 16-colour palette: dot 3 blue, dot 4 green.
static const uint16_t scene_nbg1_palette[] = {
	0x0000, 0x0000, 0x0000, 0x7E00, 0x43E0, 0x0000, 0x0000, 0x0000,
	0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
};

#endif /* !SCENE_H */
