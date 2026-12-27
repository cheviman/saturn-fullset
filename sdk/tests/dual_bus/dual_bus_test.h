/**
 *    Name:         dual_bus_test.h
 *    Description:  The dual bus disc (cheviman/saturn-chevoz#307, #127): what one console run has to answer about the
 *                  two SH-2 on the C-bus, and where it leaves the figures. The one source for main.c, kernels.sx and
 *                  sdk/tests/dual_bus.py. The kernels it shares with the bus timing disc (#117) are bus_timing's.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The questions. bus_timing's pairs have both CPUs reading back to back, or one running NOPs: two of them the
 *    native misses (#307: 17.10 for 17.31, 19.05 for 18.21) and no documented rule gives both. So, on page order:
 *    1. Reads spaced 0, 1, 2, 4 and 8 NOPs against reads back to back, both ways: when a request is taken and what a
 *       hand-over costs each CPU.
 *    2. NOP loops run from the cache-through partition at five places in a line and four lengths. The SH7604 manual
 *       says a fetch is a longword (two instructions, user break section 6.3.2): then a loop's time goes by the
 *       longwords it spans, not by its instructions. Alone and against a reading master, both ways.
 *    3. The same loop on both SH-2 at once, each CPU's figure (#127: mic3d's slave is slower than its master on the
 *       same code by more than the native has), and a job's start: from the master's notification to the slave's
 *       first instruction, and to the master seeing its answer.
 *    Controls: the figures the console already gave for bus_timing are on the screen beside them (k = 0, the n8 loop
 *    at 0, the cache-through reads).
 */

#ifndef DUAL_BUS_TEST_H
#define DUAL_BUS_TEST_H

#include "../bus_timing/bus_timing_test.h"

// Page 1. X(k): the NOPs after each of the kernel's BT_K_ACCESSES reads. k = 0 is
// bus_timing's own kernel.
#define DB_SPACINGS(X)		X(0) X(1) X(2) X(4) X(8)
#define DB_SPACING_COUNT	5

// Its columns, in order: the master alone, the slave alone, then pairs; "M-Sk" is the master's figure reading back to
// back while the slave reads spaced k, "Sk-M" that slave's own figure.
#define DB_C_M			0
#define DB_C_S			1
#define DB_C_M_SK		2
#define DB_C_SK_M		3
#define DB_C_S_MK		4
#define DB_C_MK_S		5
#define DB_SPACE_COLUMNS	6

// Page 2: X(name, instructions of NOPs, the loop's first byte in a 16-byte line). The loop is DT, the NOPs, BF/S and
// its slot: n + 3 instructions, 4 states of frame as every kernel's. n8_0 is bt_kernel_nops_ct's loop (the control).
#define DB_LOOPS(X) \
	X(n8_0, 8, 0) X(n8_2, 8, 2) \
	X(n7_0, 7, 0) X(n7_2, 7, 2) X(n7_4, 7, 4) X(n7_8, 7, 8) X(n7_14, 7, 14) \
	X(n3_0, 3, 0) X(n3_2, 3, 2) \
	X(n1_0, 1, 0) X(n1_2, 1, 2)
#define DB_LOOP_COUNT		11

// Its columns: the loop's cycles an iteration on the master alone, on the slave alone, on the slave while the master
// reads back to back, and then the reading master's cycles an access while the slave runs the loop.
#define DB_L_M			0
#define DB_L_S			1
#define DB_L_S_MR		2
#define DB_L_MR_S		3
#define DB_LOOP_COLUMNS		4

// Page 3: the same kernel on both CPUs, cycles an iteration: the master alone, the slave alone, the master while the
// slave runs it, the slave while the master runs it. The sweep's two CPUs read DB_WINDOW bytes each, apart.
#define DB_B_NOPS		0	// NOPs from the cache: no bus (a control, the four the same)
#define DB_B_READ		1	// cache-through reads back to back
#define DB_B_WRITE		2	// writes back to back
#define DB_B_WRITE_S		3	// a write and then 15 NOPs
#define DB_B_FILL		4	// cached reads a line apart over 16 KB: every one a miss and a line fill
#define DB_BOTH_COUNT		5
#define DB_BOTH_COLUMNS		4
#define DB_WINDOW		0x4000UL
#define DB_SWEEP_MASTER		0x06080000UL
#define DB_SWEEP_SLAVE		0x06090000UL

// A job's start (#127): the variants and, for each, two times in FRT ticks (8 cycles), DB_JOB_RUNS of them.
#define DB_J_SPIN		0	// the slave already spinning on its input capture flag
#define DB_J_ENTRY		1	// cpu_dual's entry, the slave in its polling wait
#define DB_J_JOB		2	// the job system (cpu_jobs_post), as libmic3d posts
#define DB_JOB_COUNT		3
#define DB_JOB_RUNS		64
// The figures of a variant: least, median and mean (x100) of "start" (the slave's FRT from its input capture to its
// first instruction) and of "seen" (the master's FRT from just before it posts to the answer read).
#define DB_JOB_COLUMNS		6

// ---------- The record ----------
// VDP2 VRAM, bank B0 at DB_RECORD_OFFSET, 32-bit words: the figures in hundredths, then the marker.
#define DB_RECORD_OFFSET	0x5C000
#define DB_W_SPACE		0
#define DB_W_LOOP		(DB_W_SPACE + DB_SPACING_COUNT * DB_SPACE_COLUMNS)
#define DB_W_BOTH		(DB_W_LOOP + DB_LOOP_COUNT * DB_LOOP_COLUMNS)
#define DB_W_JOB		(DB_W_BOTH + DB_BOTH_COUNT * DB_BOTH_COLUMNS)
#define DB_W_SHORT		(DB_W_JOB + DB_JOB_COUNT * DB_JOB_COLUMNS)	// pairs whose aggressor ended first
#define DB_W_DONE		(DB_W_SHORT + 1)
#define DB_RECORD_WORDS		(DB_W_DONE + 1)
#define DB_DONE			0x44425553UL	/* "DBUS" */

#endif /* !DUAL_BUS_TEST_H */
