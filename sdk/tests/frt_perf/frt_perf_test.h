/**
 *    Name:         frt_perf_test.h
 *    Description:  The FRT counters' test disc (#114): its calibrated loops, its cases and where it leaves what it
 *                  measured. The one source for main.c, loops.sx and sdk/tests/frt_perf.py, which reads it.
 *    Version:      0.2.0
 *    Created:      23-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef FRT_PERF_TEST_H
#define FRT_PERF_TEST_H

// The loops (loops.sx), each called with the iteration count in R4 (at least 1). Their cycles per iteration are
// the SH7604 hardware manual's execution states, for an instruction with no contention: DT 1 (table 2.13, p.36),
// NOP 1 (table 2.17, p.40), BRA 2, and BF/S 2 when it branches and 1 when it does not (table 2.16, p.39); a delay
// slot's instruction takes its own states. Neither loop touches memory, so no data access contends with a fetch.
#define FRT_PERF_LOOP_NOPS		0	// DT; NOP x4; BF/S; NOP
#define FRT_PERF_LOOP_BRANCHES		1	// DT; BRA; NOP; BRA; NOP; BF/S; NOP
// The branches loop again with every branch target on a longword: the tables give it the same states, and the
// console says whether a target off a longword (BRANCHES' two) costs a fetch they don't count (loops.sx's //?).
#define FRT_PERF_LOOP_BRANCHES_ALIGNED	2
#define FRT_PERF_NOPS_CYCLES		8	// 1 + 4 x 1 + 2 + 1
#define FRT_PERF_BRANCHES_CYCLES	10	// 1 + (2 + 1) + (2 + 1) + (2 + 1), the aligned loop's too
// The last iteration's BF/S does not branch: 1 state, not 2.
#define FRT_PERF_LAST_ITERATION_SAVES	1

// The cases. Each runs one loop on one CPU with that CPU's FRT at one divisor (TCR's CKS1-0: 0 is phi/8, 1 is
// phi/32), between a cpu_perf_start and a cpu_perf_stop, at one interrupt mask:
//	15	no interrupt at all: the FRT's own are at 15 (cpu_frt_init), so a wrap is only seen by its OVF flag;
//	14	the FRT's interrupts only, so the OVI counts the wraps; on the master the SCU's interrupts are masked at
//		the SCU too (its V-BLANK-IN is level 15, as Janus's _slave_init says of the slave).
// A case whose WRAP is 1 sets FRC to FRT_PERF_WRAP_FRC first (cpu_frt_count_set), so that its interval, shorter
// than one wrap of 65536 ticks, crosses exactly one: at mask 15 only OVF can say so, and a second wrap would be
// lost (cpu/perf.h). FRT_PERF_CASE_n_* for n from 0 to FRT_PERF_CASES - 1.
// The mask that leaves only the FRT's interrupts, above.
#define FRT_PERF_MASK_FRT_ONLY		14
#define FRT_PERF_MASTER			0
#define FRT_PERF_SLAVE			1
#define FRT_PERF_CASES			15
// 4096 ticks before FRC wraps (H'FFFF to H'0000, SH7604 manual 11.2.5, p.301).
#define FRT_PERF_WRAP_FRC		0xF000

// The master at phi/8: N and 2N of each loop (twice the iterations must measure twice the ticks), N across one wrap
// with no interrupt (the OVF path) and over 4 wraps with the OVI.
#define FRT_PERF_CASE_0_CPU		FRT_PERF_MASTER
#define FRT_PERF_CASE_0_LOOP		FRT_PERF_LOOP_NOPS
#define FRT_PERF_CASE_0_ITERATIONS	20000
#define FRT_PERF_CASE_0_CKS		0
#define FRT_PERF_CASE_0_MASK		15
#define FRT_PERF_CASE_0_WRAP		0
#define FRT_PERF_CASE_1_CPU		FRT_PERF_MASTER
#define FRT_PERF_CASE_1_LOOP		FRT_PERF_LOOP_NOPS
#define FRT_PERF_CASE_1_ITERATIONS	40000
#define FRT_PERF_CASE_1_CKS		0
#define FRT_PERF_CASE_1_MASK		15
#define FRT_PERF_CASE_1_WRAP		0
#define FRT_PERF_CASE_2_CPU		FRT_PERF_MASTER
#define FRT_PERF_CASE_2_LOOP		FRT_PERF_LOOP_BRANCHES
#define FRT_PERF_CASE_2_ITERATIONS	20000
#define FRT_PERF_CASE_2_CKS		0
#define FRT_PERF_CASE_2_MASK		15
#define FRT_PERF_CASE_2_WRAP		0
#define FRT_PERF_CASE_3_CPU		FRT_PERF_MASTER
#define FRT_PERF_CASE_3_LOOP		FRT_PERF_LOOP_BRANCHES
#define FRT_PERF_CASE_3_ITERATIONS	40000
#define FRT_PERF_CASE_3_CKS		0
#define FRT_PERF_CASE_3_MASK		15
#define FRT_PERF_CASE_3_WRAP		0
#define FRT_PERF_CASE_4_CPU		FRT_PERF_MASTER
#define FRT_PERF_CASE_4_LOOP		FRT_PERF_LOOP_NOPS
#define FRT_PERF_CASE_4_ITERATIONS	20000
#define FRT_PERF_CASE_4_CKS		0
#define FRT_PERF_CASE_4_MASK		15
#define FRT_PERF_CASE_4_WRAP		1
#define FRT_PERF_CASE_5_CPU		FRT_PERF_MASTER
#define FRT_PERF_CASE_5_LOOP		FRT_PERF_LOOP_NOPS
#define FRT_PERF_CASE_5_ITERATIONS	300000
#define FRT_PERF_CASE_5_CKS		0
#define FRT_PERF_CASE_5_MASK		14
#define FRT_PERF_CASE_5_WRAP		0
// The master at phi/32: the divisor the counter takes from TCR.
#define FRT_PERF_CASE_6_CPU		FRT_PERF_MASTER
#define FRT_PERF_CASE_6_LOOP		FRT_PERF_LOOP_NOPS
#define FRT_PERF_CASE_6_ITERATIONS	40000
#define FRT_PERF_CASE_6_CKS		1
#define FRT_PERF_CASE_6_MASK		15
#define FRT_PERF_CASE_6_WRAP		0
// The slave, at the phi/8 Janus's _slave_init sets: cases 0 to 5 again, on its own FRT.
#define FRT_PERF_CASE_7_CPU		FRT_PERF_SLAVE
#define FRT_PERF_CASE_7_LOOP		FRT_PERF_LOOP_NOPS
#define FRT_PERF_CASE_7_ITERATIONS	20000
#define FRT_PERF_CASE_7_CKS		0
#define FRT_PERF_CASE_7_MASK		15
#define FRT_PERF_CASE_7_WRAP		0
#define FRT_PERF_CASE_8_CPU		FRT_PERF_SLAVE
#define FRT_PERF_CASE_8_LOOP		FRT_PERF_LOOP_NOPS
#define FRT_PERF_CASE_8_ITERATIONS	40000
#define FRT_PERF_CASE_8_CKS		0
#define FRT_PERF_CASE_8_MASK		15
#define FRT_PERF_CASE_8_WRAP		0
#define FRT_PERF_CASE_9_CPU		FRT_PERF_SLAVE
#define FRT_PERF_CASE_9_LOOP		FRT_PERF_LOOP_BRANCHES
#define FRT_PERF_CASE_9_ITERATIONS	20000
#define FRT_PERF_CASE_9_CKS		0
#define FRT_PERF_CASE_9_MASK		15
#define FRT_PERF_CASE_9_WRAP		0
#define FRT_PERF_CASE_10_CPU		FRT_PERF_SLAVE
#define FRT_PERF_CASE_10_LOOP		FRT_PERF_LOOP_BRANCHES
#define FRT_PERF_CASE_10_ITERATIONS	40000
#define FRT_PERF_CASE_10_CKS		0
#define FRT_PERF_CASE_10_MASK		15
#define FRT_PERF_CASE_10_WRAP		0
#define FRT_PERF_CASE_11_CPU		FRT_PERF_SLAVE
#define FRT_PERF_CASE_11_LOOP		FRT_PERF_LOOP_NOPS
#define FRT_PERF_CASE_11_ITERATIONS	20000
#define FRT_PERF_CASE_11_CKS		0
#define FRT_PERF_CASE_11_MASK		15
#define FRT_PERF_CASE_11_WRAP		1
#define FRT_PERF_CASE_12_CPU		FRT_PERF_SLAVE
#define FRT_PERF_CASE_12_LOOP		FRT_PERF_LOOP_NOPS
#define FRT_PERF_CASE_12_ITERATIONS	300000
#define FRT_PERF_CASE_12_CKS		0
#define FRT_PERF_CASE_12_MASK		14
#define FRT_PERF_CASE_12_WRAP		0
// The master's branches with their targets on longwords, N and 2N: against cases 2 and 3.
#define FRT_PERF_CASE_13_CPU		FRT_PERF_MASTER
#define FRT_PERF_CASE_13_LOOP		FRT_PERF_LOOP_BRANCHES_ALIGNED
#define FRT_PERF_CASE_13_ITERATIONS	20000
#define FRT_PERF_CASE_13_CKS		0
#define FRT_PERF_CASE_13_MASK		15
#define FRT_PERF_CASE_13_WRAP		0
#define FRT_PERF_CASE_14_CPU		FRT_PERF_MASTER
#define FRT_PERF_CASE_14_LOOP		FRT_PERF_LOOP_BRANCHES_ALIGNED
#define FRT_PERF_CASE_14_ITERATIONS	40000
#define FRT_PERF_CASE_14_CKS		0
#define FRT_PERF_CASE_14_MASK		15
#define FRT_PERF_CASE_14_WRAP		0

// The conversion: cpu_perf_ticks_us of each of these tick counts, at each CKS1-0 from 0 to 3 and each clock of
// cpu_perf_clock_t (NTSC 320, NTSC 352, PAL 320, PAL 352), in that order: tick count, then CKS, then clock.
#define FRT_PERF_CONV_TICKS_0		1000003UL
#define FRT_PERF_CONV_TICKS_1		0xFFFFFFFFUL
#define FRT_PERF_CONV_TICK_COUNTS	2
#define FRT_PERF_CONV_CKS_COUNT		4
#define FRT_PERF_CONV_CLOCKS		4
#define FRT_PERF_CONV_WORDS		(FRT_PERF_CONV_TICK_COUNTS * FRT_PERF_CONV_CKS_COUNT * FRT_PERF_CONV_CLOCKS)

// The record, in VDP2 VRAM, which the emulator's --dump writes as vdp2-vram.bin: the last 512 bytes of bank B0.
// VDP2 never writes its VRAM itself, and the text the program shows for a console is in bank B1 (dbgio's font
// from 7C000H and its map from 7E000H, where the record was until 0.2.0), so only this program writes there after
// Janus's start-up. Offset from the start of VDP2 VRAM, as the dump is. Its 32-bit words, big-endian as the SH-2
// writes them:
//	FRT_PERF_W_TICKS + n	case n's cpu_perf_ticks_get, read by the master (a slave case's through the
//				cache-through partition, as cpu_perf_ticks_get reads it)
//	FRT_PERF_W_CACHED	case FRT_PERF_CACHED_CASE's ticks read by the master as a plain load, through its
//				cache, after it had loaded the counter's line before the slave ran: the cache's copy
//				(the SH-2's cache doesn't see the other CPU's writes, p.219), or the new value if the
//				line was replaced meanwhile
//	FRT_PERF_W_US		case 0's cpu_perf_us_get
//	FRT_PERF_W_CLOCK	cpu_perf_clock_get
//	FRT_PERF_W_CONV + i	the conversions, in the order above
//	FRT_PERF_W_DONE		FRT_PERF_DONE, written last: a record without it is a program that never got there
#define FRT_PERF_RECORD_OFFSET		0x5FE00
#define FRT_PERF_W_TICKS		0
#define FRT_PERF_W_CACHED		(FRT_PERF_W_TICKS + FRT_PERF_CASES)
#define FRT_PERF_W_US			(FRT_PERF_W_CACHED + 1)
#define FRT_PERF_W_CLOCK		(FRT_PERF_W_US + 1)
#define FRT_PERF_W_CONV			(FRT_PERF_W_CLOCK + 1)
#define FRT_PERF_W_DONE			(FRT_PERF_W_CONV + FRT_PERF_CONV_WORDS)
#define FRT_PERF_RECORD_WORDS		(FRT_PERF_W_DONE + 1)
#define FRT_PERF_CACHED_CASE		7
#define FRT_PERF_DONE			0x46525450UL	/* "FRTP" */

#endif /* !FRT_PERF_TEST_H */
