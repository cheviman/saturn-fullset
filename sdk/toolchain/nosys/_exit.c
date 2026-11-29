/**
 *    Name:         _exit.c
 *    Description:  _exit for a program linked with nosys.specs, outside Janus: interrupts masked to level 15 and the
 *                  CPU held in a loop (#247)
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 */

/*
 * picolibc calls _exit and leaves it to the system: exit ends in it, and so do abort and raise's fallback
 * (__fallback_raise), which is what a SaturnRingLib sample reaches. Janus gives its own
 * (libjanus/libc/exit/_exit.c); a program that doesn't link Janus and asks for nosys.specs gets this one, which
 * stops the CPU the same way: interrupt mask 15, then a loop.
 *
 * The hardware facts, SH7604 Hardware Manual: I3-I0 are bits 7-4 of SR (2.1.2, figure 2.2, p. 16); a request
 * whose level is equal to or less than I3-I0 is held pending (5.4.1, step 3, p. 97); the levels are 0 to 15 for
 * everything but NMI, which is 16 and cannot be masked (4.4.2, table 4.8, p. 73). With the mask at 15 the CPU
 * takes no interrupt but NMI, so no handler of the program (a vertical blank's, a timer's) runs after _exit.
 * The other CPU is not stopped: _exit is called on one, and the slave, if the program started it, goes on.
 */

/* SR's interrupt mask bits, I3-I0 = bits 7-4 (SH7604 Hardware Manual 2.1.2, figure 2.2). */
#define SR_IMASK_BITS		0xf0
/* Level 15 in I3-I0: every interrupt but NMI held pending (SH7604 Hardware Manual 4.4.2, table 4.8; 5.4.1). */
#define SR_IMASK_LEVEL15	SR_IMASK_BITS

#define STRINGIFY(x)		#x
#define XSTRINGIFY(x)		STRINGIFY(x)

void _exit(int code) __attribute__((noreturn, used));

/*
 * OR #imm,R0 takes the immediate zero-extended, so it sets I3-I0 and leaves the rest of SR (M, Q, S, T) as it
 * was. used keeps it through LTO, where GCC takes _exit for a builtin and its call may surface only after.
 */
void
_exit(int code)
{
	(void)code;

	__asm__ volatile (
		"stc	sr, r0\n\t"
		"or	#" XSTRINGIFY(SR_IMASK_LEVEL15) ", r0\n\t"
		"ldc	r0, sr"
		: /* no outputs */
		: /* no inputs */
		: "r0", "t", "memory");

	for (;;) {
	}
}
