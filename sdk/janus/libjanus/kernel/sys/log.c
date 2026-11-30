/**
 *    Name:         log.c
 *    Description:  The log's lines (#26): the level and the text formatted into one line, given to the SCI's FIFO
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    A program whose calls are all below its threshold links none of this (log.h).
 */

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <cpu/cache.h>

#include <cpu-internal.h>

#include "log.h"

#define NEWLINE		"\n"
#define NEWLINE_LENGTH	(sizeof(NEWLINE) - 1)
#define CUT		"..."
#define CUT_LENGTH	(sizeof(CUT) - 1)

// By level. LOG_LEVEL_NONE has no lines.
static const char * const _prefixes[] = {
	[LOG_LEVEL_NONE]  = "",
	[LOG_LEVEL_ERROR] = "error: ",
	[LOG_LEVEL_WARN]  = "warn: ",
	[LOG_LEVEL_INFO]  = "info: ",
	[LOG_LEVEL_DEBUG] = "debug: ",
	[LOG_LEVEL_TRACE] = "trace: "
};

// Both CPUs read these, and the cache doesn't see the other CPU's writes.
static volatile int _level __uncached = LOG_LEVEL_TRACE;
static void (*volatile _output)(const char *line) __uncached = NULL;

void
log_level_set(int level)
{
	_level = level;
}

int
log_level_get(void)
{
	return _level;
}

void
log_output_set(void (*output)(const char *line))
{
	_output = output;
}

// Out of line, so a call costs a program what its arguments do and no more.
void __noinline
__log_printf(int level, const char *format, ...)
{
	if (level > _level) {
		return;
	}

	char line[LOG_LINE_SIZE + 1];

	size_t length = strlen(_prefixes[level]);

	(void)memcpy(line, _prefixes[level], length);

	// What the text may take: the line less its level and newline. vsnprintf's size counts the end it writes,
	// which is where the newline goes.
	const size_t text_size = LOG_LINE_SIZE - NEWLINE_LENGTH - length;

	va_list args;

	va_start(args, format);
	const int written = vsnprintf(&line[length], text_size + 1, format, args);
	va_end(args);

	// Negative is an error of the format: the line goes out with its level alone, not lost in silence.
	if (written > 0) {
		if ((size_t)written > text_size) {
			length += text_size;
			(void)memcpy(&line[length - CUT_LENGTH], CUT, CUT_LENGTH);
		} else {
			length += (size_t)written;
		}
	}

	(void)memcpy(&line[length], NEWLINE, NEWLINE_LENGTH + 1);
	length += NEWLINE_LENGTH;

	__cpu_sci_tx_line_put(line, length);

	void (* const output)(const char *) = _output;

	if (output != NULL) {
		output(line);
	}
}
