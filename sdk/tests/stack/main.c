/**
 *    Name:         main.c
 *    Description:  The stack guard's test (#194): a recursion that never ends must stop with "Stack overflow"
 *                  written through the SCI, on the master and on the slave, and the same recursion kept within
 *                  the stack must finish. tests/stack.py reads the emulator's --sci-out file.
 *    Version:      0.1.0
 *    Created:      27-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Built four times (CMakeLists.txt), by STACK_TEST_CASE:
 *      STACK_TEST_OVERFLOW   the master recurses without end: the guard stops it.
 *      STACK_TEST_WITHIN     the control: the master recurses STACK_TEST_DEPTH deep, within its stack, and
 *                            writes the sum it got back.
 *      STACK_TEST_SLAVE      the slave recurses without end: its own guard stops it, and the master goes on.
 *      STACK_TEST_UNGUARDED  the test's own control: the master takes its guard away and recurses without
 *                            end, as every program did before #194. No "Stack overflow" may be written: it
 *                            shows the message comes from the guard and not from something else that stops
 *                            a runaway program.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define STACK_TEST_OVERFLOW	0
#define STACK_TEST_WITHIN	1
#define STACK_TEST_SLAVE	2
#define STACK_TEST_UNGUARDED	3

#ifndef STACK_TEST_CASE
#error "STACK_TEST_CASE is set by CMakeLists.txt: one of the four cases above"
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

// What is written: tests/stack.py expects these same bytes (keep them in step).
//   every case, master:  "stack test start\n"
//   WITHIN, master:      "stack test done depth=100 sum=4950\n"
//   SLAVE, master:       "stack test master goes on\n" once the slave was told to start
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

	printf("stack test master goes on\n");
#elif STACK_TEST_CASE == STACK_TEST_UNGUARDED
	cpu_ubc_stack_guard_clear();

	(void)recurse(0, STACK_TEST_NO_END);
#else
#error "STACK_TEST_CASE is not one of the four cases"
#endif

	while (true) {
	}
}
