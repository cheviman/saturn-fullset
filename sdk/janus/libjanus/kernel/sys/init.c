/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Joe Fenton <jlfenton65@gmail.com>
 */

#include <sys/cdefs.h>

#include <picotls.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <internal.h>
#include <cpu-internal.h>
#include <smpc-internal.h>
#include <vdp-internal.h>

#include <cpu/cache.h>
#include <cpu/intc.h>
#include <stdbool.h>

void user_init(void) __weak;

void user_early_init(void) __weak;

static void _bss_clear(void);
static void _tls_init(void);

void __noreturn
__sys_init(void)
{
    extern int main(void);

    /* crti.o's and crtn.o's, with crtbegin.o's and crtend.o's parts between (janus-main.specs, #48) */
    extern void _init(void);
    extern void _fini(void);

    _bss_clear();
    _tls_init();

    if (user_early_init != NULL) {
        user_early_init();
    }

    __mm_init();

    __cpu_init();
    __scu_init();
    __smpc_init();

    __vdp_init();

    cpu_cache_purge();

    /* _fini goes to atexit before _init runs, as newlib's crt0 does: exit runs the atexit functions last in
     * first, so the static objects' destructors, which their constructors register (__cxa_atexit), run before
     * _fini's .dtors, and a program that calls exit runs both, not only one that returns from main. Then
     * _init: the .eh_frame tables registered, and the .ctors list (#48) */
    atexit(_fini);
    _init();

    cpu_intc_mask_set(0);

    if (user_init != NULL) {
        user_init();
    }

    cpu_cache_purge();

    /* Through a pointer GCC can't see through: LTO put main's code in here, and a crash's frames had no main,
     * only __sys_init with main's lines (#25) */
    int (*main_entry)(void) = main;

    __asm__ ("" : "+r" (main_entry));

    const int ret = main_entry();

    cpu_intc_mask_set(15);

    exit(ret);
}

static void
_bss_clear(void)
{
    extern uint32_t __bss_start[];
    extern uint32_t __bss_end[];

    for (uint32_t *bss_ptr = __bss_start; bss_ptr < __bss_end; ) {
        *bss_ptr++ = 0x00000000;
        *bss_ptr++ = 0x00000000;
        *bss_ptr++ = 0x00000000;
        *bss_ptr++ = 0x00000000;
    }
}

/* The master's thread-local block (janus.x), filled from .tdata and .tbss, and GBR at it before anything
 * can touch picolibc's state (errno among it), user_early_init included (#48) */
static void
_tls_init(void)
{
    extern char __master_tls[];

    _init_tls(__master_tls);
    _set_tls(__master_tls);
}
