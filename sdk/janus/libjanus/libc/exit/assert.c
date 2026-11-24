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
#include <vdp-internal.h>

#define ASSERTION_MAX_COUNT 3

/*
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

    dbgio_puts("Assertion \"");
    dbgio_puts(failed_expr);
    dbgio_puts("\" failed");

    dbgio_puts(": file \"");
    dbgio_puts(file);
    dbgio_puts("\"");

    dbgio_puts(", line ");
    {
        char line_buf[12];
        char *ptr = line_buf + 11;
        *ptr = '\0';

        if (line < 0) {
            line = -line;
            *--ptr = '-';
        }

        do {
            *--ptr = '0' + (line % 10);
            line /= 10;
        } while (line > 0);

        dbgio_puts(ptr);
    }

    if ((func != NULL) && (*func != '\0')) {
        dbgio_puts(", function: ");
        dbgio_puts(func);
    }

    dbgio_puts("\n");

    vdp2_tvmd_vblank_in_next_wait(1);
    dbgio_flush();
    __vdp2_commit(0);
    __vdp2_commit_wait(0);

    abort();
}
