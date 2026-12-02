/**
 *    Name:         crash-asm.h
 *    Description:  What crash.c and cpu_exceptions.sx share (#25, #368): what a crash's saved PC says of where it
 *                  failed (crash_at_t's values), and what the master is doing (__crash_master_state's)
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     02-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _KERNEL_CRASH_ASM_H_
#define _KERNEL_CRASH_ASM_H_

/* The instruction at PC: undefined code (SH7604 hardware manual, table 4.11, p. 76) */
#define CRASH_AT_PC	0
/* Only where the CPU was going: a slot illegal instruction's PC is the branch's target, and nothing says which
 * branch; a DMAC's error and a user break are taken some instructions after their access */
#define CRASH_AT_NEAR	1
/* An access some instructions before PC: a CPU address error, taken late (#161, #162) */
#define CRASH_AT_ACCESS	2
/* The call that PR returns after: an assert, abort() */
#define CRASH_AT_CALL	3

/* No crash: the NMI takes the slave's, if it has failed */
#define CRASH_MASTER_RUNS	0
/* It has taken a crash, its own or the slave's, and is sending its text. An NMI now is one the slave had asked for
 * before it knew, and is nothing. It isn't for the BIOS's handler, which starts the console again: the native's
 * trace had the master in the ROM a frame later, and then in its start (#368) */
#define CRASH_MASTER_TAKEN	1
/* It is drawing the screen. The slave stopped asking when the crash was taken, so an NMI is the clock change's,
 * which is the handler's the vector had */
#define CRASH_MASTER_SHOWS	2

/* BCR1, H'FFFFFFE0 (SH7604 hardware manual, table 7.2, p. 134), as MOV #imm's sign-extended byte. Its bit 15, MASTER,
 * reads 0 on the master and 1 on the slave (7.2.1, p. 136): what cpu_dual_executor_get reads */
#define CRASH_BCR1_IMM		-32

/* The window of #411. The master's crash is TAKEN from the entry's first registers on, not from __crash: an NMI
 * the slave asked for that came before would have found RUNS, and its entry would have shown the slave's crash and
 * never come back to the master's. What is left is each entry's first instructions, before the store: there the
 * NMI's entry finds the PC it stacked inside the entry (MACRO_CRASH_ENTRY_RANGE), and goes back to it. An NMI may
 * be accepted at an entry's first instruction: the SH-2 holds an interrupt only in a delay slot and after LDC, STC,
 * LDS and STS (4.6, table 4.10, p. 75), and the exception's own handling isn't in the list. */
#ifdef __ASSEMBLER__

/* On the master, __crash_master_state = CRASH_MASTER_TAKEN, as __crash does. rn and rm: two registers the entry
 * has saved. Changes T */
.macro MACRO_CRASH_MASTER_TAKE rn:req rm:req
        mov #CRASH_BCR1_IMM, \rn
        mov.l @\rn, \rn
        shll16 \rn
        shll \rn                /* T: BCR1's MASTER, 1 on the slave */
        bt 98f
        mov.l 97f, \rn
        mov #CRASH_MASTER_TAKEN, \rm
        bra 98f
        mov.l \rm, @\rn
.p2align 2
97: .long ___crash_master_state
98:
.endm

/* The test's pause (sdk/tests/crash, #411): built only into its copies of the entries. On the master, from where it
 * is it waits for the slave to have failed and then for CRASH_TEST_PAUSE_TURNS turns, which are past the slave's
 * NMI: the SMPC gives it in 30 us (ST-169-R1, table 2.1, p. 12), and a turn is a DT and a taken BF, 4 cycles
 * (SH7604 hardware manual, tables 2.13 and 2.16, pp. 36 and 38), so 250,000 turns are some 37 ms at 26.8 MHz.
 *? A pause, not the NMI placed instruction by instruction: the native doesn't hold an interrupt back after LDC/STC
 *? (table 4.10, p. 75), so it can't show the boundaries the chip has (#413) */
#if defined(CRASH_TEST_ENTRY_PAUSE)
#define CRASH_TEST_PAUSE_TURNS	250000

.macro MACRO_CRASH_TEST_PAUSE
        mov.l r0, @-r15
        mov.l r1, @-r15
        mov #CRASH_BCR1_IMM, r0
        mov.l @r0, r0
        shll16 r0
        shll r0
        bt 95f
        mov.l 93f, r0
94:
        mov.l @r0, r1
        tst r1, r1
        bt 94b
        mov.l 92f, r1
91:
        dt r1
        bf 91b
        bra 95f
        nop
.p2align 2
93: .long ___crash_slave_failed
92: .long CRASH_TEST_PAUSE_TURNS
95:
        mov.l @r15+, r1
        mov.l @r15+, r0
.endm
#endif

#endif /* __ASSEMBLER__ */

#endif /* !_KERNEL_CRASH_ASM_H_ */
