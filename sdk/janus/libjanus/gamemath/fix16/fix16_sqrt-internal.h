/**
 *    Name:         fix16_sqrt-internal.h
 *    Description:  The square root of a value scaled into [2^30, 2^32) (#927), which fix16_sqrt.c and the vectors'
 *                  lengths share: a table's guess of 1 / sqrt, one Newton step on it, one on the root and the exact
 *                  floor. Multiplications only: no loop, no division. Also the root of a 64-bit squared length
 *                  (#1270). Private to gamemath: not installed.
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     01-01-2027 (0.2.0: __fix16_sqrt_wide, the root of a 64-bit squared length, #1270),
 *                  21-12-2026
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
 * - the table, indexed by V's top byte (64 to 255), gives g ~ 2^30 / sqrt(V), under 2^15, |e| < 0.40% (gen_sqrt.py);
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

/* y ~ 2^40 / sqrt(V), in (2^24, 2^25] and never over: the table's guess and the Newton step on it. */
static inline uint32_t __always_inline
__fix16_sqrt_inverse(uint32_t v)
{
	const uint32_t guess = (uint32_t)(int32_t)__fix16_sqrt_table[(v >> FIX16_SQRT_TABLE_SHIFT) - FIX16_SQRT_TABLE_FIRST];
	const uint32_t h = __fix16_sqrt_high_mul(v, guess * guess);

	return __fix16_sqrt_high_mul(FIX16_SQRT_THREE - h, guess << FIX16_SQRT_GUESS_SHIFT) >> FIX16_SQRT_Y_SHIFT;
}

static inline uint32_t __always_inline
__fix16_sqrt_scaled(uint32_t v)
{
	const uint32_t y = __fix16_sqrt_inverse(v);

	const uint32_t n_low = v << FIX16_SQRT_N_SHIFT;
	const uint32_t root = __fix16_sqrt_high_mul(v, y);
	const uint32_t rest = n_low - (root * root);
	const uint32_t next = root + (__fix16_sqrt_high_mul(rest, y) >> FIX16_SQRT_REST_SHIFT) + 1;

	/* next when its square fits in N, one less when it doesn't. */
	return next - ((n_low - (next * next)) >> FIX16_SQRT_SIGN_SHIFT);
}

/* #1270: floor(sqrt(N)) of a 64-bit N from 2^32 to under 2^62, the squared length of a vector. uint64_sqrt
 * (uint64.c) gives it for any N, and in the lengths it took more cycles than the scaled vector's root did from 32.0 to
 * 512.0; this one takes fewer in every range (sdk/tests/fix16_vec_length.py). It is the same root with one step less:
 * - N is shifted left by 2k, an even count, to M = N * 4^k, V = M >> 32 in [2^30, 2^32); k is from 1 to 16, found by
 *   halves on N's high word as fix16_sqrt finds its scale, and the answer is floor(sqrt(M)) >> k;
 * - r is the scaled root of V without its last correction, floor(sqrt(V * 2^16)) or one under, and r * 2^8 is short of
 *   sqrt(M) by 0 to 513 steps (the low word adds under one);
 * - the rest M - r^2 * 2^16 is under 2^43, so its top 32 bits, (M >> 16) - r^2 in the low words alone, are under 2^27.
 *   Times y / 2^41 it is the distance that is left: over 2 * r * 2^8 as y gives it, never over the true distance, and
 *   short of it by under 0.02 besides the floors;
 * - so wide, r * 2^8 plus it, is floor(sqrt(M)) or one under, and its shift by k the floor of sqrt(N) or, only when
 *   the k bits dropped are all ones, one under: then the square of the next one says which. The shift is a product by
 *   2^(32 - k): no shift by a count (#627).
 * sdk/tests/fix16_vec_length.py runs it on the PC at both ends of the low word for every V there is. */
#define FIX16_SQRT_WIDE_SHIFT           8
#define FIX16_SQRT_WIDE_REST_SHIFT      9

static inline uint32_t __always_inline
__fix16_sqrt_wide(uint64_t n)
{
	uint32_t high = (uint32_t)(n >> 32);
	const uint32_t low = (uint32_t)n;
	uint32_t square = 4;            /* 4^k */
	uint32_t back = 0x80000000UL;   /* 2^(32 - k) */

	/* Under 2^30 (n under 2^62), so the first shift by 2 loses nothing. */
	high <<= 2;

	if (high < (1UL << 16)) {
		high <<= 16;
		square <<= 16;
		back >>= 8;
	}

	if (high < (1UL << 24)) {
		high <<= 8;
		square <<= 8;
		back >>= 4;
	}

	if (high < (1UL << 28)) {
		high <<= 4;
		square <<= 4;
		back >>= 2;
	}

	if (high < (1UL << 30)) {
		high <<= 2;
		square <<= 2;
		back >>= 1;
	}

	/* The low word's product by 4^k: its low word is M's, its high word the bits that went up into V. */
	const uint64_t low_product = (uint64_t)low * (uint64_t)square;
	const uint32_t v = high | (uint32_t)(low_product >> 32);

	const uint32_t y = __fix16_sqrt_inverse(v);
	const uint32_t root = __fix16_sqrt_high_mul(v, y);
	const uint32_t r = root + (__fix16_sqrt_high_mul((v << FIX16_SQRT_N_SHIFT) - (root * root), y)
	    >> FIX16_SQRT_REST_SHIFT);

	/* (M >> 16) - r^2, its low word: the rest is under 2^32. */
	const uint32_t rest = (uint32_t)((((uint64_t)v << 32) | (uint32_t)low_product) >> 16) - (r * r);
	const uint32_t wide = (r << FIX16_SQRT_WIDE_SHIFT) +
	    (__fix16_sqrt_high_mul(rest, y) >> FIX16_SQRT_WIDE_REST_SHIFT);

	/* wide >> k, and its k dropped bits on top of the low word. wide is floor(sqrt(M)) or one under, so the shift is
	 * short only when those bits are all ones, when their word plus 2^(32 - k) wraps to 0. Only then is the square of
	 * the next root taken: never for most lengths, whose k is 8 or more. */
	const uint64_t shifted = (uint64_t)wide * (uint64_t)back;
	const uint32_t result = (uint32_t)(shifted >> 32);

	if (__builtin_expect((uint32_t)((uint32_t)shifted + back) != 0, 1)) {
		return result;
	}

	/* The next root times 2^k is wide + 1, its low bits being all ones, and its square against M says as the root's
	 * against n would, without n kept until here. wide + 1 is 2^32 only for n near 2^62: then its square is past M. */
	const uint32_t next = wide + 1;
	const uint64_t m = ((uint64_t)v << 32) | (uint32_t)low_product;

	return result + (((next != 0) && (((uint64_t)next * (uint64_t)next) <= m)) ? 1U : 0U);
}

#endif /* !_JANUS_GAMEMATH_FIX16_SQRT_INTERNAL_H_ */
