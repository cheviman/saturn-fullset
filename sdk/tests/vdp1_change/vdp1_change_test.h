/**
 *    Name:         vdp1_change_test.h
 *    Description:  The VDP1 change disc's write points and record (#554, #604, #593): where in a field a write of
 *                  FBCR's FCM and FCT reaches the frame buffer change, and when that change comes, timed by EDSR's
 *                  CEF and, apart from CEF, by a mark left in the frame buffer being drawn. Shared by main.c and
 *                  sdk/tests/vdp1_change.py, which parses this file.
 *    Version:      0.1.0
 *    Created:      10-12-2026
 *    Modified:     10-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VDP1_CHANGE_TEST_H
#define VDP1_CHANGE_TEST_H

// ---------- The write points ----------
// POINT(name, kind, value): where each trial writes FBCR = FCM|FCT.
//	VC_KIND_LINE	at the start of display line value (VCNT, ST-058-R2 p. 24), the display of 224 lines (main.c)
//	VC_KIND_BLANK	value lines into the V blank: VBLANK-IN, then value H-blank-ins (TVSTAT's VBLANK and HBLANK,
//			ST-058-R2 p. 21)
// L8 is the manual's way: written in the display, after VBLANK-OUT and past the first line, where ST-013-R3 4.2
// (p. 38) asks for it; L0 is inside the line the same page forbids FBCR an access in (from the first H-blank-in after
// VBLANK-OUT to the next one), and L1 right after it. A point before main.c's PLOT_LINE is written in the field after
// the list's. B0 to B38 sweep the V blank, which on NTSC is 263 - 224 = 39 lines (ST-013-R3 Table 4.4, p. 47):
// Janus's variable mode wrote at about B0 to B1 (#554's O-554).
#define VC_KIND_LINE		0
#define VC_KIND_BLANK		1

#define VC_POINTS(POINT)					\
	POINT(L0, VC_KIND_LINE, 0)				\
	POINT(L1, VC_KIND_LINE, 1)				\
	POINT(L8, VC_KIND_LINE, 8)				\
	POINT(L100, VC_KIND_LINE, 100)				\
	POINT(L200, VC_KIND_LINE, 200)				\
	POINT(L216, VC_KIND_LINE, 216)				\
	POINT(L220, VC_KIND_LINE, 220)				\
	POINT(L222, VC_KIND_LINE, 222)				\
	POINT(L223, VC_KIND_LINE, 223)				\
	POINT(B0, VC_KIND_BLANK, 0)				\
	POINT(B1, VC_KIND_BLANK, 1)				\
	POINT(B2, VC_KIND_BLANK, 2)				\
	POINT(B4, VC_KIND_BLANK, 4)				\
	POINT(B8, VC_KIND_BLANK, 8)				\
	POINT(B16, VC_KIND_BLANK, 16)				\
	POINT(B24, VC_KIND_BLANK, 24)				\
	POINT(B32, VC_KIND_BLANK, 32)				\
	POINT(B36, VC_KIND_BLANK, 36)				\
	POINT(B38, VC_KIND_BLANK, 38)

#define VC_POINT_COUNT		19
// The trials at each point.
#define VC_REPEATS		8

// ---------- A position in time ----------
// Where a change was first seen, counted from the write: the V-blank edges since it and the H-blank-ins since the last
// of them. (edges << 16) | (kind << 12) | lines, kind VC_EDGE_IN or VC_EDGE_OUT the last edge's; VC_NONE when the
// change wasn't seen by VC_TIMEOUT_INS VBLANK-INs after the write. Positions in this form sort in time.
#define VC_POS_EDGES_SHIFT	16
#define VC_POS_KIND_SHIFT	12
#define VC_POS_LINES_MASK	0x0FFF
#define VC_EDGE_NONE		0
#define VC_EDGE_IN		1
#define VC_EDGE_OUT		2
#define VC_NONE			0xFFFFFFFF
// Two fields: a change that hasn't come by then has been missed twice.
#define VC_TIMEOUT_INS		3

// ---------- The record ----------
// In VDP2 VRAM at VC_RECORD_OFFSET (from VRAM's start, as the native's --dump writes it), vdp1_timing's place
// (vdp1_timing_test.h); 32-bit words, big-endian.
#define VC_RECORD_OFFSET	0x5C000
// "VCHG", first, and "DONE" last, so a record cut short has no done mark.
#define VC_MAGIC		0x56434847
#define VC_DONE			0x444F4E45

#define VC_W_MAGIC		0
// 1 on the control disc, whose trials never write FBCR.
#define VC_W_CONTROL		1
// The V blank, measured once before the trials: its H-blank-ins, and VCNT at the first read after each edge.
#define VC_W_BLANK_LINES	2
#define VC_W_VCNT_AT_IN		3
#define VC_W_VCNT_AT_OUT	4
#define VC_W_TRIALS		5

// A trial's words.
// VCNT read right after the write.
#define VC_T_WRITE_VCNT		0
// EDSR right before the write: CEF 1, the list ended.
#define VC_T_EDSR_BEFORE	1
// The position and VCNT of the first read with CEF 0 (the change clears CEF and copies it to BEF, ST-013-R3 4.6,
// p. 52), and EDSR there.
#define VC_T_CEF_POS		2
#define VC_T_CEF_VCNT		3
#define VC_T_CEF_EDSR		4
// The position and VCNT of the first read of the mark's word that gives something else: the CPU reaches the frame
// buffer being drawn only (4.2, p. 38), so after the change it reads the other one.
#define VC_T_MARK_POS		5
#define VC_T_MARK_VCNT		6
// VC_FLAG_*.
#define VC_T_FLAGS		7
#define VC_TRIAL_WORDS		8

// The mark read back as written before the write: the word is in the frame buffer being drawn.
#define VC_FLAG_MARK_OK		0x01
// The write point came: a blank point past the blank's end never does, and the trial writes nothing.
#define VC_FLAG_REACHED		0x02
// The list ended (CEF 1) before the write.
#define VC_FLAG_LIST_ENDED	0x04

#define VC_W_DONE		(VC_W_TRIALS + VC_TRIAL_WORDS * VC_POINT_COUNT * VC_REPEATS)
#define VC_RECORD_WORDS		(VC_W_DONE + 1)

#endif /* VDP1_CHANGE_TEST_H */
