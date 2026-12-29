/**
 *    Name:         runs.h
 *    Description:  The scene and the record of the test of a run of the program's commands at one depth (#1145). The
 *                  one source for runs.c and runs.py.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MIC3D_RUNS_H
#define MIC3D_RUNS_H

// What the disc draws (MIC3D_RUNS_CASE).
//	RUNS_CASE_ORDER		the HUD by render_cmdts_take at the near depth before the meshes, and after them the
//				figure by render_cmdts_insert at its depth and the background at the far one
//	RUNS_CASE_CONTROL	the runs in the other order: the background before the meshes and the HUD after them;
//				runs.py's check must fail on it
//	RUNS_CASE_ALONE		the three runs and no mesh, after the cost of a command is timed
//	RUNS_CASE_PORTAL	RUNS_CASE_ORDER in a portal, whose window cuts the faces and the runs
#define RUNS_CASE_ORDER		0
#define RUNS_CASE_CONTROL	1
#define RUNS_CASE_ALONE		2
#define RUNS_CASE_PORTAL	3

#define RUNS_SORT_LISTS		8

// The screen, 320x224 dots, and its view distance in units at 90 degrees: a point x units right of the axis at a depth
// of z units is x * RUNS_VIEW_DISTANCE / z dots right of the middle.
#define RUNS_WIDTH		320
#define RUNS_HEIGHT		224
#define RUNS_VIEW_DISTANCE	160

// Each rectangle's half sides or left, top, right and bottom, in dots from the screen's middle, and its colour.
// The far face, at a depth past the far level (320 units) by less than a sort list, goes to the last list.
#define RUNS_FAR_DEPTH		321
#define RUNS_FAR_X		100
#define RUNS_FAR_Y		70
#define RUNS_FAR_COLOR		0x801F
// The near face, at 1 unit, goes to list 0, where a face cut at the near plane does.
#define RUNS_NEAR_DEPTH		1
#define RUNS_NEAR_X		50
#define RUNS_NEAR_Y		30
#define RUNS_NEAR_COLOR		0x83E0

// The figure's depth, between the faces': over the far one and under the near one.
#define RUNS_FIGURE_DEPTH	100

// Each run's rectangles, in the order they are drawn: the background's and the figure's two, the second over the first,
// and the HUD's three, each over the one before.
#define RUNS_BACK_COUNT		2
#define RUNS_FIGURE_COUNT	2
#define RUNS_HUD_COUNT		3

// The portal's opening, a rectangle of these half sides in dots, nearer than the near face. Both faces cross it, and the
// runs reach past it.
#define RUNS_PORTAL_X		80
#define RUNS_PORTAL_Y		24

// The commands timed by RUNS_CASE_ALONE.
#define RUNS_COST_COUNT		256

// The record, in VDP2 VRAM bank B0, longwords: the sort lists with a command before render_end, one bit a list, the
// commands of the frame, and, of RUNS_CASE_ALONE, the ticks of RUNS_COST_COUNT commands by render_cmdt_nocheck_insert,
// by render_cmdts_insert and by render_cmdts_take with each table copied by the program.
#define RUNS_RECORD_OFFSET	0x40000
#define RUNS_W_DONE		0
#define RUNS_W_LISTS		1
#define RUNS_W_COMMANDS		2
#define RUNS_W_SINGLE_TICKS	3
#define RUNS_W_INSERT_TICKS	4
#define RUNS_W_TAKE_TICKS	5
#define RUNS_DONE		0x52554E53	/* "RUNS" */

// left, top, right, bottom, colour.
#define RUNS_RECT_FIELDS	5

static const int32_t scene_back[] = {
	-150, -100,  150,  100, 0x8294,
	-150,  -90, -110,   90, 0xD008
};

static const int32_t scene_figure[] = {
	 -90,  -60,  -20,    0, 0xFE00,
	 -70,  -40,    0,   20, 0xA11F
};

static const int32_t scene_hud[] = {
	 -40,  -20,   40,   20, 0xFFFF,
	  20,  -10,   60,   40, 0x83FF,
	  40,    0,   70,   25, 0xFC1F
};

#endif /* !MIC3D_RUNS_H */
