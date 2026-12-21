/**
 *    Name:         fix16_sqrt-internal.h
 *    Description:  The square root of a value scaled into [2^30, 2^32) (#927), which fix16_sqrt.c and the vectors'
 *                  lengths share: a table's guess of 1 / sqrt, one Newton step on it, one on the root and the exact
 *                  floor. Multiplications only: no loop, no division. Private to gamemath: not installed.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A table worked out ahead for the first guess, and a shorter path for values whose range is already known, are two
 *    ideas sh4zam's routines gain with (Falco Girgis, https://github.com/gyrovorbis/sh4zam, MIT, whose benchmarks led
 *    to #927). None of its code is used: it is for the SH-4's FPU, which the SH-2 lacks.
 *
 *    Plain C, so the check of every 32-bit value builds this same file on the PC.
 */

#ifndef _JANUS_GAMEMATH_FIX16_SQRT_INTERNAL_H_
#define _JANUS_GAMEMATH_FIX16_SQRT_INTERNAL_H_

#include <sys/cdefs.h>

#include <stdint.h>

/* The root R of N = V << 16, floored, for V in [2^30, 2^32), so R is in [2^23, 2^24). With e the relative error of
 * a value, every step's result is at most the exact one, so nothing below needs a sign but the last test:
 * - the table, indexed by V's top byte (64 to 255), gives g ~ 2^30 / sqrt(V), under 2^15, |e| under 0.40% (gen_sqrt.py);
 * - V * g^2 / 2^32 is h = 2^28 * (1 + e)^2, and one Newton step on 1 / sqrt, y' = y * (3 - y^2 V) / 2, is the product
 *   g * (3 * 2^28 - h): over 2^19 it is y ~ 2^40 / sqrt(V), in (2^24, 2^25], with an error of -3/2 e^2, under 2.4e-5,
 *   and always low. FIX16_SQRT_THREE is one unit under 3 * 2^28, so that h's floor can't leave y over: with 3 * 2^28
 *   itself 5,321 values of V give a root over, whose rest is then negative (on the PC, 21-12-2026);
 * - V * y / 2^32 is R0, the root short by 192 steps at most, and the rest N - R0^2 is at most 0.76 * 2^32
 *   (the largest over every V), so the low words alone give it;
 * - the rest over 2 * R is the rest times y / 2^49, and R0 plus it is short of the exact root by under 0.01, so its
 *   floor R1 is the root's floor or one under;
 * - it is one under when (R1 + 1)^2 still fits in N, and N - (R1 + 1)^2 is under 2^26 in magnitude, so the sign of its
 *   low word tells.
 * sdk/tests/fix16_sqrt_all.py runs this code on every V there is, and on every 32-bit value fix16_sqrt takes. */
#define FIX16_SQRT_TABLE_SHIFT          24
#define FIX16_SQRT_TABLE_FIRST          64U
#define FIX16_SQRT_TABLE_COUNT          192U
#define FIX16_SQRT_THREE                0x2FFFFFFFUL
#define FIX16_SQRT_GUESS_SHIFT          16
#define FIX16_SQRT_Y_SHIFT              3
#define FIX16_SQRT_REST_SHIFT           17
#define FIX16_SQRT_N_SHIFT              16
#define FIX16_SQRT_SIGN_SHIFT           31

/* fix16_sqrt.c, from gen_sqrt.py: entry k for the top byte FIX16_SQRT_TABLE_FIRST + k. */
extern const int16_t __fix16_sqrt_table[FIX16_SQRT_TABLE_COUNT];

/* A 32 x 32 unsigned product's high word: dmulu.l's MACH. */
static inline uint32_t __always_inline
__fix16_sqrt_high_mul(uint32_t a, uint32_t b)
{
	return (uint32_t)(((uint64_t)a * (uint64_t)b) >> 32);
}

static inline uint32_t __always_inline
__fix16_sqrt_scaled(uint32_t v)
{
	const uint32_t guess = (uint32_t)(int32_t)__fix16_sqrt_table[(v >> FIX16_SQRT_TABLE_SHIFT) - FIX16_SQRT_TABLE_FIRST];
	const uint32_t h = __fix16_sqrt_high_mul(v, guess * guess);
	const uint32_t y = __fix16_sqrt_high_mul(FIX16_SQRT_THREE - h, guess << FIX16_SQRT_GUESS_SHIFT)
	    >> FIX16_SQRT_Y_SHIFT;

	const uint32_t n_low = v << FIX16_SQRT_N_SHIFT;
	const uint32_t root = __fix16_sqrt_high_mul(v, y);
	const uint32_t rest = n_low - (root * root);
	const uint32_t next = root + (__fix16_sqrt_high_mul(rest, y) >> FIX16_SQRT_REST_SHIFT) + 1;

	/* next when its square fits in N, one less when it doesn't. */
	return next - ((n_low - (next * next)) >> FIX16_SQRT_SIGN_SHIFT);
}

#endif /* !_JANUS_GAMEMATH_FIX16_SQRT_INTERNAL_H_ */
