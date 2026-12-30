/**
 *    Name:         cue_modes.h
 *    Description:  The faces libmic3d's Gouraud depth cue leaves alone (#1237): the scene cue_modes.c draws and
 *                  cue_modes.py reads. A face of each kind, a column each, in rows that take each way a command is
 *                  written: whole, turned, past the inner guard, as pieces of its character, and a floor cut by the
 *                  near and guard planes; and a wall behind them for the shadows to darken.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is scene.h's, so chipcheck.py's reader takes it. Distances are whole units of libmic3d's world, in front
 *    of the eye positive, screen places dots from the centre, y down.
 */

#ifndef CUE_MODES_H
#define CUE_MODES_H

#define SCENE_FOV_ANGLE 0x4000
#define SCENE_SCREEN_DISTANCE 160
#define SCENE_NEAR_LEVEL 7
#define SCENE_FAR_LEVEL 2
#define SCENE_SORT_LIST_COUNT 256
// The inner guard (#1124): a face with a corner farther from the centre is cut there
#define SCENE_GUARD_DOTS 200
// A face of a texture with pieces is drawn as them when it has a corner nearer than this
#define SCENE_PIECES_DISTANCE 1000

// The depth cue: CUE_COUNT tables at CUE_VRAM, table k's entries the grey 16 - k
#define SCENE_CUE_VRAM 0x10000
#define SCENE_CUE_COUNT 16
#define SCENE_CUE_NEAR 60
#define SCENE_CUE_FAR 260

// The program's Gouraud table, its corners' colours all apart, and light_gst_set's pool
#define SCENE_GST_VRAM 0x14000
#define SCENE_POOL_VRAM 0x13000
#define SCENE_POOL_COUNT 192

// The textures, one a textured kind, each in a block of TEXTURE_BLOCK bytes: its kind is its CMDSRCA's block. A
// character is 8 x 8, its pieces two of 8 x 4, one over the other. The lookup table is after them
#define SCENE_TEXTURE_VRAM 0x20000
#define SCENE_TEXTURE_BLOCK 0x100
#define SCENE_LUT_VRAM 0x21000

// CMDCTRL of a mesh's polygon and of its distorted sprite
#define SCENE_CTRL_POLYGON 0x1004
#define SCENE_CTRL_SPRITE 0x1002
// CMDPMOD (VDP1 User's Manual ST-013-R3, §6.3): SPD and ECD, then what each kind adds
#define SCENE_PMOD 0x00C0
#define SCENE_PMOD_SHADOW 0x0001
#define SCENE_PMOD_HALF_TRANSPARENT 0x0003
#define SCENE_PMOD_GOURAUD 0x0004
#define SCENE_PMOD_MSB_ON 0x8000
#define SCENE_PMOD_BANK16 0x0000
#define SCENE_PMOD_LOOKUP 0x0008
#define SCENE_PMOD_BANK256 0x0020
#define SCENE_PMOD_RGB 0x0028

// The colour bank's entries in colour RAM
#define SCENE_BANK 0x0100

// The kinds, a column each. KIND_TEXTURED's bit says which are sprites: the rest are polygons
#define SCENE_KINDS 13
#define SCENE_KIND_TEXTURED 0x1F08

// Each kind's CMDPMOD and CMDCOLR: a sprite's CMDCOLR is its bank, its lookup table's address over 8 (the lookup
// kind's is put in by the program) or, of an RGB one, nothing the VDP1 reads
static const uint32_t scene_kinds[] = {
	0x00C0, 0xFC00, // 0 a polygon, cued
	0x00C1, 0x801F, // 1 a shadow polygon
	0x00C0, 0x0101, // 2 a polygon of a colour bank
	0x00E8, 0x8001, // 3 an RGB sprite, cued
	0x00C4, 0x0102, // 4 a polygon of a colour bank with the mesh's Gouraud
	0x80C0, 0x8003, // 5 an MSB ON polygon
	0x00C3, 0x83E0, // 6 a half-transparent polygon, cued: with Gouraud shading it is calculation 7
	0x00C4, 0xFFE0, // 7 a polygon with the mesh's Gouraud, cued
	0x00C4, 0x0100, // 8 a sprite of a bank of 16 colours with the mesh's Gouraud
	0x00C8, 0x0000, // 9 a sprite of a lookup table, cued
	0x00E0, 0x0100, // 10 a sprite of a bank of 256 colours
	0x00E9, 0x8002, // 11 a shadow sprite
	0x00EC, 0x8004,  // 12 an RGB sprite with the mesh's Gouraud, cued
};

// The columns, their half width in dots and depth: kind k's is DEPTH_FIRST + DEPTH_STEP k
#define SCENE_COLUMN_LEFT -144
#define SCENE_COLUMN_DX 24
#define SCENE_HALF_DOTS 10
#define SCENE_DEPTH_FIRST 80
#define SCENE_DEPTH_STEP 9

// The rows, top and bottom dots and how much farther than its column's depth. Corner A of the turned row is above the
// screen (turned, not cut), the inner row's also past the inner guard, and the pieces row is on the screen
#define SCENE_ROWS 4
static const int32_t scene_rows[] = {
	-260, -90, 4, // past the inner guard, turned
	-132, -84, 0, // turned
	-70, -46, 0,  // whole
	-36, -8, 0,    // whole: as pieces, a sprite's
};

// The floor, cut by the near plane and, past the sides, by the guard planes: its height under the eye, its far edge's
// depth and its near edge's z, behind the eye. Kind k's is as wide at the far edge as its column
#define SCENE_FLOOR_Y 24
#define SCENE_FLOOR_FAR 100
#define SCENE_FLOOR_NEAR_Z 2

// The wall behind all, cued as any polygon: an RGB background, which shadow and half-transparency need
#define SCENE_WALL_DEPTH 240
#define SCENE_WALL_COLOR 0xD294

#define SCENE_BACK_COLOR 0x8000

#endif /* CUE_MODES_H */
