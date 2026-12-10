/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Joe Fenton <jlfenton65@gmail.com>
 *
 * Modified:     09-12-2026 (Sebastian Toyos: the start's description, sys_start, and main entered from
 *               janus-crt0's __sys_main_enter, #583)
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
#include <cpu/registers.h>
#include <stdbool.h>

#include <sys/init.h>

void user_init(void) __weak;

void user_early_init(void) __weak;

static void _bss_clear(void);
static void _tls_init(void);

/* main's arguments (#499): the Saturn has no command line, and C17 5.1.2.2.1 gives a host without one argc 0 and
 * argv[argc] a null pointer, so argv is an array of that one null pointer. Not const: the standard lets a program
 * modify argc, argv and what argv points to, so it is the program's own writable array, as a host's is. A program
 * declaring main(void) ignores both, as on any host (r4 and r5, the SH calling convention's first two arguments).
 * argc is 0 in janus-crt0's __sys_main_enter, which calls main (#583) */
#define MAIN_ARGC 0

static char *_main_argv[MAIN_ARGC + 1] = {
    NULL
};

/* SR's interrupt mask, I3-I0, as a level (SH7604 hardware manual, figure 2.2, p. 16) */
#define SR_I_SHIFT 4

/* janus-crt0.sx (#583): SR loaded whole from sr, R15 from *stack unless stack is NULL, then main(0, argv); when main
 * returns, every interrupt masked and exit with its value, as __sys_init did. In assembly, and called through a
 * pointer GCC can't see through, so LTO can't put main's code in here: a crash's frames had no main, only
 * __sys_init with main's lines (#25). A crash's list of frames ends there (crash_trace.c's _base) */
extern void __sys_main_enter(uint32_t sr, const void *stack, char **argv) __noreturn;

void __noreturn
__sys_init(void)
{
    /* crti.o's and crtn.o's, with crtbegin.o's and crtend.o's parts between (janus-main.specs, #48) */
    extern void _init(void);
    extern void _fini(void);

    _bss_clear();
    _tls_init();

    if (user_early_init != NULL) {
        user_early_init();
    }

    if (sys_start.heap_end == NULL) {
        __mm_init();
    } else {
        __mm_init_heap_end(sys_start.heap_end);
    }

    /* SYS_START_CHIPS_LEFT: no chip's register before main, the CPU's cache control among them (the purges here and
     * after user_init, CCR), as SGL's start accesses none (sys/init.h); the program starts them, __sys_init_kept */
    const bool chips = (sys_start.chips == SYS_START_CHIPS_STARTED);

    if (chips) {
        __cpu_init();
        __scu_init();
        __smpc_init();

        __vdp_init();

        cpu_cache_purge();
    }

    /* _fini goes to atexit before _init runs, as newlib's crt0 does: exit runs the atexit functions last in
     * first, so the static objects' destructors, which their constructors register (__cxa_atexit), run before
     * _fini's .dtors, and a program that calls exit runs both, not only one that returns from main. Then
     * _init: the .eh_frame tables registered, and the .ctors list (#48) */
    atexit(_fini);
    _init();

    /* Janus's own start unmasks every interrupt here (sr 0), before user_init */
    cpu_intc_mask_set((uint8_t)((sys_start.sr & CPU_SR_I_BITS_MASK) >> SR_I_SHIFT));

    if (user_init != NULL) {
        user_init();
    }

    if (chips) {
        cpu_cache_purge();
    }

    const void * const stack = (sys_start.stack != NULL) ? *sys_start.stack : NULL;

    /* Through a pointer GCC can't see through (#25, above) */
    void (*enter)(uint32_t, const void *, char **) = __sys_main_enter;

    __asm__ ("" : "+r" (enter));

    enter(sys_start.sr, stack, _main_argv);

    __builtin_unreachable();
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

/* The master's thread-local block, filled from .tdata and .tbss, and GBR at it before anything can touch picolibc's
 * state (errno among it), user_early_init included (#48): janus.x's in the BSS, or where the start's description
 * puts GBR (#583). picolibc's _set_tls puts GBR ___sh32_tls_tcb_offset below the block it is given (bfd's SH TLS
 * offset, janus-tls.x), so the block goes that far above the GBR asked for: given the GBR itself, GBR was 060FFBF8
 * and a thread-local variable read 00000000, not its initializer (libsgl's start, #269) */
static void
_tls_init(void)
{
    extern char __master_tls[];
    extern char __sh32_tls_tcb_offset[];

    void *block = __master_tls;

    if (sys_start.gbr != NULL) {
        block = (void *)((uintptr_t)*sys_start.gbr + (uintptr_t)__sh32_tls_tcb_offset);
    }

    _init_tls(block);
    _set_tls(block);
}
