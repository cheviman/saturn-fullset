/**
 *    Name:         mult_timing_test.h
 *    Description:  The multiplier's timing disc's values (#954), for main.c, loops.sx and sdk/tests/mult_timing.py, which
 *                  reads this file: the kernels, their fixed states and the record in VDP2 VRAM.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MULT_TIMING_TEST_H
#define MULT_TIMING_TEST_H

#define MT_VERSION		2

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
// 0.2.0: MULS.W, MULU.W, MUL.L and MAC.W (cheviman/saturn-chevoz#326), and the reads of MACH (#327).
#define MT_MULS			5
#define MT_MULS_STS		6
#define MT_MULU_STS		7
#define MT_MULL			8
#define MT_MULL_STS		9
#define MT_MACW			10
#define MT_MACW_STS		11
#define MT_MAC_STH		12
#define MT_DMULS_STH		13
#define MT_ROWS			14
#define MT_REWIND_W		16	// MAC.W moves each pointer by MT_UNITS words

// ---------- The load-use state (cheviman/saturn-chevoz#211) ----------
// SH7604 hardware manual p.32, note 2: an instruction that uses the register the load just wrote takes more states
// than the tables say. A kernel is MT_UNITS units, each a MOV.L @R5,R1 of a cached long and then: ADD R1,R3 (USE);
// ADD #1,R2 and ADD R1,R3 (GAP, the control of the issue); or ADD R2,R3 (NONE). Each with the first unit on a 4-byte
// boundary and 2 past it, so the fetch's contention (cheviman/saturn-chevoz#75) is told apart. What is shown is the
// whole unit's cycles.
#define MT_LU_USE		0
#define MT_LU_GAP		1
#define MT_LU_NONE		2
#define MT_LU_KINDS		3
#define MT_LU_ALIGNS		2

// ---------- The division unit's wait (cheviman/saturn-chevoz#217) ----------
// SH7604 hardware manual 10.3: 39 cycles a division, 6 one that overflows, and a read of the unit's registers during
// it waits. A kernel is MT_DIV_UNITS units: the write that starts the division, MT_DIV_GAPn NOPs, a MOV.L of DVDNTL.
// The control writes and reads DVSR, which starts nothing, with the same NOPs: a unit's cycles less its control's is
// the wait.
#define MT_DIV32		0	// the write of DVDNT
#define MT_DIV64		1	// DVDNTH and then the write of DVDNTL
#define MT_DIVOVF		2	// the write of DVDNT with DVSR 0: an overflow
#define MT_DIV_KINDS		3
#define MT_DIV_GAPS		4
#define MT_DIV_GAP0		0
#define MT_DIV_GAP1		8
#define MT_DIV_GAP2		20
#define MT_DIV_GAP3		48	// past 39: no wait left
#define MT_DIV_UNITS		4
#define MT_DIV_ITERATIONS	500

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
// Then the load-use kernels' ticks at N = MT_ITERATIONS and 2N, by kind and alignment, and the division's kernels'
// and controls' ticks, as the rows', by kind and gap.
#define MT_W_LU			(MT_W_TICKS + MT_ROWS * MT_GAPS * MT_TICKS_WORDS)
#define MT_W_DIV		(MT_W_LU + MT_LU_KINDS * MT_LU_ALIGNS * 2)

#endif /* !MULT_TIMING_TEST_H */
