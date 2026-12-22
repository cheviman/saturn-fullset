/**
 *    Name:         instructions.h
 *    Description:  cpu/instructions.h for a build of a game's logic on the PC (#27): the SH-2 instructions gamemath
 *                  uses, in C. The rest (trapa, sleep, the cache's...) aren't here: a call to one doesn't build
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef HOST_CPU_INSTRUCTIONS_H
#define HOST_CPU_INSTRUCTIONS_H

#include <stdint.h>

#include <sys/cdefs.h>

/* MACH and MACL. */
extern uint64_t __host_mac;

static inline void __always_inline
cpu_instr_clrmac(void)
{
	__host_mac = 0;
}

/* mac.l: a and b are pointers to the pointers, which move on by a long each. SR's S bit is taken as 0, as Janus's
 * programs start with it: the sum wraps at 64 bits. */
static inline void __always_inline
cpu_instr_macl(void *a, void *b)
{
	const int32_t ** const ap = a;
	const int32_t ** const bp = b;

	__host_mac += (uint64_t)((int64_t)**ap * **bp);
	(*ap)++;
	(*bp)++;
}

static inline uint32_t __always_inline
cpu_instr_sts_mach(void)
{
	return (uint32_t)(__host_mac >> 32);
}

static inline uint32_t __always_inline
cpu_instr_sts_macl(void)
{
	return (uint32_t)__host_mac;
}

/* xtrct: rm's low half over rn's high half. */
static inline uint32_t __always_inline
cpu_instr_xtrct(uint32_t rm, uint32_t rn)
{
	return (rm << 16) | (rn >> 16);
}

#endif /* !HOST_CPU_INSTRUCTIONS_H */
