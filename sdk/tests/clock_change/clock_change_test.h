/**
 *    Name:         clock_change_test.h
 *    Description:  The clock change disc's record (#421): what VDP1 VRAM, the VDP1 frame buffer, VDP2 VRAM, colour
 *                  RAM and the VDP1's write-only registers hold after an SMPC CKCHG352, against a control that
 *                  does everything but the command, and what the master sees when it issues NMIREQ (the control)
 *                  and MSHON. Shared by main.c and sdk/tests/clock_change.py, which parses this file.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CLOCK_CHANGE_TEST_H
#define CLOCK_CHANGE_TEST_H

// ---------- The memories ----------
// Each memory is filled before the command with a pattern of its own, word i being (i * CC_PATTERN_STEP) ^ its
// seed, so a word kept where it was, one moved and one cleared tell apart. The frame buffer has two: A in the
// buffer the VDP1 displays, B in the one the CPU sees (the drawn one), so a change of buffers shows too.
#define CC_PATTERN_STEP		0x9E37
#define CC_SEED_VDP1_VRAM	0x1A2B
#define CC_SEED_FB_A		0x3C4D
#define CC_SEED_FB_B		0x5E6F
#define CC_SEED_VDP2_VRAM	0x7A1B
#define CC_SEED_CRAM		0x2C3D

// The memories read after the command (or the control's wait), in this order. CRAM_AS_IS is colour RAM read with
// RAMCTL as the command leaves it, CRAM_MODE_1 the same after RAMCTL's CRMD is set to mode 1 again (the mode it was
// filled in), so a RAMCTL put back to its power-on value doesn't pass for colour RAM lost.
#define CC_MEM_VDP1_VRAM	0
#define CC_MEM_FB		1
#define CC_MEM_VDP2_VRAM	2
#define CC_MEM_CRAM_AS_IS	3
#define CC_MEM_CRAM_MODE_1	4
#define CC_MEMS			5

// ---------- The frame buffer's samples ----------
// The write-only registers are read in two ways: MODR, which shows the settings written to them
// (ST-013-R3, 4.9, p. 57) for TVMR's TVM and VBE and FBCR's FCM, DIL, DIE and EOS; and EWDR, EWLR and EWRR by what
// an erase writes. Before the command they are given values a power on is unlikely to have: EWDR CC_EWDR, the area
// CC_ERASE_* (inside it CC_POINT_IN, outside it the other points). After it, the drawn buffer is sampled at the
// points for CC_PHASE_FIELDS fields with nothing written (phase 1: does the VDP1 change or erase on its own?), then
// FBCR is set to the 1-cycle mode and they are sampled again (phase 2: what the erase writes, and where).
#define CC_EWDR			0x7C1F
// The erase area in the 16 bits a dot frame buffer: X in 8-dot units, the lower right's X3 is "8 times the
// register setting [...] from which 1 is subtracted" (ST-013-R3, 4.4, p. 47).
#define CC_ERASE_X1		1	// dot 8
#define CC_ERASE_Y1		8
#define CC_ERASE_X3		20	// dot 159
#define CC_ERASE_Y3		111
#define CC_POINTS		4
// The points, in dots (x, y) of the 512 x 256 frame buffer: one inside the area, three outside it.
#define CC_POINT_IN_X		64
#define CC_POINT_IN_Y		64
#define CC_POINT_RIGHT_X	240
#define CC_POINT_RIGHT_Y	64
#define CC_POINT_BELOW_X	64
#define CC_POINT_BELOW_Y	180
#define CC_POINT_FAR_X		300
#define CC_POINT_FAR_Y	200
#define CC_PHASE_FIELDS		6
#define CC_PHASES		2

// ---------- The SMPC commands the master issues ----------
#define CC_CMD_NMIREQ		0
#define CC_CMD_MSHON		1
#define CC_CMDS			2

// ---------- The record ----------
// In VDP2 VRAM at CC_RECORD_OFFSET (from VDP2 VRAM's start, as the emulator's dump is), written after VDP2 VRAM is
// put back; 32-bit words, big-endian:
//	CC_W_MAGIC				CC_MAGIC
//	CC_W_CONTROL				1 for the control (no CKCHG), 0 for the clock change
//	CC_W_CKCHG				the FRT ticks from the COMREG write to the NMI (CC_NO_NMI if none came),
//	          + 1				the NMIs taken, and SF read after them
//	CC_W_MODR				MODR before the command, and after it
//	          + 1
//	CC_W_EDSR				EDSR after the command
//	CC_W_MEMS + CC_MEM_WORDS m		memory m: words kept, words of the frame buffer's other pattern (B's
//	          + 1 .. + 5			when A is checked), words zero, words other, the first other's index
//						and its value
//	CC_W_SAMPLES + CC_POINTS (p * CC_PHASE_FIELDS + f) + i
//						phase p, field f: the word at point i
//	CC_W_CMDS + CC_CMD_WORDS c		command c: ticks to its NMI (CC_NO_NMI if none came in CC_CMD_TIMEOUT),
//	          + 1, + 2			NMIs taken, SF after, and 1 once it has been issued
//	          + 3
//	CC_W_DONE				CC_DONE, written last
#define CC_RECORD_OFFSET	0x5C000
#define CC_MAGIC		0x434B4347UL	// "CKCG"
#define CC_DONE			0x444F4E45UL	// "DONE"
#define CC_W_MAGIC		0
#define CC_W_CONTROL		1
#define CC_W_CKCHG		2
#define CC_W_MODR		5
#define CC_W_EDSR		7
#define CC_W_MEMS		8
#define CC_MEM_WORDS		6
#define CC_W_SAMPLES		(CC_W_MEMS + CC_MEM_WORDS * CC_MEMS)
#define CC_W_CMDS		(CC_W_SAMPLES + CC_POINTS * CC_PHASE_FIELDS * CC_PHASES)
#define CC_CMD_WORDS		4
#define CC_W_DONE		(CC_W_CMDS + CC_CMD_WORDS * CC_CMDS)
#define CC_RECORD_WORDS		(CC_W_DONE + 1)

// A command whose NMI doesn't come in this many FRT ticks is given up: at phi/8, 0x400000 ticks are 1.25 s at the
// 320 mode's clock, more than ten times CKCHG's "100 msec +" (ST-169-R1, p. 30).
#define CC_CMD_TIMEOUT		0x400000UL
#define CC_NO_NMI		0xFFFFFFFFUL
// The index a memory with no other word records.
#define CC_NONE			0xFFFFFFFFUL

#endif /* CLOCK_CHANGE_TEST_H */
