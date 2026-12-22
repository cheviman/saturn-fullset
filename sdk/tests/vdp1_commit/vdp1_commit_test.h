/**
 *    Name:         vdp1_commit_test.h
 *    Description:  The VDP1 commit disc's passes and record (#906): a list synced in Janus's variable mode, and a VDP2
 *                  commit asked for 0, 1 or 2 fields after the list has ended, or while a late list still draws, or
 *                  in the render callback; the V blank whose VBLANK-OUT changed the frame buffers, seen by a mark in
 *                  the frame buffer being drawn (sdk/tests/vdp1_change's method, #604). Shared by main.c and
 *                  sdk/tests/vdp1_commit.py, which parses this file.
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     22-12-2026 (#977: the late changes a pass; the render callback's commit may wait a blank)
 *    Author:       Sebastian Toyos
 *
 *    Fields are counted in V-blank-ins from the first pass's: V-blank-in n begins blank n, the V blank whose VBLANK-OUT
 *    ends it, and the field whose display follows. A VDP2 commit asked for in field n is applied by V-blank-in n + 1
 *    (vdp2_sync, #617: one asked for in the render callback, by the V-blank-in that called it). A change of the frame
 *    buffers comes at a VBLANK-OUT (#604) and is seen by the next V-blank-in's read of the mark.
 */

#ifndef VDP1_COMMIT_TEST_H
#define VDP1_COMMIT_TEST_H

// ---------- The passes ----------
// TYPE(name, delay, list, ask): one pass of each type a round, in this order.
//	delay	the V-blank-ins between the list's sync (vdp1_sync) and the program's vdp2_sync(), with CM_ASK_PROGRAM
//	list	CM_LIST_SHORT: one small polygon from line CM_SHORT_LINE, which ends in the same field;
//		CM_LIST_LATE: CM_LATE_POLYGONS polygons of the whole screen from line CM_LATE_LINE, which end in the
//		next field, after the commit's V-blank-in
//	ask	CM_ASK_PROGRAM: the program asks for the commit; CM_ASK_CALLBACK: the render callback does
// D1 and D2 are what #906 is about: the list has ended a field or two before its commit, and Janus's default
// (VDP1_SYNC_CHANGE_DRAWN) changes the buffers before the commit. D0 agrees in both modes, LATE's change comes at the
// first V-blank-in after its draw ends in both. CB's commit is asked for in the V blank, after the pads' read: where
// that is too late for the blank's erase, its change waits for the next blank and Janus counts it as late (#977).
#define CM_LIST_SHORT		0
#define CM_LIST_LATE		1
#define CM_ASK_PROGRAM		0
#define CM_ASK_CALLBACK		1

#define CM_TYPES(TYPE)							\
	TYPE(D0, 0, CM_LIST_SHORT, CM_ASK_PROGRAM)			\
	TYPE(D1, 1, CM_LIST_SHORT, CM_ASK_PROGRAM)			\
	TYPE(D2, 2, CM_LIST_SHORT, CM_ASK_PROGRAM)			\
	TYPE(LATE, 0, CM_LIST_LATE, CM_ASK_PROGRAM)			\
	TYPE(CB, 0, CM_LIST_SHORT, CM_ASK_CALLBACK)

#define CM_TYPE_COUNT		5
#define CM_ROUNDS		3
#define CM_PASS_COUNT		15

// The display line a short list starts at: past the first lines, where ST-013-R3 4.2 (p. 38) keeps the CPU off FBCR.
#define CM_SHORT_LINE		16
// The display line a late list starts at, 40 lines before VBLANK-IN at 240 lines (vdp2/tvmd.h's diagram, #37).
#define CM_LATE_LINE		200
// A late list's polygons, each 320 by 240 in one colour, to draw past the V-blank-in that applies the commit asked for
// at their start: every LATE pass ends in the field after it, its end +2 from the sync, on the native (vdp1_commit.py)
// and on the console (#907: US Model 2, SAROO, 21-12-2026). vdp1_commit.py checks that every LATE pass did end after
// it.
#define CM_LATE_POLYGONS	4
// A sync that hasn't ended in this many V-blank-ins is stuck: the slowest pass here takes 3.
#define CM_STUCK_FIELDS		16

// ---------- The mark ----------
// The 32-bit word of dots 510 and 511 of line 255 of the 512 x 256 frame buffer of 16 bits a dot (ST-013-R3 Table
// 4.2, p. 36), from VDP1_FB(0), the frame buffer being drawn: outside the display of 320 x 240, the system clip that
// keeps the lists' polygons in it and the erase area (vdp1_env_default_set's), so nothing but the CPU writes it.
#define CM_MARK_OFFSET		(((255 * 512) + 510) * 2)
// A different value at every write: the other buffer holds an earlier one, or what was there before the first.
#define CM_MARK_BASE		0x4D4B0000UL

// ---------- The record ----------
// In VDP2 VRAM at CM_RECORD_OFFSET (from VRAM's start, as the native's --dump writes it), vdp1_change's place;
// 32-bit words, big-endian.
#define CM_RECORD_OFFSET	0x5C000
// "VCMT" first and "DONE" last, so a record cut short has no done mark.
#define CM_MAGIC		0x56434D54
#define CM_DONE			0x444F4E45
// What a field that didn't come is recorded as.
#define CM_NONE			0xFFFFFFFF

#define CM_W_MAGIC		0
// The disc's change: VDP1_SYNC_CHANGE_DRAWN (0) on the control disc, VDP1_SYNC_CHANGE_COMMIT (1) on the other.
#define CM_W_CHANGE		1
// The passes whose sync ended.
#define CM_W_PASSES		2
// The render callbacks.
#define CM_W_CALLBACKS		3
// vdp1_sync_change_late_get() after the last pass.
#define CM_W_LATE		4
// The changes the mark saw from the first pass's sync on.
#define CM_W_CHANGES		5
#define CM_W_PASS		6

// Each pass's words, from CM_W_PASS + (CM_PASS_WORDS * pass):
//	P_TYPE		its type's index in CM_TYPES
//	P_SYNC		the field vdp1_sync() was called in
//	P_COMMIT	the V-blank-in that applied its commit (CM_NONE if none was asked for)
//	P_END		the first V-blank-in after its draw ended (the sprite draw end interrupt's field + 1; CM_NONE if none)
//	P_CHANGE	the blank whose VBLANK-OUT changed the frame buffers, the first the mark saw (CM_NONE if none)
//	P_CHANGES	the changes the mark saw from its sync to the next pass's
//	P_LATE		the changes Janus counted as late in the pass (vdp1_sync_change_late_get())
#define CM_P_TYPE		0
#define CM_P_SYNC		1
#define CM_P_COMMIT		2
#define CM_P_END		3
#define CM_P_CHANGE		4
#define CM_P_CHANGES		5
#define CM_P_LATE		6
#define CM_PASS_WORDS		7

#define CM_W_DONE		(CM_W_PASS + (CM_PASS_WORDS * CM_PASS_COUNT))
#define CM_RECORD_WORDS		(CM_W_DONE + 1)

#endif /* !VDP1_COMMIT_TEST_H */
