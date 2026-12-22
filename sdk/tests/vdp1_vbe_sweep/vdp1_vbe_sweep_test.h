/**
 *    Name:         vdp1_vbe_sweep_test.h
 *    Description:  The sweeps and the record of the disc that finds where in the V blank the VDP1 looks at TVMR's VBE
 *                  (#977): one register written a tenth of a line later each time, from line 216 to a few lines into
 *                  the blank, and whether the blank's erase ran. Shared by main.c and sdk/tests/vdp1_vbe_sweep.py,
 *                  which parses this file.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VDP1_VBE_SWEEP_TEST_H
#define VDP1_VBE_SWEEP_TEST_H

// ---------- The sweeps ----------
// SWEEP(name, line, tenths): SW_REPEATS trials in each of `tenths` tenths of a line, from line `line`'s start, evenly
// spread over it, so that the place is known to a few hundredths. Every trial asks for a frame buffer change, which the
// console takes from any write of FBCR before the V blank ends (#604), and each sweep moves one write:
//	SET	FBCR's FCM|FCT at line SW_ARM_LINE, VBE set at the place: #977's question
//	FBCR	VBE set at line SW_ARM_LINE, FCM|FCT at the place: whether the erase needs FBCR by then too
//	CLEAR	both at line SW_ARM_LINE, VBE cleared at the place: whether VBE is looked at once
//	NEVER	VBE at 0 throughout: a control, no trial may erase
//	EARLY	both at line SW_ARM_LINE, VBE written again as it is: a control, every trial erases
#define SW_SWEEPS(SWEEP)					\
	SWEEP(SET, 216, 125)					\
	SWEEP(FBCR, 222, 65)					\
	SWEEP(CLEAR, 222, 65)					\
	SWEEP(NEVER, 222, 2)					\
	SWEEP(EARLY, 222, 2)

#define SW_SWEEP_COUNT		5
// The sweeps' tenths.
#define SW_PLACE_COUNT		259
// Trials a tenth. The even ones latch the counters right before the write, the odd ones right after it, so the write is
// later than what an even one reads and earlier than what an odd one reads.
#define SW_REPEATS		6

#define SW_ARM_LINE		200
// The display's lines, and so the V blank's first.
#define SW_BLANK_LINE		224

// A line's dots from the V counter's step to it, at 320 dots (NTSC and PAL).
#define SW_LINE_DOTS		427
// HCNT's count is a bit up, and reads 1B0H where the V counter steps, 1FFH before the display's first dot (#273 of
// saturn-chevoz): the dots from the step are the count and these, in nine bits.
#define SW_HCNT_STEP_DOTS	0x050
#define SW_HCNT_DOTS_MASK	0x1FF

// ---------- The record ----------
// In VDP2 VRAM at SW_RECORD_OFFSET (from VRAM's start, as the native's --dump writes it), vdp1_change's place; 32-bit
// words, big-endian.
#define SW_RECORD_OFFSET	0x5C000
// "VVBE" first and "DONE" last, so a record cut short has no done mark.
#define SW_MAGIC		0x56564245
#define SW_DONE			0x444F4E45

#define SW_W_MAGIC		0
// Where TVSTAT's VBLANK rises, and its HBLANK after it, earliest and latest of SW_EDGE_FIELDS fields, as (line * 427) +
// dots from the V counter's step. Read by a loop on TVSTAT: each is an access or two late.
#define SW_W_VBLANK_FIRST	1
#define SW_W_VBLANK_LAST	2
#define SW_W_HBLANK_FIRST	3
#define SW_W_HBLANK_LAST	4
#define SW_W_TRIALS		5
#define SW_EDGE_FIELDS		32

// A trial's word, by sweep, tenth and repeat: (result << 20) | (VCNT << 10) | HCNT, the counters its latch gave.
#define SW_T_RESULT_SHIFT	20
#define SW_T_VCNT_SHIFT		10
#define SW_T_COUNTER_MASK	0x3FF
// The buffer that came back had the frame's words as painted; all of them erased; some of them; or something else, a
// change that didn't come or a word that didn't hold.
#define SW_KEPT			0
#define SW_ERASED		1
#define SW_PARTIAL		2
#define SW_BAD			3

#define SW_W_DONE		(SW_W_TRIALS + (SW_PLACE_COUNT * SW_REPEATS))
#define SW_RECORD_WORDS		(SW_W_DONE + 1)

#endif /* !VDP1_VBE_SWEEP_TEST_H */
