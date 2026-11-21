/**
 *    Name:         counter.c
 *    Description:  The 68000 test program: from reset, adds one to a longword of sound RAM forever, so a
 *                  sound RAM dump shows whether the 68000 runs.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include "counter.h"

void start(void) __attribute__((noreturn));

// The 68000 comes here from its reset vector (vectors.sx), with the stack pointer already loaded from
// vector 0: C needs nothing else set up. volatile, so every pass of the loop is a write to sound RAM.
void
start(void)
{
	volatile uint32_t *const counter = (volatile uint32_t *)M68K_COUNTER_ADDR;

	*counter = 0;
	for (;;) {
		*counter = *counter + 1;
	}
}
