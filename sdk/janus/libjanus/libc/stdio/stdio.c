/**
 *    Name:         stdio.c
 *    Description:  stdin, stdout and stderr: picolibc's stdio leaves them to the system (#48)
 *    Version:      0.1.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>
#include <sys/cdefs.h>

/*
 * Output goes nowhere for now, matching libyaul's printf behavior.
 * A later step sends stdout and stderr over the SH-2's serial port (#48 step 3).
 */
static int _discard_put(char ch, FILE *f __unused)
{
	/* Character is consumed but discarded. */
	return (unsigned char)ch;
}

/*
 * Input is empty for now; no source is connected to stdin yet.
 */
static int _empty_get(FILE *f __unused)
{
	return _FDEV_EOF;
}

/*
 * Static FILE objects backing the standard streams.
 * picolibc expects the system to provide these via fdevopen-style structs.
 */
static FILE _stdin_file = FDEV_SETUP_STREAM(NULL, _empty_get, NULL, _FDEV_SETUP_READ);
static FILE _stdout_file = FDEV_SETUP_STREAM(_discard_put, NULL, NULL, _FDEV_SETUP_WRITE);
static FILE _stderr_file = FDEV_SETUP_STREAM(_discard_put, NULL, NULL, _FDEV_SETUP_WRITE);

/*
 * Weak symbols so a program can override the standard streams with its own
 * definitions if needed.
 */
FILE * const stdin __weak = &_stdin_file;
FILE * const stdout __weak = &_stdout_file;
FILE * const stderr __weak = &_stderr_file;
