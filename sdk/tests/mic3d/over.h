/**
 *    Name:         over.h
 *    Description:  The scene and the record of the test of the program's commands over the scene and under it (#1145).
 *                  The one source for over.c and over.py.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MIC3D_OVER_H
#define MIC3D_OVER_H

// What the disc draws (MIC3D_OVER_CASE).
//	OVER_CASE_CALLS		the background and the HUD by render_cmdts_under_insert and render_cmdts_over_insert, two
//				calls each, the HUD's before the meshes and the background's after them
//	OVER_CASE_CONTROL	the same with the HUD by render_cmdt_nocheck_insert at the near face's depth, after the
//				meshes: over.py's check must fail on it
//	OVER_CASE_ALONE		the background and the HUD and no mesh, after the cost of a command is timed
//	OVER_CASE_PORTAL	OVER_CASE_CALLS with the meshes in a portal, and the calls made inside it too
#define OVER_CASE_CALLS		0
#define OVER_CASE_CONTROL	1
#define OVER_CASE_ALONE		2
#define OVER_CASE_PORTAL	3

#define OVER_SORT_LISTS		8

// The screen, 320x224 dots, and its view distance in units at 90 degrees: a point x units right of the axis at a depth
// of z units is x * OVER_VIEW_DISTANCE / z dots right of the middle.
#define OVER_WIDTH		320
#define OVER_HEIGHT		224
#define OVER_VIEW_DISTANCE	160

// Each rectangle's half sides or left, top, right and bottom, in dots from the screen's middle, and its colour.
// The far face, at a depth past the far level (320 units) by less than a sort list, goes to the last list.
#define OVER_FAR_DEPTH		321
#define OVER_FAR_X		100
#define OVER_FAR_Y		70
#define OVER_FAR_COLOR		0x801F
// The near face, at 1 unit, goes to list 0, where a face cut at the near plane does.
#define OVER_NEAR_DEPTH		1
#define OVER_NEAR_X		50
#define OVER_NEAR_Y		30
#define OVER_NEAR_COLOR		0x83E0

// The background: one rectangle a call, the second over the first's left part.
#define OVER_UNDER_COUNT	2
// The HUD: the first call's two, the second over the first; then the second call's one, over the second.
#define OVER_HUD_COUNT		3
#define OVER_HUD_FIRST		2

// The portal's opening, a rectangle of these half sides in dots, nearer than the near face. Both faces cross it, and the
// background and the HUD reach past it.
#define OVER_PORTAL_X		80
#define OVER_PORTAL_Y		24

// The commands timed by OVER_CASE_ALONE.
#define OVER_COST_COUNT		256

// The record, in VDP2 VRAM bank B0, longwords: the sort lists with a command before render_end, one bit a list, the
// commands of the frame, and, of OVER_CASE_ALONE, the ticks of OVER_COST_COUNT commands by render_cmdts_over_insert and
// by a plain copy of their tables.
#define OVER_RECORD_OFFSET	0x40000
#define OVER_W_DONE		0
#define OVER_W_LISTS		1
#define OVER_W_COMMANDS		2
#define OVER_W_INSERT_TICKS	3
#define OVER_W_COPY_TICKS	4
#define OVER_DONE		0x4F564552	/* "OVER" */

// left, top, right, bottom, colour.
#define OVER_RECT_FIELDS	5

static const int32_t scene_under[] = {
	-150, -100,  150,  100, 0x8294,
	-150,  -90, -110,   90, 0xD008
};

static const int32_t scene_hud[] = {
	 -40,  -20,   40,   20, 0xFFFF,
	  20,  -10,   60,   40, 0x83FF,
	  40,    0,   70,   25, 0xFC1F
};

#endif /* !MIC3D_OVER_H */
