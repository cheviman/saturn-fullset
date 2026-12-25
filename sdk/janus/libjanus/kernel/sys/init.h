/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 *
 * Modified:     09-12-2026 (Sebastian Toyos: the start's description, sys_start, and sys_crash_screen_set, #583)
 *               13-12-2026 (Sebastian Toyos: stack_end, main's stack's end for the stack guard, #663)
 *               25-12-2026 (Sebastian Toyos: frt_clock_div, the master's FRT's clock, #1055)
 */

#ifndef _JANUS_KERNEL_SYS_INIT_H_
#define _JANUS_KERNEL_SYS_INIT_H_

/// @file
/// @brief The program's description of its start: the sys_start struct, its field enums, and
/// sys_crash_screen_set.

#include <sys/cdefs.h>

#include <stdint.h>

__BEGIN_DECLS

/* This prototype declaration is needed (only) for C++ to void name mangling. We
 * also don't want to explicitly declare the prototype for C either (hence the
 * redundant extern "C") */
#ifdef __cplusplus
extern "C" void user_init(void);
#endif /* __cplusplus */

/* This prototype declaration is needed (only) for C++ to void name mangling. We
 * also don't want to explicitly declare the prototype for C either (hence the
 * redundant extern "C") */
#ifdef __cplusplus
extern "C" void user_early_init(void);
#endif /* __cplusplus */

/* Janus's start (#583): what it does before main, in this order, every step but the first two as the program's
 * description, sys_start, says:
 *
 *   1. janus-crt0: every interrupt masked (SR 000000F0) and R15 at the IP's master stack (___master_stack), where
 *      the rest of the start runs, whatever main gets;
 *   2. the BSS cleared, the master's thread-local block filled and GBR set to it (picolibc's _init_tls and _set_tls);
 *   3. user_early_init, if the program has one;
 *   4. the heap, up to heap_end;
 *   5. the chips started, the VDPs' memories cleared and the CPU's cache purged, if chips says so;
 *   6. atexit(_fini), then the constructors (_init);
 *   7. the interrupt mask set to sr's (I3-I0), then user_init, if the program has one, and the cache purged again
 *      if chips says so;
 *   8. main(0, argv) with argv the program's own { NULL } (C17 5.1.2.2.1, #499), SR loaded whole from sr and R15 at
 *      stack's top when there is one; when main returns, every interrupt masked and exit with its value.
 *
 * Every field's 0 is Janus's own start, so a program names only what it changes (C17 6.7.9p21: the members an
 * initializer doesn't name are 0):
 *
 *   const sys_start_t sys_start = { .chips = SYS_START_CHIPS_LEFT };
 *
 * A program defines sys_start once, const, at file scope; without one it gets libjanus.a's (Janus's own start).
 * The registers are the SH7604's (SH7604 hardware manual, 2.1.1 and 2.1.2, pp. 15-16: R15 the stack pointer, SR
 * with M, Q, I3-I0, S and T as figure 2.2 lays them out, GBR, VBR; table 4.3, pp. 67-68: the exception vectors;
 * 5.3, pp. 88-94, 9.2.5, p. 241, and 10.2.4, p. 291: the on-chip modules' vector numbers and levels). VBR is never
 * written: the BIOS leaves 06000000 and Janus writes its vectors in that table through the BIOS's call. */

/// An SR with I3-I0 at 0, every interrupt above level 0 taken (5.4.1, step 3, p. 97), and M, Q, S and T 0: Janus's
/// own start's sr.
#define SYS_START_SR_UNMASKED   0x00000000UL

/// What the chips and their memories hold at main.
typedef enum sys_start_chips {
    /// The CPU's on-chip modules, the SCU, the SMPC and both VDPs started before main, VDP1 VRAM, both frame
    /// buffers, color RAM and VDP2 VRAM cleared (__vdp_init): Janus's own start.
    SYS_START_CHIPS_STARTED = 0,
    /// No chip register written before main, the CPU's own included (its cache control, CCR, is not purged), and
    /// every memory but work RAM as the BIOS left it, as SGL's start (spec/sgl/system.md): the program starts
    /// the chips itself, without the clears (__sys_init_kept, kernel/sys/init-kept.c). Until then nothing of
    /// Janus's that needs a chip runs: no stdout on the SCI, no V-blank, no slave.
    SYS_START_CHIPS_LEFT    = 1
} sys_start_chips_t;

/// Where the master's CPU exceptions go once the chips start: general illegal instruction (vector 4), slot illegal
/// instruction (6), CPU address error (9), DMA address error (10), NMI (11) and user break (12) (table 4.3,
/// pp. 67-68). The slave's always go to Janus's exception screen.
typedef enum sys_start_exceptions {
    /// Janus's exception screen (kernel/crash), and the master's stack guard on the user break controller's
    /// channel A, whose break is vector 12 (cpu_ubc.c, #194), at main's stack's end (stack_end): Janus's own start.
    SYS_START_EXCEPTIONS_SCREEN = 0,
    /// The master's vectors 4 to 12 as the BIOS left them, and its user break controller too: no stack guard.
    /// sys_crash_screen_set puts Janus's screen there later.
    SYS_START_EXCEPTIONS_BIOS   = 1
} sys_start_exceptions_t;

/// What the master's VCRA, VCRB, VCRC, VCRD, VCRWDT, VCRDIV, VCRDMA0 and VCRDMA1 (the on-chip modules' vector
/// numbers) and IPRA and IPRB (their levels) hold once the chips start (SH7604 5.3, pp. 88-94; table 5.4,
/// pp. 87-88). The slave's always hold Janus's.
typedef enum sys_start_intc {
    /// Janus's: cpu/intc.h's numbers (CPU_INTC_INTERRUPT_SCI_ERI to CPU_INTC_INTERRUPT_DIVU_OVFI), FRT's and the
    /// DMAC's level 15 and the SCI's 0 (cpu_frt.c, cpu_dmac.c, cpu_sci.c): Janus's own start.
    SYS_START_INTC_JANUS = 0,
    /// As the BIOS left them. A service asked for its interrupt still writes its own vector number in its VCR as it
    /// claims the vector (__cpu_intc_master_claim, #504): only the levels stay the BIOS's, and a level of 0 is
    /// never taken (5.4.1, step 3, p. 97: a request is taken only above the mask), so a program that wants a service's
    /// interrupt sets its level (cpu_dmac_interrupt_priority_set, cpu_frt_interrupt_priority_set...). The log sets
    /// its own (cpu_sci_tx.c).
    SYS_START_INTC_BIOS  = 1
} sys_start_intc_t;

/// The start's description (#583): see above.
typedef struct sys_start {
    /// The chips at main.
    sys_start_chips_t chips;
    /// The master's CPU exceptions.
    sys_start_exceptions_t exceptions;
    /// The master's on-chip vector numbers and levels.
    sys_start_intc_t intc;
    /// main's stack: NULL calls main on the start's own (___master_stack, step 1), below the start's frame; else the
    /// address of a variable that holds the top, and R15 is that value when main starts (main is entered from it).
    const void * const *stack;
    /// main's stack's end, its lowest address, which the master's stack guard watches and its overflow report names
    /// (cpu/ubc.h, #663): ignored when stack is NULL, main then running on the IP's stack, whose end is
    /// ___master_stack_end; with a stack given, NULL says its end is not known and the master gets no guard, else the
    /// address of a variable that holds the end, a multiple of CPU_UBC_STACK_GUARD_SIZE.
    const void * const *stack_end;
    /// main's GBR: NULL puts the master's thread-local block in the BSS (___master_tls, janus-tls-blocks.x), GBR
    /// ___sh32_tls_tcb_offset below it (picolibc's _set_tls, bfd's SH TLS offset); else the address of a variable
    /// that holds GBR, and the block goes that offset above it.
    const void * const *gbr;
    /// The SR main starts with, loaded whole (figure 2.2: M bit 9, Q bit 8, I3-I0 bits 7-4, S bit 1, T bit 0; the
    /// others reserved, written 0). Its I3-I0 are also the interrupt mask from the constructors' end on (step 7).
    uint32_t sr;
    /// The heap's end: NULL for the end of high work RAM (__mm_init, kernel/mm/internal.c), else that address.
    void *heap_end;
    /// The clock the master's FRT counts once the chips start (TCR's CKS1-0, 11.2.5, p. 302): CPU_FRT_CLOCK_DIV_8, _32 or
    /// _128 (cpu/frt.h). 0 is CPU_FRT_CLOCK_DIV_8, Janus's own start: a tick of 0.3 us and a turn of FRC in 19.5 ms at
    /// 26.8741 MHz; at _128, 4.8 us and 312 ms. Janus's services that count by FRC read the divisor (#1055), so they
    /// are right with any of the three, as fine as its tick. The slave's is always CPU_FRT_CLOCK_DIV_8 (cpu_dual.c).
    uint8_t frt_clock_div;
} sys_start_t;

/// The program's description of its start, or libjanus.a's, Janus's own (kernel/sys/start.c), when it defines none.
extern const sys_start_t sys_start;

/// Janus's exception screen on the master's CPU exceptions from now on, and its stack guard, whatever the start's
/// description said (SYS_START_EXCEPTIONS_BIOS). Before the chips start, they get it when they do.
///
/// ### Example
/// @code{.c}
/// sys_crash_screen_set();
/// @endcode
extern void sys_crash_screen_set(void);

__END_DECLS

#endif /* !_JANUS_KERNEL_SYS_INIT_H_ */
