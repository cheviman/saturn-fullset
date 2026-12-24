/**
 *    Name:         mult_timing_test.h
 *    Description:  The multiplier's timing disc's values (#954), for main.c, loops.sx and sdk/tests/mult_timing.py, which
 *                  reads this file: the kernels, their fixed states and the record in VDP2 VRAM.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MULT_TIMING_TEST_H
#define MULT_TIMING_TEST_H

#define MT_VERSION		1

// The SH7604 gives MAC.L 3 states and DMULS.L 2, and up to 4 "when there is contention with preceding or following
// instructions" (hardware manual, table 2.13 p. 36 and its note): the multiplier goes on after the instruction, and what
// needs it, or its registers, waits. What isn't known is how much of that time other instructions can use.
//
// A kernel is MT_UNITS units in a loop, each a multiplication, then GAP instructions that don't use the multiplier
// (ADD #imm,Rn, 1 state), then in the STS rows an STS MACL,Rn, which reads the result. Its control is the same loop
// with a NOP (1 state) in each multiplication's place, so the instructions are at the same addresses. What the
// multiplication takes is then
//     1 + (kernel's cycles - control's cycles) / (iterations * MT_UNITS)
// and the overlap shows as that number falling as GAP grows. Code and data are in the cache, so nothing is on the bus.
#define MT_UNITS		8
#define MT_GAPS			4	// 0, 1, 2 and 3 other instructions

// The rows. A MAC.L reads two longwords and the SH-2 fetches its code by longwords, so where it lies counts: a
// MAC.L at 4n + 2 meets a fetch (#75). MT_MAC starts at 4n, and with an even gap, whose units are 2 or 6 bytes, half of
// them are at 4n + 2; MT_MAC_ODD starts at 4n + 2, so with an odd gap all of them are.
#define MT_MAC			0
#define MT_MAC_ODD		1
#define MT_MAC_STS		2
#define MT_DMULS		3
#define MT_DMULS_STS		4
#define MT_ROWS			5

// The loop's own states, which the control has too: DT 1, two ADD that rewind the MAC.L's pointers 2, NOP 1, BF/S
// taken 2 and the NOP in its slot 1; the ODD row has one NOP more.
#define MT_FRAME_STATES		7
// What a unit's MAC.L moves each pointer by in an iteration: MT_UNITS longwords.
#define MT_REWIND		32

// N and 2N iterations are timed and subtracted, which takes out the call and the counter's own cycles (#117). The
// longest kernel, some 80 cycles an iteration, is 40,000 ticks of 8 cycles at 2N, under the FRT's 65,536.
#define MT_ITERATIONS		2000

// ---------- The record ----------
// 32-bit words, big-endian, at the start of VDP2 VRAM, where --dump writes them as vdp2-vram.bin.
#define MT_MAGIC		0x4D554C54UL	// "MULT"
#define MT_DONE			0x444F4E45UL	// "DONE", written last
#define MT_W_MAGIC		0
#define MT_W_DONE		1
#define MT_W_VERSION		2
#define MT_W_ITERATIONS		3
// Then for each row and gap: the kernel's ticks at N and 2N and its control's.
#define MT_W_TICKS		8
#define MT_TICKS_WORDS		4
#define MT_T_KERNEL		0
#define MT_T_CONTROL		2

#endif /* !MULT_TIMING_TEST_H */
