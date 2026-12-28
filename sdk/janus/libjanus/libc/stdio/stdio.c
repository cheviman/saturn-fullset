/**
 *    Name:         stdio.c
 *    Description:  stdin, stdout and stderr, which picolibc's stdio leaves to the system (#48): stdout and stderr
 *                  go out through the SCI of the CPU that writes them; stdin has no source
 *    Version:      0.3.0
 *    Created:      24-11-2026
 *    Modified:     28-12-2026 (#1117: where nothing sends, the text is lost and the program goes on)
 *    Author:       Sebastian Toyos
 *
 *    Each CPU sets its own SCI up at its start (__cpu_sci_stdio_init, cpu_sci.c: 9600 bit/s, 8N1, TE on). A
 *    program that changes the SCI's settings changes stdout's with them; one that clears TE silences it, and
 *    nothing waits then: with TE at 0, TDRE stays at 1 (SH7604 manual, 13.2.6, TE). Where the SCI doesn't send, as in
 *    an emulator without one, the text is lost and the program goes on after one short wait (cpu_sci_tx.c, #1117).
 */

#include <stdio.h>
#include <sys/cdefs.h>

#include <cpu-internal.h>

// A character at a time: picolibc's stdio calls put for each. cpu_sci_tx.c writes it to the SCI after the log's
// lines that were written before it, so neither text lands inside a line of the other's FIFO (#26).
static int
_sci_put(char ch, FILE *f __unused)
{
	__cpu_sci_tx_char_put(ch);

	return (unsigned char)ch;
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
