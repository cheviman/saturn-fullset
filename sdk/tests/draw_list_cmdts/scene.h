/**
 *    Name:         scene.h
 *    Description:  What the program's tables test (#1180) draws: main.c's constants, which draw_list_cmdts.py reads
 *                  with chipcheck.read_scene.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DRAW_LIST_CMDTS_SCENE_H
#define DRAW_LIST_CMDTS_SCENE_H

// The display: 320x224, not interlaced.
#define SCENE_WIDTH		320
#define SCENE_HEIGHT		224

// A model is SCENE_MODEL_TABLES polygons, SCENE_MODEL_COLUMNS a row, SCENE_MODEL_STEP dots apart and
// SCENE_MODEL_SIZE dots a side, so each overlaps its neighbours and the order shows.
#define SCENE_MODEL_TABLES	440
#define SCENE_MODEL_COLUMNS	22
#define SCENE_MODEL_STEP	6
#define SCENE_MODEL_SIZE	9
// The table that sets the local coordinates, moved SCENE_LOCAL_SHIFT dots right of the window's, among the model's:
// what follows it is drawn moved, and what follows the model is not.
#define SCENE_MODEL_LOCAL	200
#define SCENE_LOCAL_SHIFT	20

// The second model is linked: draw position k is element (k * SCENE_LINK_STRIDE) % SCENE_MODEL_TABLES of its array.
// The stride and the count have no common factor.
#define SCENE_LINK_STRIDE	131
// The table number the linked array of the copying disc is made for: any.
#define SCENE_LINK_PLACE	100

// The first window is the display; the second has a user clip and local coordinates of its own.
#define SCENE_CLIP_ULX		100
#define SCENE_CLIP_ULY		60
#define SCENE_CLIP_LRX		299
#define SCENE_CLIP_LRY		199
#define SCENE_LOCAL_X		30
#define SCENE_LOCAL_Y		30

// The depths: the model between a farther polygon and a nearer one.
#define SCENE_DEPTH_FAR		30
#define SCENE_DEPTH_MODEL	10
#define SCENE_DEPTH_NEAR	2
#define SCENE_DEPTH_COUNTER	1
// The control's: the first model over the nearer polygon.
#define SCENE_DEPTH_CONTROL	0

// The tables copied at SCENE_DEPTH_COUNTER in both discs: the way for a few.
#define SCENE_COUNTER_TABLES	6

// The models move at these frames, so both places of a run are written with other words, and the last ones stay.
#define SCENE_MOVE_1		4
#define SCENE_MOVE_2		8

// Where the program leaves its words, in VDP1 VRAM's last bytes: the magic, the refused calls of the run that holds
// too few, and the FRT ticks (CPU clock / 8) of the first model's calls, of the second's, and of the whole list from
// draw_list_begin to draw_list_submit's return, without the wait for the second SH-2.
#define SCENE_RESULT_VRAM	0x7FFE0
#define SCENE_RESULT_MAGIC	0x4D43

// The back screen: blue 16.
#define SCENE_BACK_COLOR	0xC000

#endif /* DRAW_LIST_CMDTS_SCENE_H */
