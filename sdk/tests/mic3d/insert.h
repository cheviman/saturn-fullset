/**
 *    Name:         insert.h
 *    Description:  The commands libmic3d's render_cmdt_insert test inserts (#335): normal sprites, scaled sprites
 *                  (both ways of giving one) and lines whose vertex A is off the screen, each with the vertices its
 *                  command doesn't have set to values that mislead a cull or a turn that reads them, and, as the
 *                  controls, the commands with four vertices in the same places. insert.c inserts them; insert.py
 *                  reads this file, and only this file, and works out from the VDP1 User's Manual what each must
 *                  come out as.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is scene.h's, so chipcheck.py's reader takes it. Coordinates are libmic3d's local ones: 0, 0 at the
 *    screen's centre, the screen x -176..175 and y -112..111.
 */

#ifndef INSERT_H
#define INSERT_H

#include <stdint.h>

// The field of view, the far level and the sort lists, scene.h's: every command is inserted at
// SCENE_DEPTH_Z, in front of the eye and well inside them, so none is culled by its depth.
#define SCENE_FOV_ANGLE 0x4000
#define SCENE_FAR_LEVEL 1
#define SCENE_SORT_LIST_COUNT 32
#define SCENE_DEPTH_Z -20

// The sprites' character: RGB words at the start of Janus's default texture partition (vdp1/vram.h), each
// quarter one colour of scene_quarters (upper left, upper right, lower left, lower right), so the frame says
// which way round each sprite came out.
#define SCENE_CHARACTER_VRAM 0x10000
#define SCENE_CHARACTER_WIDTH 32
#define SCENE_CHARACTER_HEIGHT 16
static const uint16_t scene_quarters[] = {
	0x801F, 0x83E0, 0xFC00, 0xFFFF,
};

// The program's Gouraud table, at Janus's default Gouraud partition: 16 a channel in each entry, which adds
// nothing (VDP1 User's Manual ST-013-R3, Table 5.3, page 64), so a Gouraud sprite shows its character's own
// colours. After it, light_gst_set's pool, filled with SCENE_POOL_FILL first: nothing here needs a table of it.
#define SCENE_GST_VRAM 0x7BFE0
#define SCENE_GST_ENTRY 0xC210
#define SCENE_POOL_VRAM 0x7BFF0
#define SCENE_POOL_COUNT 8
#define SCENE_POOL_FILL 0x5A5A

// CMDPMOD (VDP1 User's Manual ST-013-R3, 6.3): a sprite's, end codes and transparent pixels off (bits 7 and
// 6), colour mode 5 (bits 5-3, RGB); the others', the same two bits and colour mode 0, as Chapter 9 (page 159)
// asks of a part with no texture; and, or'ed in, colour calculation 4, Gouraud.
#define SCENE_SPRITE_PMOD 0x00E8
#define SCENE_PLAIN_PMOD 0x00C0
#define SCENE_GOURAUD_PMOD 0x0004

// The box in the middle of the screen every misleading vertex that is on the screen points into, its left, top,
// width and height: no command is there, so it must show the back screen's colour alone. A sprite or line moved
// to the words of a vertex it doesn't have is drawn there.
#define SCENE_DECOY_X -60
#define SCENE_DECOY_Y -40
#define SCENE_DECOY_WIDTH 120
#define SCENE_DECOY_HEIGHT 80
#define SCENE_BACK_COLOR 0xA000

// The commands, one row each: CMDCTRL (its Comm bits the command, bits 11-8 a scaled sprite's zoom point;
// Table 8.3, page 145, and 6.1, page 73), CMDCOLR (in colour mode 5 a sprite doesn't read it, Table 8.4, page
// 149, so it is the row's own number; the others' colour, each row its own), 1 for Gouraud, 1 when the command
// must be drawn and 0 when it must be culled (insert.py works it out too, and refuses a row it doesn't agree
// with), then the eight words from CMDXA to CMDYD. Table 6.6 (page 105) says which of them each command has:
// a normal sprite A (its size is CMDSIZE's), a scaled sprite A and C, or with a zoom point A, that point, and
// B, the display width; a line A and B. The rest are ignored (8.4, pages 152 to 155).
#define SCENE_COMMAND_FIELDS 12
static const int32_t scene_commands[] = {
	// vertex A past the left side: a normal sprite, the same with every vertex it doesn't have past that side
	// too (reading them culls it), one with Gouraud (turning it takes a table of libmic3d's own), a scaled
	// sprite by two vertices, by a zoom point (centre left, then the centre), a line
	0x0000, 0x0101, 0, 1,  -184, -88,   -20, -30,   10, -30,   10, 0,
	0x0000, 0x0102, 0, 1,  -184, -66,   -400, 0,    -400, 0,   -400, 0,
	0x0000, 0x0103, 1, 1,  -190, -44,   -50, 10,    -20, 10,   -20, 30,
	0x0001, 0x0104, 0, 1,  -208, -22,   30, -30,    -145, 9,   30, 0,
	0x0901, 0x0105, 0, 1,  -190, 28,    47, 23,     0, 0,      20, 20,
	0x0A01, 0x0106, 0, 1,  -180, 56,    47, 15,     0, 0,      20, 20,
	0x0006, 0x83FF, 0, 1,  -200, 72,    -120, 72,   -20, 20,   20, -20,
	// past the left side and the top
	0x0000, 0x0107, 0, 1,  -184, -118,  0, 0,       20, 0,     20, 20,
	// past the top: the same kinds, the zoom point the upper centre
	0x0000, 0x0108, 0, 1,  -140, -116,  0, 0,       20, 0,     30, 20,
	0x0000, 0x0109, 0, 1,  -100, -116,  0, -400,    0, -400,   0, -400,
	0x0001, 0x010A, 0, 1,  -60, -124,   30, 20,     3, -93,    -60, -20,
	0x0601, 0x010B, 0, 1,  40, -124,    47, 31,     20, 0,     0, 10,
	0x0006, 0xFC1F, 0, 1,  80, -130,    80, -90,    -20, 20,   20, -20,
	// past the right side: a zoom point at the sprite's lower right, 300 from its left, which is on the screen;
	// the display width and the two vertices it doesn't have all read as past that side too
	0x0F01, 0x010C, 0, 1,  200, 108,    300, 11,    400, 0,    400, 0,
	// the last dot of a normal sprite 32 wide is its x plus 31: at -207 one column is on the screen, at -208
	// none is
	0x0000, 0x010D, 0, 1,  -207, 106,   -400, 0,    -400, 0,   -400, 0,
	0x0000, 0x010E, 0, 0,  -208, 0,     0, 0,       20, 0,     20, 20,
	// off the screen, with vertices they don't have on it: a scaled sprite by two vertices above it, one by its
	// upper right corner to its left, a line above it
	0x0001, 0x010F, 0, 0,  0, -200,     0, 0,       60, -150,  30, 30,
	0x0701, 0x0110, 0, 0,  -177, 0,     63, 31,     0, 0,      20, 20,
	0x0006, 0xFFE0, 0, 0,  -30, -200,   30, -150,   -20, 20,   20, -20,
	// entirely on the screen, with vertices they don't have off it: their pre-clipping goes off (CMDPMOD bit
	// 11), as it does for a command with four vertices on the screen. The scaled one has A at its lower right,
	// which turns the character both ways (7.5, page 121)
	0x0000, 0x0111, 0, 1,  120, -70,    -400, -400, -400, 0,   0, -400,
	0x0001, 0x0112, 0, 1,  163, 10,     0, 400,     100, -21,  0, 400,
	0x0006, 0x801F, 0, 1,  100, 40,     160, 40,    500, 500,  500, 500,
	// across the right side with A on the screen, and every vertex they don't have on it: their pre-clipping
	// stays as the program has it, on
	0x0000, 0x0113, 0, 1,  160, -40,    0, 0,       0, 0,      0, 0,
	0x0501, 0x0114, 0, 1,  150, 60,     47, 23,     0, 0,      0, 0,
	// the controls, the commands with four vertices, turned as before: a distorted sprite and a polygon, each
	// with A past the left side, then past the top, and a polyline past the top
	0x0002, 0x0115, 0, 1,  -200, 80,    -137, 80,   -137, 91,  -200, 91,
	0x0004, 0xFC00, 0, 1,  -200, 94,    -137, 94,   -137, 104, -200, 104,
	0x0002, 0x0116, 0, 1,  163, -130,   200, -130,  200, -90,  163, -90,
	0x0004, 0x83E0, 0, 1,  90, -130,    120, -130,  120, -90,  90, -90,
	0x0005, 0xFFFF, 0, 1,  130, -130,   160, -130,  160, -90,  130, -90,
};

#endif /* !INSERT_H */
