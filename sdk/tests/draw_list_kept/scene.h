/**
 *    Name:         scene.h
 *    Description:  What the kept run test (#1144) draws: main.c's constants, which draw_list_kept.py reads with
 *                  chipcheck.read_scene.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DRAW_LIST_KEPT_SCENE_H
#define DRAW_LIST_KEPT_SCENE_H

// The display: 320x224, not interlaced.
#define SCENE_WIDTH		320
#define SCENE_HEIGHT		224

// The plane the run shows a part of: SCENE_PLANE_WIDTH dots a line of colour mode 5 (RGB, ST-013-R3 §6.4, p. 99),
// SCENE_LINES lines, its lines one after another, as a port's window drawn into VDP1 VRAM. Each line is shown by
// SCENE_PIECES sprites of SCENE_PIECE_WIDTH x 1 dots, so a piece starts on 20H bytes (§6.5, p. 103).
#define SCENE_PLANE_WIDTH	192
#define SCENE_PIECE_WIDTH	64
#define SCENE_PIECES		3
#define SCENE_LINES		224

// The run's tables: the pieces and a polyline around them.
#define SCENE_KEPT_TABLES	673

// The run's sprites' CMDPMOD (§6.3, p. 79): user clipping with the inside drawn (Clip 1, Cmod 0), ECD 1 (no end
// codes), SPD 0 (0000H is transparent), colour mode 5, replace.
#define SCENE_PMOD		0x04A8

// Every SCENE_HOLE-th column of the plane is 0000H, so what is farther than the run shows through it.
#define SCENE_HOLE		8

// The polyline around the pieces: white.
#define SCENE_EDGE_COLOR	0xFFFF

// Where the run lies, its upper-left corner in local coordinates, as the program writes it: at frame 0, again at
// frame SCENE_MOVE_1 and again at frame SCENE_MOVE_2, so both of its places are written, and the last one stays.
#define SCENE_MOVE_1		4
#define SCENE_MOVE_2		8
#define SCENE_X0		0
#define SCENE_Y0		0
#define SCENE_X1		40
#define SCENE_Y1		8
#define SCENE_X2		8
#define SCENE_Y2		-6

// The depths: the run at SCENE_DEPTH_RUN among the frame's sprites, some farther, some nearer, one of the same depth
// added before it and one after it.
#define SCENE_DEPTH_RUN		10

// The second window: the run is added to it too, clipped by its user clip and moved by its local coordinates.
#define SCENE_CLIP_ULX		200
#define SCENE_CLIP_ULY		60
#define SCENE_CLIP_LRX		311
#define SCENE_CLIP_LRY		179
#define SCENE_LOCAL_X		150
#define SCENE_LOCAL_Y		20

// Where the program leaves its words, in VDP1 VRAM's last bytes (the lookup table region's end, which the program
// doesn't use): the magic, the run's VDP1 VRAM address / 8 of each place, the tables the run holds, the calls
// refused, and the FRT ticks (CPU clock / 32: at / 8 the list one by one goes past the 16 bits) of the frame's list and
// of writing the run again.
#define SCENE_RESULT_VRAM	0x7FFE0
#define SCENE_RESULT_MAGIC	0x4B50

// The back screen: blue 16.
#define SCENE_BACK_COLOR	0xC000

#endif /* DRAW_LIST_KEPT_SCENE_H */
