/**
 *    Name:         crash-asm.h
 *    Description:  What crash.c and cpu_exceptions.sx share (#25, #368): what a crash's saved PC says of where it
 *                  failed (crash_at_t's values), and what the master is doing (__crash_master_state's)
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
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

#endif /* !_KERNEL_CRASH_ASM_H_ */
