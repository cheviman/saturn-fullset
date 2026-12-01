/**
 *    Name:         main.c
 *    Description:  The slave's entry set just before each notification (#391): four rounds, each one sets an entry
 *                  with cpu_dual_slave_set, notifies the slave and waits for it, A, B, A, B, so the entry the
 *                  slave had is always the other one. Each entry writes its letter; the master prints the four it
 *                  got over its SCI, "rounds ABAB" when each round ran its own, then "done".
 *                  sdk/tests/cpu_dual_entry.py builds it as the SDK builds a program (Release, LTO), runs it on
 *                  the native emulator with --sci-out and checks the line.
 *    Version:      0.1.0
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The control (CMakeLists.txt) is this same program linked with cpu_dual.c as it was before #391
 *    (cpu_dual_before_391.c), whose entry isn't volatile: GCC moved the write of the entry past the notification
 *    in perf_meter's test (times.c), and the slave ran the one it had. There, a round whose entry wasn't in memory
 *    in time ends with the master still waiting: here it gives up after TEST_WAIT_POLLS and prints '-', or the
 *    letter of the entry that ran.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

// What a round prints when no entry wrote a letter before the master gave up.
#define TEST_NOBODY		'-'

// The master's polls of _done before it gives up on a round. Each takes an uncached read of work RAM, so this is
// tens of millions of cycles, well over a second at 28.6 MHz, against the few hundred an entry takes once the
// slave sees the notification.
#define TEST_WAIT_POLLS		0x00400000UL

// Written by the slave and read by the master, in the cache-through partition so each CPU sees the other's write.
static volatile uint32_t _ran __uncached;
static volatile uint32_t _done __uncached;

static void
_entry_a(void)
{
	_ran = 'A';
	_done = 1;
}

static void
_entry_b(void)
{
	_ran = 'B';
	_done = 1;
}

// One round, as perf_meter's times.c did it twice in a row: the entry set, the notification and the wait. Inlined
// into main, as times.c's were: called out of line, the entry's write stays in the function's body before its
// return and GCC has nothing to move it past (the control printed "rounds ABAB", 01-12-2026). Between two
// inlined rounds there are only volatile accesses, and those GCC orders among themselves and not with the write.
static inline char __always_inline
_round(cpu_dual_slave_entry_t entry)
{
	uint32_t poll = 0;

	_ran = TEST_NOBODY;
	_done = 0;

	cpu_dual_slave_set(entry);
	cpu_dual_slave_notify();

	while ((_done == 0) && (poll < TEST_WAIT_POLLS)) {
		poll++;
	}

	return (char)_ran;
}

void
main(void)
{
	const char first = _round(_entry_a);
	const char second = _round(_entry_b);
	const char third = _round(_entry_a);
	const char fourth = _round(_entry_b);

	printf("rounds %c%c%c%c\n", first, second, third, fourth);
	printf("done\n");

	while (true) {
	}
}
