/*
 * Name:         lwram.c
 * Description:  The program of sdk/tests/program_specs.py linked against the installed Janus with
 *               LOW_WORK_RAM_SECTIONS (#534): a function and a zeroed array, each a section of its own
 *               (janus.specs' -ffunction-sections and -fdata-sections) whose names the test's patterns name, so
 *               the function goes to low work RAM's loaded part and the array to .lwram.bss (#532). The control
 *               is the same program without the patterns, all of it in high work RAM.
 * Version:      0.1.0
 * Created:      08-12-2026
 * Modified:     08-12-2026
 * Author:       Sebastian Toyos
 */

#include <stdint.h>

// Any size: the test reads the array's address and size back with nm.
#define PROGRAM_SPECS_LWRAM_WORDS	256

// Not static, and read through a volatile pointer, so that neither LTO nor --gc-sections drops it.
uint32_t program_specs_lwram_buffer[PROGRAM_SPECS_LWRAM_WORDS];

// noinline and called through a volatile pointer: a copy LTO inlined into main would be in .text, in high work RAM.
int __attribute__ ((noinline))
program_specs_lwram_sum(int words)
{
	volatile uint32_t *buffer = program_specs_lwram_buffer;
	int sum = 0;

	for (int i = 0; i < words; i++) {
		sum += (int)buffer[i];
	}

	return sum;
}

static int (*volatile _sum)(int) = program_specs_lwram_sum;

int
main(void)
{
	(void)_sum(PROGRAM_SPECS_LWRAM_WORDS);

	for (;;) {
	}

	return 0;
}
