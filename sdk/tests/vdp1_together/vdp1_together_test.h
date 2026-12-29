/**
 *    Name:         vdp1_together_test.h
 *    Description:  The VDP1 together disc's frames and record (#1147): frames synced in Janus's variable mode, each
 *                  with its VDP2 commit, with lists shorter and longer than a field, and the V blank each commit is
 *                  applied in (vdp2_sync_committed) against the one whose VBLANK-OUT changes the frame buffers (a
 *                  mark in the frame buffer being drawn, sdk/tests/vdp1_change's method, #604). Shared by main.c and
 *                  sdk/tests/vdp1_together.py, which parses this file.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Fields are counted in V-blank-ins from the first frame's: V-blank-in n begins blank n, the V blank whose
 *    VBLANK-OUT ends it. Commits, changes and draw ends are each counted in order, so the k-th of each is frame k's.
 */

#ifndef VDP1_TOGETHER_TEST_H
#define VDP1_TOGETHER_TEST_H

// ---------- The lists ----------
// Polygons of the screen's left half, so that the right half shows the back screen (the last check's).
#define TG_LIST_NONE		0	/* no list: the commit alone */
#define TG_LIST_SHORT		1	/* one polygon of 16 x 16 */
#define TG_LIST_MID		2	/* TG_MID_POLYGONS: under a field */
#define TG_LIST_LONG		3	/* TG_LONG_POLYGONS: over a field */
#define TG_MID_POLYGONS		5
#define TG_LONG_POLYGONS	18

// ---------- What the program does after the frame's vdp1_sync ----------
#define TG_GO_ON		0	/* vdp2_sync, and on to the next frame: the port's pace */
#define TG_WAIT_V2		1	/* vdp2_sync, vdp2_sync_wait */
#define TG_WAIT_V1		2	/* vdp2_sync, vdp1_sync_wait */
#define TG_BUSY			3	/* vdp2_sync, and a loop on vdp2_sync_busy */
#define TG_LATE_ASK		4	/* the list's end waited for, and a field more: vdp2_sync, as today */
#define TG_ASK_FIRST		5	/* vdp2_sync, then vdp1_sync */

// ---------- The frames ----------
// FRAME(name, list, go, line): line is the display line the list starts at, or TG_NO_LINE to start when the last
// frame's change lets the put go.
#define TG_NO_LINE		0

// SH: short lists at a field a frame, where no field may be lost. LO: lists over a field. MI: MID lists started so that
// their end falls around the V-blank-in. NL: no list synced, the commit is today's. The names are five letters at most,
// for the page.
#define TG_FRAMES(FRAME)							\
	FRAME(SH0, TG_LIST_SHORT, TG_GO_ON, TG_NO_LINE)				\
	FRAME(SH1, TG_LIST_SHORT, TG_GO_ON, TG_NO_LINE)				\
	FRAME(SH2, TG_LIST_SHORT, TG_GO_ON, TG_NO_LINE)				\
	FRAME(SH3, TG_LIST_SHORT, TG_GO_ON, TG_NO_LINE)				\
	FRAME(LO0, TG_LIST_LONG, TG_GO_ON, TG_NO_LINE)				\
	FRAME(LO1, TG_LIST_LONG, TG_GO_ON, TG_NO_LINE)				\
	FRAME(SH4, TG_LIST_SHORT, TG_GO_ON, TG_NO_LINE)				\
	FRAME(SH5, TG_LIST_SHORT, TG_GO_ON, TG_NO_LINE)				\
	FRAME(MI0, TG_LIST_MID, TG_GO_ON, 60)					\
	FRAME(MI1, TG_LIST_MID, TG_GO_ON, 100)					\
	FRAME(MI2, TG_LIST_MID, TG_GO_ON, 120)					\
	FRAME(MI3, TG_LIST_MID, TG_GO_ON, 130)					\
	FRAME(MI4, TG_LIST_MID, TG_GO_ON, 140)					\
	FRAME(MI5, TG_LIST_MID, TG_GO_ON, 150)					\
	FRAME(MI6, TG_LIST_MID, TG_GO_ON, 160)					\
	FRAME(MI7, TG_LIST_MID, TG_GO_ON, 170)					\
	FRAME(MI8, TG_LIST_MID, TG_GO_ON, 180)					\
	FRAME(MI9, TG_LIST_MID, TG_GO_ON, 200)					\
	FRAME(MI10, TG_LIST_MID, TG_GO_ON, 220)					\
	FRAME(W2, TG_LIST_LONG, TG_WAIT_V2, 16)					\
	FRAME(W1, TG_LIST_LONG, TG_WAIT_V1, 16)					\
	FRAME(BU, TG_LIST_LONG, TG_BUSY, 16)					\
	FRAME(W2S, TG_LIST_SHORT, TG_WAIT_V2, 16)				\
	FRAME(LA, TG_LIST_SHORT, TG_LATE_ASK, 16)				\
	FRAME(AF, TG_LIST_LONG, TG_ASK_FIRST, 16)				\
	FRAME(NL, TG_LIST_NONE, TG_GO_ON, 16)					\
	FRAME(LO2, TG_LIST_LONG, TG_GO_ON, 200)					\
	FRAME(SH6, TG_LIST_SHORT, TG_GO_ON, TG_NO_LINE)

#define TG_FRAME_COUNT		28

// A wait that hasn't ended in this many V-blank-ins is stuck: the slowest frame here takes 4.
#define TG_STUCK_FIELDS		16

// ---------- The mark ----------
// vdp1_commit_test.h's: a word of the frame buffer outside the display, the clip and the erase area.
#define TG_MARK_OFFSET		(((255 * 512) + 510) * 2)
#define TG_MARK_BASE		0x4D4B0000UL

// ---------- The record ----------
// In VDP2 VRAM at TG_RECORD_OFFSET (from VRAM's start, as the native's --dump writes it); 32-bit words, big-endian.
#define TG_RECORD_OFFSET	0x5C000
// "VTGR" first and "DONE" last, so a record cut short has no done mark.
#define TG_MAGIC		0x56544752
#define TG_DONE			0x444F4E45
// What a field that didn't come is recorded as.
#define TG_NONE			0xFFFFFFFF

#define TG_W_MAGIC		0
// The disc's change: VDP1_SYNC_CHANGE_COMMIT (1) on the control disc, VDP1_SYNC_CHANGE_TOGETHER (2) on the other.
#define TG_W_CHANGE		1
// The frames run.
#define TG_W_FRAMES		2
// The commits applied, the changes the mark saw and the draw ends counted.
#define TG_W_COMMITS		3
#define TG_W_CHANGES		4
#define TG_W_ENDS		5
// vdp1_sync_change_late_get() after the last frame.
#define TG_W_LATE		6
#define TG_W_FRAME		7

// Each frame's words, from TG_W_FRAME + (TG_FRAME_WORDS * frame):
//	F_ASK		the field vdp2_sync() was called in
//	F_END		the first V-blank-in after its draw ended (the sprite draw end's field + 1; TG_NONE with no list)
//	F_COMMIT	the V-blank-in that applied its commit (vdp2_sync_committed)
//	F_CHANGE	the blank whose VBLANK-OUT changed the frame buffers (TG_NONE with no list)
//	F_BUSY		whether vdp2_sync_busy() was true right after vdp2_sync()
//	F_RETURN	the field a wait returned in (TG_WAIT_V2, TG_WAIT_V1, TG_BUSY), else TG_NONE
#define TG_F_ASK		0
#define TG_F_END		1
#define TG_F_COMMIT		2
#define TG_F_CHANGE		3
#define TG_F_BUSY		4
#define TG_F_RETURN		5
#define TG_FRAME_WORDS		6

#define TG_W_DONE		(TG_W_FRAME + (TG_FRAME_WORDS * TG_FRAME_COUNT))
#define TG_RECORD_WORDS		(TG_W_DONE + 1)

// ---------- The last check's picture ----------
// The back screen's colour in the frame whose commit waits, above and below the split line, and the one the program
// writes into the shadow after vdp2_sync(), which only the control shows. RGB1555 components, and the dots read.
#define TG_SPLIT_LINE		120
#define TG_SHOT_X		312
#define TG_SHOT_TOP		40
#define TG_SHOT_BOTTOM		200

#endif /* !VDP1_TOGETHER_TEST_H */
