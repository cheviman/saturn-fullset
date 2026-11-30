/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <stdbool.h>
#include <stddef.h>

#include <sys/cdefs.h>

#include <cpu/intc.h>

/* Weak, so that a program with no log, no dbgio and no stdout links none of cpu_sci_tx.c (cpu-internal.h) */
extern void __cpu_sci_tx_flush(void) __weak;

/* To avoid from LTO discarding abort (as it's considered a builtin by GCC) */
void __noreturn __used
abort(void)
{
    cpu_intc_mask_set(15);

    /* With interrupts masked nothing else sends the lines logged before this (#26) */
    if (__cpu_sci_tx_flush != NULL) {
        __cpu_sci_tx_flush();
    }

    while (true) {
    }

    __builtin_unreachable();
}
