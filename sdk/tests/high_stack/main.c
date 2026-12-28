/**
 *    Name:         main.c
 *    Description:  sdk/tests/high_stack's program (#1128): it takes all of malloc's heap, writing each block, and says
 *                  where the highest one ends and whether what it left in the unused part of a stack put in high work
 *                  RAM is still there. With HIGH_STACK_SLAVE that stack is the slave's, else the master's;
 *                  HIGH_STACK_HEAP_END gives a start's description of its own with that heap's end; HIGH_STACK_FILL is
 *                  the size of an array in .bss, for the crash symbols' case.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cpu/dual.h>
#include <cpu/frt.h>
#include <cpu/ubc.h>
#include <sys/init.h>

#define CANARY		0x5C
// Below main's own frame, what the calls it makes use: the heap's blocks are written and the canary laid under this.
#define LIVE_BYTES	1024

#ifdef HIGH_STACK_HEAP_END
// Janus's own description (kernel/sys/start.c) with a heap's end of the program's.
const sys_start_t sys_start = {
	.chips = SYS_START_CHIPS_STARTED,
	.exceptions = SYS_START_EXCEPTIONS_SCREEN,
	.intc = SYS_START_INTC_JANUS,
	.sr = SYS_START_SR_UNMASKED,
	.heap_end = (void *)HIGH_STACK_HEAP_END,
	.frt_clock_div = CPU_FRT_CLOCK_DIV_8
};
#endif

#ifdef HIGH_STACK_FILL
uint8_t high_stack_fill[HIGH_STACK_FILL];
#endif

int
main(void)
{
	extern uint8_t __end[];

#ifdef HIGH_STACK_FILL
	*(volatile uint8_t *)&high_stack_fill[HIGH_STACK_FILL - 1] = 1;
#endif

	register uintptr_t sp __asm__ ("r15");
#ifdef HIGH_STACK_SLAVE
	const uintptr_t top = (uintptr_t)cpu_dual_slave_stack_get();
	const uintptr_t stack_end = (uintptr_t)cpu_dual_slave_stack_end_get();
	// The slave is never started: all its stack is unused.
	const uintptr_t live = top;
#else
	const uintptr_t top = (uintptr_t)cpu_dual_master_stack_get();
	const uintptr_t stack_end = (uintptr_t)cpu_dual_master_stack_end_get();
	const uintptr_t live = sp - LIVE_BYTES;
#endif
	const int high = (top > (uintptr_t)__end);
	// Above the guard's bytes, which are not to be written (cpu/ubc.h).
	const uintptr_t canary = stack_end + CPU_UBC_STACK_GUARD_SIZE;

	// The guard off: without #1128's fix the heap's blocks are over it, and the canary is what reports that.
	cpu_ubc_stack_guard_clear();
	if (high) {
		memset((void *)canary, CANARY, live - canary);
	}

	static const size_t sizes[] = { 4096, 256, 16 };
	uintptr_t highest = 0;

	for (uint32_t i = 0; i < (sizeof(sizes) / sizeof(*sizes)); i++) {
		void *block;

		while ((block = malloc(sizes[i])) != NULL) {
			const uintptr_t block_end = (uintptr_t)block + sizes[i];

			// Not over what is running.
			if (!high || (block_end <= live)) {
				memset(block, 0xA5, sizes[i]);
			}
			highest = (block_end > highest) ? block_end : highest;
		}
	}

	const char *state = "NONE";

	if (high) {
		state = "OK";
		for (const volatile uint8_t *p = (const uint8_t *)canary; p < (const uint8_t *)live; p++) {
			if (*p != CANARY) {
				state = "BROKEN";
				break;
			}
		}
	}

	printf("high_stack: highest %08lX canary %s\n", (unsigned long)highest, state);
	printf("high_stack: end\n");

	return 0;
}
