/**
 *    Name:         main.c
 *    Description:  The stack guard's test (#194): a recursion that never ends must stop with "Stack overflow"
 *                  written through the SCI, on the master and on the slave, and the same recursion kept within
 *                  the stack must finish. tests/stack.py reads the emulator's --sci-out file.
 *    Version:      0.3.0
 *    Created:      27-11-2026
 *    Modified:     30-11-2026
 *                  13-12-2026 (0.3.0: main on a stack the start's description gives, and its control, #663)
 *    Author:       Sebastian Toyos
 *
 *    Built seven times (CMakeLists.txt), by STACK_TEST_CASE:
 *      STACK_TEST_OVERFLOW   the master recurses without end: the guard stops it.
 *      STACK_TEST_WITHIN     the control: the master recurses STACK_TEST_DEPTH deep, within its stack, and
 *                            writes the sum it got back.
 *      STACK_TEST_SLAVE      the slave recurses without end: its own guard stops it, and the master shows it (#368).
 *      STACK_TEST_PAST       the master recurses until a level's frame is STACK_TEST_PAST_BYTES below the
 *                            stack's end: the guard stops it, as it stops the one without end.
 *      STACK_TEST_UNGUARDED  the test's own control: STACK_TEST_PAST's program with the guard taken away, and
 *                            nothing else changed. It runs past the stack's end, comes back and writes how far
 *                            it went, and no "Stack overflow" may be written: the message comes from the guard
 *                            and not from something else that stops a program that overflows its stack.
 *      STACK_TEST_GIVEN      STACK_TEST_PAST on the stack the start's description gives main (#663): sys_start's
 *                            stack and stack_end, with Janus's screen. The guard watches that stack's end and
 *                            stops the recursion; the report names its bounds.
 *      STACK_TEST_GIVEN_IP   its control: the same description, with the guard put back at the IP's stack's end,
 *                            where Janus armed it before #663, at main's first line. The recursion runs past the
 *                            given stack's end and comes back, and nothing reports it: a guard that watches a stack
 *                            nobody runs on sees nothing.
 *
 *    The control's recursion has an end (#377). Without one it wrote over the vectors at 0x06000000, and each
 *    exception whose vector it had written over stacked 8 bytes more, so the stack went down through every chip and
 *    every memory. On the native it wrote over all of the backup memory (measured on an emulator from before #275),
 *    and since #275 it first starts SCU DMAs the emulator takes minutes over (#382). //? What the console would do
 *    isn't known, and a test must not put a console's saves at risk to find out.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define STACK_TEST_OVERFLOW	0
#define STACK_TEST_WITHIN	1
#define STACK_TEST_SLAVE	2
#define STACK_TEST_PAST		3
#define STACK_TEST_UNGUARDED	4
#define STACK_TEST_GIVEN	5
#define STACK_TEST_GIVEN_IP	6

#ifndef STACK_TEST_CASE
#error "STACK_TEST_CASE is set by CMakeLists.txt: one of the seven cases above"
#endif

// How deep the control goes. A level takes the frame below (STACK_TEST_FRAME bytes of its own, plus what
// the compiler saves: under 64 bytes a level in this build), so 100 levels are under 6,400 of the master's
// 8,704 bytes, 8,448 without the guard's 256 (docs/decisions.md).
#define STACK_TEST_DEPTH	100
// Bytes of each level's own, so a level is not just a return address: any small count that is not a
// multiple of the guard's size would do.
#define STACK_TEST_FRAME	24
// Deeper than any stack here: the recursion "without end" stops at a depth it can't reach (65,536 levels
// would take over 1.5 MB), so the compiler sees an end and the function returns a value.
#define STACK_TEST_NO_END	0x10000
// How far below the master's stack end PAST and UNGUARDED go: a guard's size, so every byte of the guard's block
// is behind them. What is there is the top of the slave's stack (cpu/dual.h), in the default layout: its three
// saved registers, which the slave's loop never takes back (cpu_dual.c, __slave_polling_entry). It reads nothing
// else of its stack while nobody notifies it, and these two cases don't.
#define STACK_TEST_PAST_BYTES	CPU_UBC_STACK_GUARD_SIZE

#if (STACK_TEST_CASE == STACK_TEST_GIVEN) || (STACK_TEST_CASE == STACK_TEST_GIVEN_IP)
// main's stack in high work RAM (scu/map.h's HWRAM, 06000000 to 06100000), well above the program and apart from the
// IP's (06001E00 to 06004000): 8 KB, its end a multiple of the guard's size (cpu/ubc.h), and the heap ending below
// it, past the bytes the recursion goes beyond the end (tests/stack.py's GIVEN_* keep these in step).
#define GIVEN_STACK_TOP		0x060F0000UL
#define GIVEN_STACK_END		0x060EE000UL
#define GIVEN_HEAP_END		0x060E0000UL

static const void * const _given_top = (const void *)GIVEN_STACK_TOP;
static const void * const _given_end = (const void *)GIVEN_STACK_END;

const sys_start_t sys_start = {
	.stack = &_given_top,
	.stack_end = &_given_end,
	.heap_end = (void *)GIVEN_HEAP_END
};
#endif

// What is written: tests/stack.py expects these same bytes (keep them in step).
//   every case, master:  "stack test start\n"
//   WITHIN, master:      "stack test done depth=100 sum=4950\n"
//   UNGUARDED, master:   "stack test past the end: lowest=XXXXXXXX levels=N kept=N\n", the lowest frame's address
//                        (a guarded PAST would write it too)
// and the guard's own lines, from cpu_ubc.c.

// The recursion: each level keeps STACK_TEST_FRAME bytes of its own, writes them (a frame nobody writes
// could be left out), and adds its depth to what the deeper levels return. noinline and the volatile
// keep it a real call a level: GCC turns a plain tail of this into a loop.
static uint32_t __noinline
recurse(uint32_t depth, uint32_t limit)
{
	volatile uint8_t frame[STACK_TEST_FRAME];

	for (uint32_t i = 0; i < STACK_TEST_FRAME; i++) {
		frame[i] = (uint8_t)depth;
	}

	if ((depth + 1) >= limit) {
		return depth + (frame[0] - (uint8_t)depth);
	}

	return recurse(depth + 1, limit) + depth + (frame[STACK_TEST_FRAME - 1] - (uint8_t)depth);
}

#if (STACK_TEST_CASE == STACK_TEST_PAST) || (STACK_TEST_CASE == STACK_TEST_UNGUARDED) || \
    (STACK_TEST_CASE == STACK_TEST_GIVEN) || (STACK_TEST_CASE == STACK_TEST_GIVEN_IP)
// The lowest frame's address, and how many levels found their frame as they left it.
static uintptr_t _lowest;
static uint32_t _kept;

// The recursion that stops below `floor` and comes back: each level fills its frame with its depth, as recurse
// does, and looks at it again once the deeper levels have returned. Returns how many levels there were.
static uint32_t __noinline
recurse_below(uint32_t depth, uintptr_t floor)
{
	volatile uint8_t frame[STACK_TEST_FRAME];
	uint32_t levels = 1;

	for (uint32_t i = 0; i < STACK_TEST_FRAME; i++) {
		frame[i] = (uint8_t)depth;
	}

	if ((uintptr_t)frame < floor) {
		_lowest = (uintptr_t)frame;
	} else {
		levels += recurse_below(depth + 1, floor);
	}

	bool kept = true;

	for (uint32_t i = 0; i < STACK_TEST_FRAME; i++) {
		if (frame[i] != (uint8_t)depth) {
			kept = false;
		}
	}

	if (kept) {
		_kept++;
	}

	return levels;
}
#endif

#if STACK_TEST_CASE == STACK_TEST_SLAVE
static void
slave_entry(void)
{
	(void)recurse(0, STACK_TEST_NO_END);
}
#endif

void
main(void)
{
	printf("stack test start\n");

#if STACK_TEST_CASE == STACK_TEST_OVERFLOW
	(void)recurse(0, STACK_TEST_NO_END);
#elif STACK_TEST_CASE == STACK_TEST_WITHIN
	// 0 + 1 + ... + 99: every level came back, with its frame as it left it.
	const uint32_t sum = recurse(0, STACK_TEST_DEPTH);

	printf("stack test done depth=%d sum=%lu\n", STACK_TEST_DEPTH, (unsigned long)sum);
#elif STACK_TEST_CASE == STACK_TEST_SLAVE
	cpu_dual_slave_set(slave_entry);
	cpu_dual_slave_notify();
#elif (STACK_TEST_CASE == STACK_TEST_PAST) || (STACK_TEST_CASE == STACK_TEST_UNGUARDED)
#if STACK_TEST_CASE == STACK_TEST_UNGUARDED
	cpu_ubc_stack_guard_clear();
#endif

	const uint32_t levels = recurse_below(0, (uintptr_t)cpu_dual_master_stack_end_get() - STACK_TEST_PAST_BYTES);

	printf("stack test past the end: lowest=%08lX levels=%lu kept=%lu\n", (unsigned long)_lowest,
	    (unsigned long)levels, (unsigned long)_kept);
#elif (STACK_TEST_CASE == STACK_TEST_GIVEN) || (STACK_TEST_CASE == STACK_TEST_GIVEN_IP)
#if STACK_TEST_CASE == STACK_TEST_GIVEN_IP
	cpu_ubc_stack_guard_set(cpu_dual_master_stack_end_get());
#endif

	const uint32_t levels = recurse_below(0, GIVEN_STACK_END - STACK_TEST_PAST_BYTES);

	printf("stack test past the end: lowest=%08lX levels=%lu kept=%lu\n", (unsigned long)_lowest,
	    (unsigned long)levels, (unsigned long)_kept);
#else
#error "STACK_TEST_CASE is not one of the seven cases"
#endif

	while (true) {
	}
}
