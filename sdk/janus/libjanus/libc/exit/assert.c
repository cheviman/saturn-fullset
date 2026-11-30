/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <stdbool.h>
#include <assert.h>
#include <stdlib.h>

#include <cpu/intc.h>
#include <vdp.h>
#include <dbgio/dbgio.h>

#include <internal.h>
#include <cpu-internal.h>
#include <vdp-internal.h>

#define ASSERTION_MAX_COUNT 3

/* A 32-bit int in decimal: its sign, ten digits and the end */
#define LINE_BUFFER_SIZE    12

static void _message_puts(void (*text_puts)(const char *text), const char *file, int line, const char *func,
  const char *failed_expr);

/*
 * The text goes out through the SCI first (#26): that needs nothing but this
 * CPU, while the screen needs the VDP2, dbgio and the V-BLANK, any of which
 * may be what failed, and __reset turns the slave off, which is where an
 * assert of the slave's ends. The lines logged before it go out ahead of it.
 *
 * picolibc's assert.h calls __assert_func with the line as an int (#48),
 * where libyaul's entry point took it as a string; the message is the
 * same, on the screen as before.
 */
void __noreturn
__assert_func(const char *file, int line, const char *func, const char *failed_expr)
{
    /* In the case where we fail an assertion within this function */
    static int32_t assertion_count = -1;

    if (assertion_count >= ASSERTION_MAX_COUNT) {
        abort();
    }

    assertion_count++;

    _message_puts(__cpu_sci_tx_crash_puts, file, line, func, failed_expr);

    if (assertion_count == 0) {
        __reset();

        dbgio_init();
        dbgio_dev_deinit();
        dbgio_dev_default_init(DBGIO_DEV_VDP2);
        vdp2_tvmd_vblank_in_next_wait(1);
        dbgio_dev_font_load();

        dbgio_puts("[H[2J");
    } else {
        dbgio_puts("\n");
    }

    _message_puts(dbgio_puts, file, line, func, failed_expr);

    vdp2_tvmd_vblank_in_next_wait(1);
    dbgio_flush();
    __vdp2_commit(0);
    __vdp2_commit_wait(0);

    abort();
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
