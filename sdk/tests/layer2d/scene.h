/**
 *    Name:         scene.h
 *    Description:  The 2D layer test's scene (#119): sprites and shapes through the VDP1 (#120: every colour
 *                  mode, flip, zoom point and colour calculation, each form and shape) and two cell planes on
 *                  the VDP2. main.c draws it; layer2d.py reads this file, and only this file, to work out the
 *                  command list, the VDP2 registers, VRAM, colour RAM and the frame. #121 to #129 extend the
 *                  scene here.
 *    Version:      0.2.0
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

// The VDP1 command list (#120): the layer (draw_list) puts it at table 0 of VDP1 VRAM every frame. Tables
// 0 to 2 are the system clip, the user clip and the local coordinates the layer takes from the display
// mode, so these are the display's; scene_items follow, sorted by depth; the end closes it.
#define SCENE_SYSTEM_CLIP_X 319
#define SCENE_SYSTEM_CLIP_Y 223
#define SCENE_USER_CLIP_X0 0
#define SCENE_USER_CLIP_Y0 0
#define SCENE_USER_CLIP_X1 319
#define SCENE_USER_CLIP_Y1 223
#define SCENE_LOCAL_X 0
#define SCENE_LOCAL_Y 0

// VDP1 VRAM's regions (vdp1_vram_partitions_set): SCENE_CMDT_COUNT command tables after Janus's own table 0,
// so the list can hold table 0 and those (2048), and the texture region starts at SCENE_TEXTURE_VRAM; then
// Janus's default sizes, which put the Gouraud tables and the lookup tables where these say. The layer
// (#121) places the characters in scene order from the texture region's start, each on SCENE_CHAR_BLOCK
// bytes, the lookup tables and the Gouraud tables each from the start of their region.
#define SCENE_CMDT_COUNT 2047
#define SCENE_TEXTURE_VRAM 0x10000
#define SCENE_GOURAUD_VRAM 0x7BFE0
#define SCENE_LUT_VRAM 0x7DFE0
#define SCENE_CHAR_BLOCK 32

// The sprite layer's priority for a sprite pixel (PRISA S0PRIN): above both planes. Every sprite pixel of
// the scene has PR 0 (sprite type 0, bits 15-14), an RGB one and a palette one alike.
#define SCENE_SPRITE_PRIORITY 5

// scene_items: one row of SCENE_ITEM_FIELDS integers a sprite or shape, in the order the program adds
// them. The fields, by their index in the row:
#define SCENE_ITEM_FIELDS 18
#define SCENE_F_KIND 0
#define SCENE_F_DEPTH 1
#define SCENE_F_CHAR 2      // scene_char<N>, -1 for a shape
#define SCENE_F_CM 3        // CMDPMOD colour mode, 0 for a shape
#define SCENE_F_COLOR 4     // colour bank (modes 0, 2-4), lookup table number (mode 1), CMDCOLR (shape)
#define SCENE_F_FLIP 5      // bit 0 horizontal, bit 1 vertical
#define SCENE_F_ZOOM 6      // the CMDCTRL ZP code of a scaled sprite from a zoom point, else 0
#define SCENE_F_X0 7        // points: X0 Y0 X1 Y1 X2 Y2 X3 Y3, as draw_list_sprite_t's points[]
#define SCENE_F_FLAGS 15    // SCENE_FLAG_*
#define SCENE_F_CC 16       // CMDPMOD colour calculation
#define SCENE_F_GOURAUD 17  // scene_gouraud table number, -1 for none
// SCENE_F_KIND: draw_list's forms, then its shapes.
#define SCENE_KIND_NORMAL 0
#define SCENE_KIND_SCALED_ZOOM 1
#define SCENE_KIND_SCALED_CORNERS 2
#define SCENE_KIND_DISTORTED 3
#define SCENE_KIND_POLYGON 4
#define SCENE_KIND_POLYLINE 5
#define SCENE_KIND_LINE 6
// SCENE_F_FLAGS: the CMDPMOD bits set.
#define SCENE_FLAG_SPD 1    // transparent pixel disabled
#define SCENE_FLAG_ECD 2    // end codes disabled
#define SCENE_FLAG_MESH 4
#define SCENE_FLAG_MON 8    // MSB on
#define SCENE_FLAG_PCLP 16  // pre-clipping disabled

// The two pairs of overlapping sprites the controls change (main.c): P (rows 18, 19) with different
// depths, Q (rows 20, 21) with equal ones, added in this order.
// #119's sprite 0, the row the SPRITE_MOVED control moves.
#define SCENE_ROW_S0 6
#define SCENE_ROW_P1 18
#define SCENE_ROW_P2 19
#define SCENE_ROW_Q1 20
#define SCENE_ROW_Q2 21

// The characters: SCENE_CHAR_COUNT of them, each its width and height in dots and its bits a dot (4, 8 or
// 16, the colour modes that read it), its dots row by row in scene_char<N>.
#define SCENE_CHAR_COUNT 4
#define SCENE_CHAR0_WIDTH 16
#define SCENE_CHAR0_HEIGHT 16
#define SCENE_CHAR0_BITS 16
#define SCENE_CHAR1_WIDTH 16
#define SCENE_CHAR1_HEIGHT 16
#define SCENE_CHAR1_BITS 16
#define SCENE_CHAR2_WIDTH 16
#define SCENE_CHAR2_HEIGHT 8
#define SCENE_CHAR2_BITS 4
#define SCENE_CHAR3_WIDTH 16
#define SCENE_CHAR3_HEIGHT 8
#define SCENE_CHAR3_BITS 8
#define SCENE_LUT_COUNT 1
#define SCENE_GOURAUD_COUNT 3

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

// Character 0 (#119's sprite 0), row by row, RGB1555 with the MSB set (the VDP2 shows a sprite pixel with
// the MSB set as RGB, SPCTL SPCLMD 1); 0x0000 is the transparent code. Red border, a yellow diagonal, a
// green block on the left that the horizontal flip puts on the right. No word is 0x7FFF or 0xFFFF, so the
// end code doesn't matter whichever of the two it is.
static const uint16_t scene_char0[] = {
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

// Character 1: four quadrants of one RGB colour each, every channel even (upper left 28,4,2; upper right
// 2,28,6; lower left 4,8,28; lower right 26,26,4), so half-luminance and half-transparency halve whole
// numbers; no transparent or end code word.
static const uint16_t scene_char1[] = {
	0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82,
	0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82,
	0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82,
	0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82,
	0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82,
	0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82,
	0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82,
	0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x889C, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82, 0x9B82,
	0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A,
	0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A,
	0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A,
	0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A,
	0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A,
	0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A,
	0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A,
	0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0xF104, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A, 0x935A,
};

// Character 2: 4 bits a dot, two a byte, the left one in the high nibble. Dot 1 on the left half, dot 2 on
// the right, dot 0 (transparent with SPD 0) in the upper-left 4x4, a 2x2 of dot 3 lower right. No dot 0xF.
static const uint8_t scene_char2[] = {
	0x00, 0x00, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22,
	0x00, 0x00, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22,
	0x00, 0x00, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22,
	0x00, 0x00, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22,
	0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22,
	0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x33, 0x22,
	0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x33, 0x22,
	0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22,
};

// Character 3: 8 bits a dot, the same picture with dots 0x11, 0x22 and 0x33 (below 0x40, so modes 2, 3
// and 4 read the same dot). No dot 0x7F or 0xFF.
static const uint8_t scene_char3[] = {
	0x00, 0x00, 0x00, 0x00, 0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22,
	0x00, 0x00, 0x00, 0x00, 0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22,
	0x00, 0x00, 0x00, 0x00, 0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22,
	0x00, 0x00, 0x00, 0x00, 0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22,
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22,
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22, 0x33, 0x33, 0x22, 0x22,
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22, 0x33, 0x33, 0x22, 0x22,
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22,
};

// Lookup table 0 (mode 1): two palette codes and two RGB words for dots 0 to 3.
static const uint16_t scene_lut0[] = {
	0x02D0, 0xD146, 0x02D2, 0x9A9C, 0x0000, 0x0000, 0x0000, 0x0000,
	0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
};

// The Gouraud tables, four RGB words each, vertices A, B, C and D (VDP1 User's Manual, Table 8.2, p. 141);
// a channel of 0x10 changes nothing. Table 0: R +2, G +2, B -2 on every corner; table 1: R -4, G +4, B 0;
// table 2: A nothing, B R +15, C R and G +15, D G +15.
static const uint16_t scene_gouraud[] = {
	0xBA52, 0xBA52, 0xBA52, 0xBA52,
	0xC28C, 0xC28C, 0xC28C, 0xC28C,
	0xC210, 0xC21F, 0xC3FF, 0xC3F0,
};

// The sprite's palette colours in colour RAM (mode 0, RGB555): pairs of a colour RAM entry, the palette
// code a sprite pixel holds (the colour bank and the dot), and its colour.
static const uint16_t scene_sprite_palette[] = {
	0x2C1, 0x1094, 0x2C2, 0x1284, 0x2C3, 0x5084,
	0x2D0, 0x2318, 0x2D2, 0x6308,
	0x291, 0x6110, 0x2A2, 0x2218, 0x2B3, 0x4308,
	0x211, 0x728C, 0x222, 0x519C, 0x233, 0x3394,
	0x111, 0x1BDE, 0x122, 0x7BC6, 0x133, 0x78DE,
};

// What the program draws, in the order it adds them (SCENE_F_*). The depths: 100 for what overlaps
// nothing; a background 50 and what goes over it 40.
static const int32_t scene_items[] = {
	0, 100, 2, 0, 0x2C0, 2, 0, 8, 8, 0, 0, 0, 0, 0, 0, 2, 0, -1, // 0 E1 mode 0 (colour bank 16), flipped vertically, transparent pixels on, end codes off
	0, 100, 2, 1, 0, 3, 0, 32, 8, 0, 0, 0, 0, 0, 0, 3, 0, -1, // 1 E2 mode 1 (lookup table), flipped both ways, transparent pixels off
	0, 100, 3, 2, 0x280, 0, 0, 56, 8, 0, 0, 0, 0, 0, 0, 6, 0, -1, // 2 E3 mode 2 (colour bank 64), mesh
	0, 100, 3, 3, 0x200, 1, 0, 80, 8, 0, 0, 0, 0, 0, 0, 0, 0, -1, // 3 E4 mode 3 (colour bank 128), flipped horizontally, end codes on
	0, 100, 3, 4, 0x100, 2, 0, 104, 8, 0, 0, 0, 0, 0, 0, 2, 0, -1, // 4 E5 mode 4 (colour bank 256), flipped vertically
	0, 100, 1, 5, 0, 0, 0, 312, 8, 0, 0, 0, 0, 0, 0, 18, 0, -1, // 5 E6 mode 5 (RGB), pre-clipping off, across the system clip's right edge
	0, 100, 0, 5, 0, 1, 0, 100, 60, 0, 0, 0, 0, 0, 0, 2, 0, -1, // 6 S0 #119's sprite 0: RGB, flipped horizontally
	0, 50, 1, 5, 0, 0, 0, 8, 32, 0, 0, 0, 0, 0, 0, 2, 0, -1, // 7 B1 the background K1 shadows
	0, 40, 1, 5, 0, 0, 0, 16, 40, 0, 0, 0, 0, 0, 0, 2, 1, -1, // 8 K1 shadow, half over B1, half over nothing
	0, 50, 1, 5, 0, 0, 0, 40, 32, 0, 0, 0, 0, 0, 0, 2, 0, -1, // 9 B2 the background K2 is half-transparent over
	0, 40, 1, 5, 0, 0, 0, 48, 40, 0, 0, 0, 0, 0, 0, 2, 3, -1, // 10 K2 half-transparency, half over B2
	0, 100, 1, 5, 0, 0, 0, 72, 32, 0, 0, 0, 0, 0, 0, 2, 2, -1, // 11 K3 half-luminance
	0, 100, 1, 5, 0, 0, 0, 96, 32, 0, 0, 0, 0, 0, 0, 2, 4, 0, // 12 K4 Gouraud, table 0 (one correction on every corner)
	0, 50, 1, 5, 0, 0, 0, 120, 32, 0, 0, 0, 0, 0, 0, 2, 0, -1, // 13 B3 the background K5 is over
	0, 40, 1, 5, 0, 0, 0, 128, 40, 0, 0, 0, 0, 0, 0, 2, 7, 1, // 14 K5 Gouraud and half-transparency, table 1, half over B3
	0, 100, 1, 5, 0, 0, 0, 152, 32, 0, 0, 0, 0, 0, 0, 2, 6, 0, // 15 K6 Gouraud and half-luminance, table 0
	0, 50, 2, 0, 0x2C0, 0, 0, 176, 32, 0, 0, 0, 0, 0, 0, 2, 0, -1, // 16 B4 a palette sprite M1 sets the MSB of
	0, 40, 2, 0, 0x2C0, 0, 0, 176, 32, 0, 0, 0, 0, 0, 0, 10, 0, -1, // 17 M1 MSB on over B4, the same character in the same place
	0, 30, 1, 5, 0, 0, 0, 200, 60, 0, 0, 0, 0, 0, 0, 2, 0, -1, // 18 P1 under P2: the larger depth
	0, 20, 0, 5, 0, 0, 0, 208, 64, 0, 0, 0, 0, 0, 0, 2, 0, -1, // 19 P2 over P1
	0, 25, 1, 5, 0, 0, 0, 240, 60, 0, 0, 0, 0, 0, 0, 2, 0, -1, // 20 Q1 the same depth as Q2, added first: under it
	0, 25, 0, 5, 0, 0, 0, 248, 64, 0, 0, 0, 0, 0, 0, 2, 0, -1, // 21 Q2 over Q1
	1, 100, 1, 5, 0, 0, 0x5, 20, 110, 20, 14, 0, 0, 0, 0, 2, 0, -1, // 22 Z0 scaled from zoom point UL (ZP 0x5), 20x14
	1, 100, 1, 5, 0, 0, 0x6, 54, 110, 20, 14, 0, 0, 0, 0, 2, 0, -1, // 23 Z1 scaled from zoom point UC (ZP 0x6), 20x14
	1, 100, 1, 5, 0, 0, 0x7, 88, 110, 20, 14, 0, 0, 0, 0, 2, 0, -1, // 24 Z2 scaled from zoom point UR (ZP 0x7), 20x14
	1, 100, 1, 5, 0, 0, 0x9, 122, 110, 20, 14, 0, 0, 0, 0, 2, 0, -1, // 25 Z3 scaled from zoom point CL (ZP 0x9), 20x14
	1, 100, 1, 5, 0, 0, 0xA, 156, 110, 20, 14, 0, 0, 0, 0, 2, 0, -1, // 26 Z4 scaled from zoom point C (ZP 0xA), 20x14
	1, 100, 1, 5, 0, 0, 0xB, 190, 110, 20, 14, 0, 0, 0, 0, 2, 0, -1, // 27 Z5 scaled from zoom point CR (ZP 0xB), 20x14
	1, 100, 1, 5, 0, 0, 0xD, 224, 110, 20, 14, 0, 0, 0, 0, 2, 0, -1, // 28 Z6 scaled from zoom point LL (ZP 0xD), 20x14
	1, 100, 1, 5, 0, 0, 0xE, 258, 110, 20, 14, 0, 0, 0, 0, 2, 0, -1, // 29 Z7 scaled from zoom point LC (ZP 0xE), 20x14
	1, 100, 1, 5, 0, 0, 0xF, 292, 110, 20, 14, 0, 0, 0, 0, 2, 0, -1, // 30 Z8 scaled from zoom point LR (ZP 0xF), 20x14
	2, 100, 1, 5, 0, 0, 0, 10, 132, 41, 147, 0, 0, 0, 0, 2, 0, -1, // 31 C1 scaled by two corners, twice as wide
	2, 100, 1, 5, 0, 0, 0, 81, 132, 50, 147, 0, 0, 0, 0, 2, 0, -1, // 32 C2 by two corners, A right of C: inverted horizontally
	2, 100, 1, 5, 0, 1, 0, 90, 147, 121, 132, 0, 0, 0, 0, 2, 0, -1, // 33 C3 by two corners, A below C and flipped horizontally
	3, 100, 1, 5, 0, 0, 0, 135, 130, 175, 134, 172, 160, 132, 156, 2, 0, -1, // 34 D1 distorted
	3, 100, 1, 5, 0, 2, 0, 185, 130, 225, 130, 232, 158, 180, 158, 2, 0, -1, // 35 D2 distorted, flipped vertically
	4, 60, -1, 0, 0x9294, 0, 0, 10, 170, 40, 170, 40, 190, 10, 190, 0, 0, -1, // 36 G1 polygon, RGB, under G7
	4, 100, -1, 0, 0xB18C, 0, 0, 50, 170, 90, 170, 90, 200, 50, 200, 0, 4, 2, // 37 G2 polygon, Gouraud table 2 (a different correction on each corner)
	4, 100, -1, 0, 0x02C1, 0, 0, 100, 170, 130, 170, 130, 190, 100, 190, 4, 0, -1, // 38 G3 polygon, a colour bank code, mesh
	5, 100, -1, 0, 0xF09C, 0, 0, 140, 170, 170, 170, 170, 190, 140, 190, 0, 0, -1, // 39 G4 polyline
	6, 100, -1, 0, 0xF384, 0, 0, 180, 175, 220, 175, 0, 0, 0, 0, 0, 0, -1, // 40 G5 line, horizontal
	6, 100, -1, 0, 0xF39C, 0, 0, 180, 185, 220, 210, 0, 0, 0, 0, 0, 2, -1, // 41 G6 line, diagonal, half-luminance
	4, 55, -1, 0, 0xF084, 0, 0, 25, 180, 45, 180, 45, 210, 25, 210, 0, 3, -1, // 42 G7 polygon, half-transparency, half over G1
};

#endif /* !SCENE_H */
