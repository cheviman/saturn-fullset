/**
 *    Name:         sci.c
 *    Description:  dbgio's SCI device (#26): its text through the SCI of the CPU that writes it, by the log's FIFO
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The text goes into the FIFO (cpu_sci_tx.c) a line at a time, so it never waits for the wire: a line that
 *    doesn't fit is discarded whole and counted as the log's are, and what is left of a text with no newline at its
 *    end is a line too. The FIFO sends itself, so there is nothing to flush. The text goes out as it is, VT100
 *    sequences included. mednafen-debug.c's FILE, which vfprintf writes into, is the base.
 */

#include <stdio.h>

#include <sys/cdefs.h>

#include <cpu-internal.h>

#include <dbgio/dbgio-internal.h>

// The characters gathered before they go into the FIFO: a longer line goes in pieces. On the stack, so an interrupt
// may write while the program does.
#define LINE_SIZE	160

// The FILE first: _put gets its address.
typedef struct line {
	FILE file;
	uint32_t length;
	char buffer[LINE_SIZE];
} line_t;

static void _puts(const char *buffer);
static void _printf(const char *format, va_list ap);

const dbgio_dev_ops_t __dbgio_dev_ops_sci = {
	.dev            = DBGIO_DEV_SCI,
	.default_params = NULL,
	.init           = NULL,
	.deinit         = NULL,
	.display_set    = NULL,
	.font_load      = NULL,
	.puts           = _puts,
	.printf         = _printf,
	.flush          = NULL
};

static void
_line_end(line_t *line)
{
	__cpu_sci_tx_line_put(line->buffer, line->length);

	line->length = 0;
}

static int
_put(char ch, FILE *f)
{
	line_t * const line = (line_t *)f;

	line->buffer[line->length] = ch;
	line->length++;

	if ((ch == '\n') || (line->length == LINE_SIZE)) {
		_line_end(line);
	}

	return (unsigned char)ch;
}

static void
_line_init(line_t *line)
{
	line->file = (FILE)FDEV_SETUP_STREAM(_put, NULL, NULL, _FDEV_SETUP_WRITE);
	line->length = 0;
}

static void
_puts(const char *buffer)
{
	line_t line;

	_line_init(&line);
	(void)fputs(buffer, &line.file);
	_line_end(&line);
}

static void
_printf(const char *format, va_list ap)
{
	line_t line;

	_line_init(&line);
	(void)vfprintf(&line.file, format, ap);
	_line_end(&line);
}
