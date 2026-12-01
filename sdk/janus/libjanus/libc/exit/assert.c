/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <stddef.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <crash/crash-internal.h>

/* A 32-bit int in decimal: its sign, ten digits and the end */
#define LINE_BUFFER_SIZE    12

/* __assert_func's arguments, by their registers */
#define ARG_FILE            4
#define ARG_LINE            5
#define ARG_FUNC            6
#define ARG_EXPR            7

static void _message_puts(void (*text_puts)(const char *text), const char *file, int line, const char *func,
  const char *failed_expr);

static void
_title_put(const crash_t *crash, crash_puts_t puts)
{
    const uint32_t * const args = crash->regs.r;

    _message_puts(puts, (const char *)args[ARG_FILE], (int)args[ARG_LINE], (const char *)args[ARG_FUNC],
      (const char *)args[ARG_EXPR]);
}

/*
 * From assert_entry.sx, where picolibc's assert.h calls __assert_func (#48),
 * with the registers as they are at the call. The arguments are four of them,
 * and the crash's report has them all, so it is the report that says them
 * wherever its text goes (#25). __used: only that file names it.
 */
void __noreturn __used
__crash_assert(const cpu_registers_t *regs)
{
    __crash(regs, _title_put, NULL, CRASH_AT_CALL);
}

/* The same text to the SCI and to the screen */
static void
_message_puts(void (*text_puts)(const char *text), const char *file, int line, const char *func,
  const char *failed_expr)
{
    text_puts("Assertion \"");
    text_puts(failed_expr);
    text_puts("\" failed");

    text_puts(": file \"");
    text_puts(file);
    text_puts("\"");

    text_puts(", line ");
    {
        char line_buf[LINE_BUFFER_SIZE];
        char *ptr = line_buf + LINE_BUFFER_SIZE - 1;
        *ptr = '\0';

        if (line < 0) {
            line = -line;
            *--ptr = '-';
        }

        do {
            *--ptr = '0' + (line % 10);
            line /= 10;
        } while (line > 0);

        text_puts(ptr);
    }

    if ((func != NULL) && (*func != '\0')) {
        text_puts(", function: ");
        text_puts(func);
    }

    text_puts("\n");
}
