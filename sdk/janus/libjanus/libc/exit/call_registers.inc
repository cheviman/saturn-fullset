/*
 *    Name:         call_registers.inc
 *    Description:  A function that never returns and needs its caller's registers (#25): abort, __assert_func and
 *                  scu_ic's refusal (#425); cpu_exceptions.sx's NMI entry lists each one's range
 *    Version:      0.1.1
 *    Created:      30-11-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 *
 * The registers as they are at the function's start, which are the ones its call left, go on the stack as a
 * cpu_registers_t, for the C function in R4. The PC is the function's own. From its lowest address: sp, r0-r14,
 * macl, mach, vbr, gbr, pr, pc, sr: 23 longwords, so the PC is 84 bytes in, and R15 before them all is 88 above
 * R0's end. Interrupts are masked after the registers are in: SR is one of them.
 *
 * On the master the crash is taken before the jump to C, and from \symbol to \symbol\()_crash_end the NMI's entry
 * knows the master is in it (crash-asm.h, cpu_exceptions.sx, #411).
 */

#include <crash/crash-asm.h>

.macro MACRO_CALL_REGISTERS symbol:req handler:req
.align 4
.global \symbol
.type \symbol, @function

\symbol:
#if defined(CRASH_TEST_ENTRY_PAUSE) && (CRASH_TEST_ENTRY_PAUSE == 1)
        MACRO_CRASH_TEST_PAUSE
#endif
        stc.l sr, @-r15
        add #-4, r15            /* The PC's, written below */
        sts.l pr, @-r15
        stc.l gbr, @-r15
        stc.l vbr, @-r15
        sts.l mach, @-r15
        sts.l macl, @-r15
        mov.l r14, @-r15
        mov.l r13, @-r15
        mov.l r12, @-r15
        mov.l r11, @-r15
        mov.l r10, @-r15
        mov.l r9, @-r15
        mov.l r8, @-r15
        mov.l r7, @-r15
        mov.l r6, @-r15
        mov.l r5, @-r15
        mov.l r4, @-r15
        mov.l r3, @-r15
        mov.l r2, @-r15
        mov.l r1, @-r15
        mov.l r0, @-r15
        mov #0xF0, r0
        ldc r0, sr
        MACRO_CRASH_MASTER_TAKE r0 r1
        mov r15, r0
        add #88, r0
        mov.l r0, @-r15
        mov r15, r4
        mov r15, r0
        add #84, r0
        mov.l 1f, r1
        mov.l r1, @r0
        mov.l 2f, r1
        jmp @r1
        nop
.global \symbol\()_crash_end
\symbol\()_crash_end:

.align 4

1: .long \symbol
2: .long \handler
.size \symbol, . - \symbol
.endm
