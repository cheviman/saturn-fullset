/**
 *    Name:         _exit.c
 *    Description:  _exit, where picolibc's exit ends: interrupts masked, the log's lines sent and the CPU
 *                  stopped (#48, #26)
 *    Version:      0.2.0
 *    Created:      24-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>

#include <stdlib.h>

#include <sys/cdefs.h>

#include <cpu/intc.h>

/*
 * Weak, so that a program with no log, no dbgio and no stdout links none of
 * cpu_sci_tx.c (cpu-internal.h).
 */
extern void __cpu_sci_tx_flush(void) __weak;

/*
 * picolibc's exit runs the atexit functions and then calls _exit, which the
 * system gives; libyaul's exit did the same and then stopped the CPU as abort
 * does, with interrupts masked (level 15), and that is what _exit does here.
 * __used keeps LTO from discarding it, as GCC takes _exit for a builtin.
 */
void __noreturn __used
_exit(int code __unused)
{
	cpu_intc_mask_set(15);

	/* With interrupts masked nothing else sends the lines logged before this (#26) */
	if (__cpu_sci_tx_flush != NULL) {
		__cpu_sci_tx_flush();
	}

	while (true) {
	}

	__builtin_unreachable();
}
