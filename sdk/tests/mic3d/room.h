/**
 *    Name:         room.h
 *    Description:  The scene and the record of libmic3d's corridor test (#959): a camera going down a textured
 *                  corridor, its floor, walls and ceiling drawn whole, in pieces the program prepared (#147), and in the
 *                  pieces libmic3d picks. The one source for room.c and room.py.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MIC3D_ROOM_H
#define MIC3D_ROOM_H

// The corridor, along -z from 0: ROOM_CELLS cells of ROOM_CELL units, each a square of the floor, one of the ceiling
// and one of each wall, a texture each.
#define ROOM_CELLS		16
#define ROOM_CELL		8
#define ROOM_HALF		4
#define ROOM_FACES		(ROOM_CELLS * 4)
#define ROOM_POINTS		((ROOM_CELLS + 1) * 4)
#define ROOM_TEXTURES		4
#define ROOM_TEXTURE_SIDE	32
#define ROOM_TEXTURE_BYTES	(ROOM_TEXTURE_SIDE * ROOM_TEXTURE_SIDE * 2)

// The camera, off the corridor's axis and turned a little, goes a cell in ROOM_STEPS steps, one a frame.
#define ROOM_STEPS		32

// The ways each step is drawn.
//	ROOM_WAY_WHOLE	render_subdivide_set(RENDER_SUBDIVIDE_NEVER)
//	ROOM_WAY_HAND	tlist_pieces_make, ROOM_HAND_PIECES columns and rows, nearer than ROOM_HAND_DISTANCE: the distance
//			from which room.py's model has no face of the corridor slide over the limit
//	ROOM_WAY_AUTO	render_subdivide_auto_set, with its defaults
#define ROOM_WAY_WHOLE		0
#define ROOM_WAY_HAND		1
#define ROOM_WAY_AUTO		2
#define ROOM_WAYS		3
#define ROOM_HAND_PIECES	4
#define ROOM_HAND_DISTANCE	12

// VDP1 VRAM, in Janus's default texture partition: the textures, the program's copies and libmic3d's.
#define ROOM_TEXTURE_VRAM	0x10000
#define ROOM_HAND_VRAM		0x18000
#define ROOM_AUTO_VRAM		0x20000
#define ROOM_AUTO_BYTES		0x8000

// The record, in VDP2 VRAM bank B0, longwords: the steps done, and for each step and way the master's ticks, the
// commands, the VDP1's ticks with perf_meter's mark over ROOM_MARK_SHIFT, and the copies made.
#define ROOM_RECORD_OFFSET	0x40000
#define ROOM_W_DONE		0
#define ROOM_W_CLOCK		1
#define ROOM_W_CLOCK_DIV	2
#define ROOM_W_ROWS		4
#define ROOM_ROW_WORDS		4
#define ROOM_ROW_MASTER		0
#define ROOM_ROW_COMMANDS	1
#define ROOM_ROW_VDP1		2
#define ROOM_ROW_COPIES		3
#define ROOM_MARK_SHIFT		28
#define ROOM_DONE		0x524F4F4DUL	/* "ROOM" */

#endif /* !MIC3D_ROOM_H */
