/*
 * Name:         own.c
 * Description:  The program of sdk/tests/program_specs.py built with its own specs and linker script: no
 *               crt0 and no libjanus (own.specs takes them out), an entry the script puts first and a
 *               word the script puts at an address of its own, so the binary's size and last word say
 *               where the sections went.
 * Version:      0.1.0
 * Created:      21-11-2026
 * Modified:     21-11-2026
 * Author:       Sebastian Toyos
 */

#include <stdint.h>

/* Any value: program_specs.py looks for it, big endian, in the last four bytes of own.bin. */
#define PROGRAM_SPECS_MARKER 0x5A7A0090UL

/* own-marker.x puts .marker where the test expects it; used keeps it through -O, KEEP through --gc-sections. */
__attribute__((section(".marker"), used)) const uint32_t program_specs_marker = PROGRAM_SPECS_MARKER;

/* own.x's ENTRY (_start): C's start, since the SH-2's C symbols carry a leading underscore. */
__attribute__((section(".text.start"), noreturn)) void start(void);

void
start(void)
{
	for (;;) {
	}
}
