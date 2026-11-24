/**
 *    Name:         stdio.c
 *    Description:  stdin, stdout and stderr, which picolibc's stdio leaves to the system (#48): stdout and stderr
 *                  go out through the SCI of the CPU that writes them; stdin has no source
 *    Version:      0.2.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Each CPU sets its own SCI up at its start (__cpu_sci_stdio_init, cpu_sci.c: 9600 bit/s, 8N1, TE on). A
 *    program that changes the SCI's settings changes stdout's with them; one that clears TE silences it, and
 *    nothing waits then: with TE at 0, TDRE stays at 1 (SH7604 manual, 13.2.6, TE).
 */

#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>
#include <sys/cdefs.h>

#include <cpu/intc.h>
#include <cpu/map.h>

// SSR's TDRE (SH7604 manual, 13.2.7, p. 342): 1 while TDR is free for the next character.
#define SSR_TDRE		0x80

// Figure 13.5's transmit loop, a character at a time (picolibc's stdio calls put for each): wait for TDRE,
// write TDR, clear TDRE (SSR read with it at 1, written back with it at 0). The SCI then moves TDR to its
// shift register and sets TDRE again, so the next character goes into TDR while this one shifts out.
//
// TDRE is waited for with interrupts on and then read again with them masked, written and cleared there: an
// interrupt handler that writes to stdout between the wait and the write would have its character in TDR
// overwritten by this one. Masking only those three accesses keeps interrupts waiting a few cycles, not the
// character time (about a millisecond at 9600 bit/s).
static int
_sci_put(char ch, FILE *f __unused)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	while (true) {
		while ((cpu_ioregs->ssr & SSR_TDRE) == 0) {
		}

		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);

		const uint8_t ssr = cpu_ioregs->ssr;

		if ((ssr & SSR_TDRE) != 0) {
			cpu_ioregs->tdr = (uint8_t)ch;
			cpu_ioregs->ssr = ssr & ~SSR_TDRE;

			cpu_intc_mask_set(mask);

			return (unsigned char)ch;
		}

		cpu_intc_mask_set(mask);
	}
}

// stdin has no source yet: every read is the end of the file.
static int
_empty_get(FILE *f __unused)
{
	return _FDEV_EOF;
}

// tinystdio's FILE with no buffer: stdout and stderr share the put, so what each writes goes out in the order
// it was written.
static FILE _stdin_file = FDEV_SETUP_STREAM(NULL, _empty_get, NULL, _FDEV_SETUP_READ);
static FILE _stdout_file = FDEV_SETUP_STREAM(_sci_put, NULL, NULL, _FDEV_SETUP_WRITE);
static FILE _stderr_file = FDEV_SETUP_STREAM(_sci_put, NULL, NULL, _FDEV_SETUP_WRITE);

// Weak, so a program can give its own streams. __used, as malloc.c says of the malloc family: printf and puts
// are builtins, so a program's calls to them show up only in LTO's output, and picolibc's printf, brought in
// then, asks for stdout after LTO has dropped it. A program that names stderr brings this file in before LTO,
// which then kept stderr alone ("undefined reference to `_stdout'", sdk/tests/stdio).
FILE * const stdin __weak __used = &_stdin_file;
FILE * const stdout __weak __used = &_stdout_file;
FILE * const stderr __weak __used = &_stderr_file;
