/**
 *    Name:         main.c
 *    Description:  Starts the slave again with cpu_dual_comm_mode_set() and notifies it a number of cycles after the call
 *                  returned, from 0 up in small steps, in both modes, and says on the SCI how many of the notifications
 *                  were never answered (#1089): "cpu_dual_restart <mode> lost <n> of <points> first <cycles>", the
 *                  first of the lost ones, -1 for none. cpu_dual_restart.py runs it and judges the lines.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdio.h>

// The delays: 0 to 20,000 cycles, past the end of the slave's start on the native (some 17,000 after SSHON), 8 at a time.
#define TURN_CYCLES	4
#define TURNS_STEP	2
#define POINTS		2501

// How long an answer is waited for: past the 20 ms the polling slave can take to look again (#1113), at a dozen cycles
// or more a read.
#define ANSWER_READS	100000

static volatile uint32_t _answers __uncached;

static void
_slave_entry(void)
{
	_answers++;
}

// DT and a BF taken are 1 and 3 cycles (SH7604 hardware manual, the instructions' execution states).
static void __noinline
_turns_wait(uint32_t turns)
{
	if (turns == 0) {
		return;
	}
	__asm__ volatile ("1:	dt	%0\n"
			  "	bf	1b\n"
			  : "+r" (turns) : : "t");
}

static void
_mode_run(const char *name, cpu_dual_comm_mode_t mode)
{
	uint32_t lost = 0;
	int32_t first = -1;

	for (uint32_t point = 0; point < POINTS; point++) {
		const uint32_t turns = point * TURNS_STEP;

		cpu_dual_comm_mode_set(mode);
		cpu_dual_slave_set(_slave_entry);

		const uint32_t before = _answers;

		_turns_wait(turns);
		cpu_dual_slave_notify();

		uint32_t reads = ANSWER_READS;

		while ((_answers == before) && (reads != 0)) {
			reads--;
		}

		if (reads == 0) {
			lost++;
			first = (first < 0) ? (int32_t)(turns * TURN_CYCLES) : first;
		}
	}

	(void)printf("cpu_dual_restart %s lost %lu of %lu first %li\n", name, (unsigned long)lost, (unsigned long)POINTS,
	    (long)first);
}

int
main(void)
{
	_mode_run("polling", CPU_DUAL_ENTRY_POLLING);
	_mode_run("ici", CPU_DUAL_ENTRY_ICI);
	(void)printf("cpu_dual_restart done\n");

	for (;;) {
	}
}

void
user_init(void)
{
}
