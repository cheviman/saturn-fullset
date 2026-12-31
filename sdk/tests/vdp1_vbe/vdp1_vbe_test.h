/**
 *    Name:         vdp1_vbe_test.h
 *    Description:  The phases of the disc that shows where Janus writes the V blank's erase (TVMR's VBE, #977): the
 *                  same short frame in each interval mode and frame buffer change, with the pads read each field, with
 *                  the V-blank-in interrupt held by the program, with a list that ends after its commit, and with the
 *                  commit asked for in the V-blank-in callback. Shared by main.c and sdk/tests/vdp1_vbe.py, which
 *                  parses this file.
 *    Version:      0.3.0
 *    Created:      22-12-2026
 *    Modified:     31-12-2026 (0.3.0: TOP, #1263);
 *                  25-12-2026 (0.2.0: EDGE, #1035)
 *    Author:       Sebastian Toyos
 */

#ifndef VDP1_VBE_TEST_H
#define VDP1_VBE_TEST_H

// PHASE(name, interval, change, list, ask, held, fields, late): VB_FRAMES frames each, in this order.
//	interval	vdp1_sync_interval_set()'s
//	change		vdp1_sync_change_set()'s
//	list		VB_LIST_SHORT: one small polygon, which ends in a line or two; VB_LIST_LATE: VB_LATE_POLYGONS polygons
//			of the whole screen, which end in the next field, after the V-blank-in that applies their commit
//	ask		VB_ASK_NONE: no commit is needed; VB_ASK_SYNC: vdp2_sync() right after vdp1_sync(), with the list
//			drawing; VB_ASK_ENDED: VB_ENDED_LINES lines after it, with the list ended; VB_ASK_CALLBACK: in the
//			V-blank-in callback, which runs after the pads' read; VB_ASK_TOP: around the start of the
//			display's line 0, with the list ended a field before, a step further each frame of VB_TOP_FRAMES
//	held		how many of a frame's V-blank-ins the program holds, from its first: it masks every interrupt from
//			line VB_HOLD_LINE for VB_HOLD_LINES lines, over each. VB_HELD_EDGE: its first, let go a step later each
//			frame of VB_EDGE_FRAMES, from the blank's start on, with the caches purged
//	fields		the fields a frame takes
//	late		the changes a frame that Janus counts as late (vdp1_sync_change_late_get())
//
// What each is for. SYNC, ENDED, HELD: the change held for the commit is asked for in the display, by the sprite draw
// end or by vdp2_sync(), so a held V-blank-in costs nothing. LATE: by the sprite draw end too, a field later. DRAWN:
// the V-blank-in handler's own write, in time with the pads read each field. DRAWNHELD: the handler finds VBE too late
// and leaves the change for the next blank. CAP2, CAP2HELD: with a cap, FCM alone erases a field before, and a late VBE
// needs no wait. FIXED: no VBE at all. CALLBACK: the commit comes after the pads' read, too late for its own blank.
// TOP: the console still takes a change written in some 180 cycles of the display's line 0 for the blank that has just
// ended, which had no erase, and the next blank then erases the buffer on the screen (#1263). It is asked for past
// them, for the next blank, so a frame takes the field it waited for the line in and one more.
// EDGE: the handler starts at every place of the blank's first line around the bound Janus still writes VBE at
// (VDP1_VBE_DOTS), its code in no cache: a change is in time with its erase, or it waits a field and is counted late
// (#1035). How many wait is what the handler takes to get there, so its fields and its late aren't fixed: they are the
// frames and the late ones, and there are some of each kind.
#define VB_LIST_SHORT		0
#define VB_LIST_LATE		1
#define VB_ASK_NONE		0
#define VB_ASK_SYNC		1
#define VB_ASK_ENDED		2
#define VB_ASK_CALLBACK		3
#define VB_ASK_TOP		4

#define VB_PHASES(PHASE)									\
	PHASE(SYNC,      -1, VDP1_SYNC_CHANGE_COMMIT, VB_LIST_SHORT, VB_ASK_SYNC,     0, 1, 0)	\
	PHASE(ENDED,     -1, VDP1_SYNC_CHANGE_COMMIT, VB_LIST_SHORT, VB_ASK_ENDED,    0, 1, 0)	\
	PHASE(HELD,      -1, VDP1_SYNC_CHANGE_COMMIT, VB_LIST_SHORT, VB_ASK_SYNC,     1, 1, 0)	\
	PHASE(LATE,      -1, VDP1_SYNC_CHANGE_COMMIT, VB_LIST_LATE,  VB_ASK_SYNC,     0, 2, 1)	\
	PHASE(CALLBACK,  -1, VDP1_SYNC_CHANGE_COMMIT, VB_LIST_SHORT, VB_ASK_CALLBACK, 0, 2, 1)	\
	PHASE(DRAWN,     -1, VDP1_SYNC_CHANGE_DRAWN,  VB_LIST_SHORT, VB_ASK_NONE,     0, 1, 0)	\
	PHASE(DRAWNHELD, -1, VDP1_SYNC_CHANGE_DRAWN,  VB_LIST_SHORT, VB_ASK_NONE,     1, 2, 1)	\
	PHASE(CAP2,      -2, VDP1_SYNC_CHANGE_DRAWN,  VB_LIST_SHORT, VB_ASK_NONE,     0, 2, 0)	\
	PHASE(CAP2HELD,  -2, VDP1_SYNC_CHANGE_DRAWN,  VB_LIST_SHORT, VB_ASK_NONE,     2, 2, 0)	\
	PHASE(FIXED,      1, VDP1_SYNC_CHANGE_DRAWN,  VB_LIST_SHORT, VB_ASK_NONE,     0, 2, 0)	\
	PHASE(TOP,       -1, VDP1_SYNC_CHANGE_COMMIT, VB_LIST_SHORT, VB_ASK_TOP,      0, 2, 0)	\
	PHASE(EDGE,      -1, VDP1_SYNC_CHANGE_DRAWN,  VB_LIST_SHORT, VB_ASK_NONE,   255, 1, 0)

#define VB_PHASE_COUNT		12
#define VB_FRAMES		12
#define VB_HELD_EDGE		255
// EDGE's frames, and how much later each lets the V-blank-in go, in dots: over 128 dots, from the blank's start. Its
// handler takes some 220 dots to its look at the counters on the native, and the bound is at 270.
#define VB_EDGE_FRAMES		64
#define VB_EDGE_DOTS		2

// The held V-blank-in: from two lines before the display's end (224 lines) to well past the blank's first line.
#define VB_HOLD_LINE		222
#define VB_HOLD_LINES		6
// VB_ASK_ENDED's wait: a polygon of 16 by 16 dots ends in under a line on the native (#428's VDP1 times).
#define VB_ENDED_LINES		8
// TOP's frames, where the first calls vdp2_sync(), in dots before line 0, and how much later each one does. From the
// call to its look at TVSTAT there are some 100 dots on the native, and the look has to fall in line 0's first 8.
#define VB_TOP_FRAMES		64
#define VB_TOP_LEAD_DOTS	160
#define VB_TOP_DOTS		2
// A late list's polygons, 320 by 224 each, started near line 3: about 56 lines each on the native (vdp_sync's
// LATE_POLYGONS), so five end some 60 lines into the next field.
#define VB_LATE_POLYGONS	5

#endif /* !VDP1_VBE_TEST_H */
