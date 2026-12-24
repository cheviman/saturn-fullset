/**
 *    Name:         portal.h
 *    Description:  The scene and the record of the test of what a portal does with the faces that cross its sides
 *                  (#1016): a wall of textured squares seen through an opening, drawn whole, in the VDP1's user
 *                  clipping and already cut. The one source for portal.c and portal.py.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: a portal all of whose faces are left out, and a command in one, #1021)
 *    Author:       Sebastian Toyos
 */

#ifndef MIC3D_PORTAL_H
#define MIC3D_PORTAL_H

// The wall, square to the view at PORTAL_DEPTH units: PORTAL_COLUMNS by PORTAL_ROWS squares of PORTAL_SIDE units about
// the axis, a texture each. At 320 dots and 90 degrees a unit there is 10 dots.
#define PORTAL_COLUMNS		8
#define PORTAL_ROWS		6
#define PORTAL_SIDE		4
#define PORTAL_DEPTH		16
#define PORTAL_FACES		(PORTAL_COLUMNS * PORTAL_ROWS)
#define PORTAL_POINTS		((PORTAL_COLUMNS + 1) * (PORTAL_ROWS + 1))
// The opening, at half the wall's depth, frames these units of it each way from the axis: 4 squares by 4, the 12 round
// the sides crossing them.
#define PORTAL_HALF_WIDTH	7
#define PORTAL_HALF_HEIGHT	5
#define PORTAL_CROSSING		12
#define PORTAL_SEEN		16
// The squares of floor of the last two ways, as many as cross the opening's sides: PORTAL_FLOOR_SIDE units deep.
#define PORTAL_FLOOR_SIDE	8

// What each frame draws.
//	PORTAL_WAY_WHOLE	the wall in the portal, RENDER_CULL_PORTAL_FACES off
//	PORTAL_WAY_CLIP		the wall in the portal, with it
//	PORTAL_WAY_CUT		no portal: the squares seen, the program's own points at the opening's sides, the least a
//				cut would draw
//	PORTAL_WAY_AHEAD	the floor, whole
//	PORTAL_WAY_NEAR		the floor across the near plane, so that every square is cut by it: what libmic3d takes
//				to cut a face at one plane of the four of an opening
//	PORTAL_WAY_OUTSIDE	in the portal, the wall's first square alone, which doesn't show in it: the whole wall's
//				sphere does, so libmic3d has every command of the frame to leave out
//	PORTAL_WAY_COMMAND	the same and a polygon of the program's, PORTAL_COMMAND_X by _Y dots each way
// Each with the master alone, and with the work split.
#define PORTAL_WAY_WHOLE	0
#define PORTAL_WAY_CLIP		1
#define PORTAL_WAY_CUT		2
#define PORTAL_WAY_AHEAD	3
#define PORTAL_WAY_NEAR		4
#define PORTAL_WAY_OUTSIDE	5
#define PORTAL_WAY_COMMAND	6
#define PORTAL_WAYS		7
#define PORTAL_CPUS		2
#define PORTAL_COMMAND_X	100
#define PORTAL_COMMAND_Y	20
#define PORTAL_FRAMES		4

// VDP1 VRAM, in Janus's default texture partition.
#define PORTAL_TEXTURE_VRAM	0x10000
#define PORTAL_TEXTURE_SIDE	32

// The record, in VDP2 VRAM bank B0, longwords: for each way and CPUs, of the last of PORTAL_FRAMES frames, the master's
// ticks, the commands, the VDP1's ticks with perf_meter's mark over PORTAL_MARK_SHIFT, the picture's hash inside the
// opening, and the dots drawn outside it.
#define PORTAL_RECORD_OFFSET	0x40000
#define PORTAL_W_DONE		0
#define PORTAL_W_CLOCK		1
#define PORTAL_W_CLOCK_DIV	2
#define PORTAL_W_ROWS		4
#define PORTAL_ROW_WORDS	5
#define PORTAL_ROW_MASTER	0
#define PORTAL_ROW_COMMANDS	1
#define PORTAL_ROW_VDP1		2
#define PORTAL_ROW_INSIDE	3
#define PORTAL_ROW_OUTSIDE	4
#define PORTAL_MARK_SHIFT	28
#define PORTAL_DONE		0x504F5254UL	/* "PORT" */

#endif /* !MIC3D_PORTAL_H */
