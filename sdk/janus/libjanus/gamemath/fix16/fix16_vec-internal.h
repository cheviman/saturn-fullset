/**
 *    Name:         fix16_vec-internal.h
 *    Description:  What fix16_vec2.c and fix16_vec3.c share to take a vector's length and unit vector for any
 *                  vector fix16 holds (#136, #302): the vector scaled by a power of two into [16, 32), one DIVU
 *                  reciprocal 2^48 / length, each unit component rounded from it, and the length scaled back and
 *                  saturated at fix16's largest. Past 32.0 the length is the root of the 64-bit sum of the squares
 *                  instead (#1270). Private to gamemath: not installed.
 *                  Also the fast unit vector's reciprocal (#588): a table's guess of 1 / length and Newton steps,
 *                  multiplications only, instead of the exact root and the DIVU.
 *                  The scale as products by powers of two, without libgcc's shifts by a count (#627).
 *    Version:      0.5.0
 *    Created:      29-11-2026
 *    Modified:     01-01-2027 (0.5.0: the length past 32.0 from the 64-bit sum of the squares, #1270),
 *                  21-12-2026 (0.4.0: the length's root without fix16_sqrt's scale, the scale from the OR of the
 *                  components' magnitudes, #927), 10-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_GAMEMATH_FIX16_VEC_INTERNAL_H_
#define _JANUS_GAMEMATH_FIX16_VEC_INTERNAL_H_

#include <stdbool.h>
#include <stdint.h>

#include <cpu/divu.h>
#include <cpu/instructions.h>

#include <gamemath/fix16.h>

#include "fix16_sqrt-internal.h"

/* #136: the length and the unit vector are worked out on a copy of the vector scaled by a power of two, so its
 * largest component is in [FIX16_VEC_SCALED_MIN, FIX16_VEC_SCALED_LIMIT), 16.0 to 32.0. libyaul's took them from
 * the squared length of the vector itself, which overflows fix16 (32767) from a length of 181 on, and from a length
 * of 128 on libyaul's fix16_sqrt was already wrong: its loop was exact only under 2^30 (16384.0), past which the
 * remainder's shift lost its top bit (fix16_vec3.py measured the length 160.15 for 173.2, 28-11-2026). #301 made
 * it exact for every fix16, but the squared length's overflow still needs the scale. The scaled vector's squared
 * length is under n * 32^2 for n components (2048 for a 2-vector, 3072 for a 3-vector), inside fix16; its squares
 * add up to under 2^44, inside the 48 bits mac.l
 * keeps when SR's S bit is set (it then saturates the sum at 48 bits; S is not measured here), so the mac.l sum is
 * right whatever S is; and its largest component keeps 21 bits, so the scaling costs the length about one part in
 * 2^19 when the vector is scaled down, nothing when it is scaled up. A direction does not change with the scale,
 * so the unit vector is the scaled vector's; the length of a vector scaled down no longer comes from it (#1270). */
#define FIX16_VEC_SCALED_MIN            0x00100000UL
#define FIX16_VEC_SCALED_LIMIT          0x00200000UL

/* The unit vector is each scaled component times 2^48 / length, the top word of the 64-bit product: one DIVU
 * division for all the components, as libyaul's 1.0 / length, but with 26 bits or more in the reciprocal.
 * libyaul's kept 16 bits minus the length's integer bits, so even under 181 its unit vectors were off: (30, 40, 0)
 * gave x 0.59967, 21.6 steps under 0.6 (fix16_vec3.py, 28-11-2026), and at a length of 30000 its reciprocal is 2
 * steps, 0.92 for 1.0. The scaled length is in [2^20, 2^21.8) (16.0 to 32 * sqrt(3)), so the quotient is in
 * (2^26.2, 2^28], inside 31 bits: the DIVU divides DVDNTH:DVDNTL by DVSR as signed numbers, and a quotient past 32
 * signed bits would be its overflow, which this division never reaches. FIX16_VEC_RECIPROCAL_HIGH is 2^48's high
 * word, its low word 0. */
#define FIX16_VEC_RECIPROCAL_HIGH       0x00010000UL
#define FIX16_VEC_RECIPROCAL_LOW        0x00000000UL
/* Half of the product's low word: the component is rounded to the nearest step, not cut. */
#define FIX16_VEC_PRODUCT_HALF          0x80000000LL
#define FIX16_VEC_PRODUCT_SHIFT         32

/* fix16's largest value: the length of a vector whose components are near +-32768 is up to 32768 * sqrt(n), past
 * it, and the length functions give this instead (#136). */
#define FIX16_VEC_LENGTH_MAX            ((fix16_t)INT32_MAX)

static inline uint32_t __always_inline
__fix16_vec_magnitude(fix16_t value)
{
	/* As unsigned, so -32768.0 is 2^31 and not an overflow. */
	return ((value < 0) ? (0U - (uint32_t)value) : (uint32_t)value);
}

/* #627: the scale is a product by a power of two, not a shift by a count. The SH-2 shifts a register by 1, 2, 8
 * or 16 bits only (SH7604 Hardware Manual, table 2.15, p.38), so GCC turned `value >> shift` and `value << shift`,
 * whose count is known only at run time, into calls to libgcc's __ashrsi3 and __ashlsi3, one a component, each
 * call costing the caller the registers it clobbers (#588 measured the scale as most of the fast unit vector's 290
 * cycles). The loop that finds the scale doubles or halves two powers of two instead of counting, and each
 * component is then one product: dmuls.l or mul.l, 2 to 4 states each (table 2.13, pp.35-36), and the result is
 * the shift's own, bit for bit:
 * - scaled down by 2^n (n from 1 to 11: from 2^31 to 2^20): the component times 2^(16 - n), the 64-bit product's
 *   middle word (xtrct) is the component over 2^n rounded down, as the arithmetic shift right gives it; the length
 *   is scaled back up by the product with 2^n, past fix16 when the product passes INT32_MAX;
 * - scaled up by 2^n (n from 1 to 20: from one step to 2^20): the component times 2^n, the product's low word
 *   (mul.l), exact since the scaled component fits; the length is scaled back down by the high word of
 *   (2 * length) times 2^(31 - n), the length over 2^n rounded down, as the logical shift right gives it (2^(32 - n)
 *   would need 33 bits when n is 0, and the length doubled is under 2^23). */
#define FIX16_VEC_SCALE_DOWN_ONE        0x00010000UL
#define FIX16_VEC_SCALE_UP_ONE          0x80000000UL

/* Which way the vector is scaled. */
#define FIX16_VEC_SCALE_NONE            0
#define FIX16_VEC_SCALE_DOWN            1
#define FIX16_VEC_SCALE_UP              2

typedef struct {
	/* FIX16_VEC_SCALE_NONE, _DOWN or _UP. */
	uint32_t direction;
	/* 2^n, n the number of halvings or doublings: the length's multiplier scaled down, the components' up. */
	uint32_t power;
	/* 2^(16 - n) scaled down, the components' multiplier; 2^(31 - n) scaled up, the length's. */
	uint32_t complement;
} __fix16_vec_scale_t;

/* A small vector is first scaled up by 2^4 at a time (#927): a unit vector's largest component, 0.58 to 1.0, is up to 5
 * doublings away and takes one step of each size, and the farthest, 20 doublings, 5 steps instead of 20. Scaled down
 * there are 11 halvings at most, and the same step there cost the vectors from 32.0 to 256.0 more than it gave the
 * larger ones (10 cycles a call on fix16_vec3_length, native emulator, 21-12-2026). */
#define FIX16_VEC_SCALE_STEP            4
#define FIX16_VEC_SCALED_FAR_MIN        (FIX16_VEC_SCALED_MIN >> FIX16_VEC_SCALE_STEP)

/* The power of two that brings a vector into [FIX16_VEC_SCALED_MIN, FIX16_VEC_SCALED_LIMIT). `largest` is the OR of its
 * components' magnitudes, not 0: only its highest bit counts, since both ends are powers of two, and an OR's highest
 * bit is the largest one's (#927: the comparisons that picked the largest cost more than the two ORs). A caller that
 * uses one multiplier only leaves GCC to drop the other one's shifts. */
static inline __fix16_vec_scale_t __always_inline
__fix16_vec_scale_get(uint32_t largest)
{
	__fix16_vec_scale_t scale = {
		.direction = FIX16_VEC_SCALE_NONE,
		.power = 1,
		.complement = 0
	};

	/* At most 11 steps down (from 2^31) or 20 up (from one step): the SH-2 has no count of leading zeros. */
	if (largest >= FIX16_VEC_SCALED_LIMIT) {
		scale.direction = FIX16_VEC_SCALE_DOWN;
		scale.complement = FIX16_VEC_SCALE_DOWN_ONE;

		do {
			largest >>= 1;
			scale.power <<= 1;
			scale.complement >>= 1;
		} while (largest >= FIX16_VEC_SCALED_LIMIT);
	} else if (largest < FIX16_VEC_SCALED_MIN) {
		scale.direction = FIX16_VEC_SCALE_UP;
		scale.complement = FIX16_VEC_SCALE_UP_ONE;

		while (largest < FIX16_VEC_SCALED_FAR_MIN) {
			largest <<= FIX16_VEC_SCALE_STEP;
			scale.power <<= FIX16_VEC_SCALE_STEP;
			scale.complement >>= FIX16_VEC_SCALE_STEP;
		}

		while (largest < FIX16_VEC_SCALED_MIN) {
			largest <<= 1;
			scale.power <<= 1;
			scale.complement >>= 1;
		}
	}

	return scale;
}

/* A component scaled down: value * 2^(16 - n) over 2^16, the dmuls.l product's middle word. The product is under
 * 2^47 in magnitude, so its middle word is the whole quotient. */
static inline fix16_t __always_inline
__fix16_vec_scaled_down(fix16_t value, uint32_t complement)
{
	const int64_t product = (int64_t)value * (int64_t)(int32_t)complement;

	return (fix16_t)cpu_instr_xtrct((uint32_t)((uint64_t)product >> 32), (uint32_t)product);
}

/* A component scaled up: value * 2^n, as unsigned since a negative value's product is its low word all the same,
 * and the scaled value fits, the largest component's magnitude ending under FIX16_VEC_SCALED_LIMIT. */
static inline fix16_t __always_inline
__fix16_vec_scaled_up(fix16_t value, uint32_t power)
{
	return (fix16_t)((uint32_t)value * power);
}

/* The scaled vector's length from its squared length S, the bits fix16_sqrt(S) gives, without its search for the scale
 * (#927): S is in [2^24, 3 * 2^26) (a component of 16.0 alone, to three under 32.0), so S * 2^4 or S * 2^6 is in the
 * [2^30, 2^32) that __fix16_sqrt_scaled takes, and its root is the length times 2^2 or 2^3. */
#define FIX16_VEC_SQRT_SHIFT            4
#define FIX16_VEC_SQRT_MIN              0x40000000UL

static inline fix16_t __always_inline
__fix16_vec_sqrt(fix16_t sqr_length)
{
	const uint32_t v = (uint32_t)sqr_length << FIX16_VEC_SQRT_SHIFT;
	const bool low = (v < FIX16_VEC_SQRT_MIN);
	const uint32_t root = __fix16_sqrt_scaled(low ? (v << 2) : v) >> 2;

	return (fix16_t)(low ? (root >> 1) : root);
}

/* Starts the DIVU on 2^48 / length for the scaled vector's length; __fix16_vec_reciprocal_get reads the quotient.
 * Apart, so a caller can work while the DIVU divides (#304). */
static inline void __always_inline
__fix16_vec_reciprocal_start(fix16_t length)
{
	cpu_divu_64_32_set(FIX16_VEC_RECIPROCAL_HIGH, FIX16_VEC_RECIPROCAL_LOW, (uint32_t)length);
}

static inline int32_t __always_inline
__fix16_vec_reciprocal_get(void)
{
	return (int32_t)cpu_divu_quotient_get();
}

/* 2^48 / length for the scaled vector's length, through the DIVU. */
static inline int32_t __always_inline
__fix16_vec_reciprocal(fix16_t length)
{
	__fix16_vec_reciprocal_start(length);

	return __fix16_vec_reciprocal_get();
}

static inline fix16_t __always_inline
__fix16_vec_unit_component(fix16_t scaled, int32_t reciprocal)
{
	/* A 32 x 32 signed product, dmuls.l on the SH-2. */
	const int64_t product = ((int64_t)scaled * (int64_t)reciprocal) + FIX16_VEC_PRODUCT_HALF;

	return (fix16_t)(product >> FIX16_VEC_PRODUCT_SHIFT);
}

/* #588: the fast unit vector's reciprocal, 2^40 / sqrt(S) for the scaled vector's squared length S (a raw fix16),
 * which is 2^48 / length as __fix16_vec_reciprocal gives it, without the exact root and without the DIVU. It is
 * Quake III's fast inverse square root without its float trick, which the SH-2 has no floats for: the trick reads
 * a float's exponent, and the scale of #136 already is the exponent here, S being in [2^24, 3 * 2^26) for a
 * 3-vector (a component of 16.0 alone to three under 32.0) and [2^24, 2^27) for a 2-vector. A guess of
 * y = 2^42 / sqrt(S) comes from a table indexed by S's top bits, S >> 21 (8 to 95: S in units of 32.0), and Newton
 * steps on 1 / sqrt refine it, y' = y + y * (1 - h) / 2 with h = S * y^2 / 2^84 (1.0 when y is exact), each three
 * dmuls.l whose MACH is taken. Each step squares the guess's relative error e and leaves about -3/2 e^2; the
 * table's entries (gen_vec_newton.py writes them) leave e under 2.95% at the ends of their range (index 8, where a
 * range of 2^21 is widest against S), so the first step leaves under 0.13% and the second under 2.6e-6.
 *
 * The scales keep every product inside 32 signed bits and every MACH at 23 bits or more: y in (2^28.2, 2^30],
 * a = y^2 / 2^32 in (2^24.4, 2^28], s = S << 3 under 3 * 2^29, b = s * a / 2^32 = h * 2^23, and
 * (1 - h) * 2^23 << 8 = (1 - h) / 2 * 2^32, under 2^28 in magnitude after the table's guess. The reciprocal is
 * y >> 2. */
#define FIX16_VEC_NEWTON_INDEX_SHIFT    21
#define FIX16_VEC_NEWTON_INDEX_FIRST    8U
#define FIX16_VEC_NEWTON_INDEX_END      96U
#define FIX16_VEC_NEWTON_COUNT          (FIX16_VEC_NEWTON_INDEX_END - FIX16_VEC_NEWTON_INDEX_FIRST)
#define FIX16_VEC_NEWTON_S_SHIFT        3
/* h's 1.0: s * a / 2^32 = (S << 3) * (2^84 / S) / 2^64. */
#define FIX16_VEC_NEWTON_ONE            0x00800000L
#define FIX16_VEC_NEWTON_DELTA_SHIFT    8
#define FIX16_VEC_NEWTON_RECIPROCAL_SHIFT 2
/* Two steps: one step fewer leaves up to 86 steps of error on a unit component (fix16_vec_newton.py's control). */
#define FIX16_VEC_NEWTON_STEPS          2U

/* fix16_vec_newton.c, from gen_vec_newton.py: entry k for index FIX16_VEC_NEWTON_INDEX_FIRST + k. */
extern const int32_t __fix16_vec_newton_table[FIX16_VEC_NEWTON_COUNT];

/* One Newton step on y ~ 2^42 / sqrt(S), s being S << 3. */
static inline int32_t __always_inline
__fix16_vec_newton_step(int32_t y, int32_t s)
{
	const int32_t a = fix16_high_mul(y, y);
	const int32_t b = fix16_high_mul(s, a);
	/* As unsigned: (1 - h) is negative when y is over, and shifting a negative value left is undefined in C. */
	const int32_t delta = (int32_t)((uint32_t)(FIX16_VEC_NEWTON_ONE - b) << FIX16_VEC_NEWTON_DELTA_SHIFT);

	return (y + fix16_high_mul(y, delta));
}

/* 2^40 / sqrt(S) for the scaled vector's squared length S, the table's guess and `steps` Newton steps. The table and
 * the steps are arguments so fix16_vec_newton.py's controls run this same code with one step fewer or another
 * table: the library passes __fix16_vec_newton_table and FIX16_VEC_NEWTON_STEPS, constants, and the loop unrolls. */
static inline int32_t __always_inline
__fix16_vec_reciprocal_newton(fix16_t sqr_length, const int32_t *table, uint32_t steps)
{
	const uint32_t index = (uint32_t)sqr_length >> FIX16_VEC_NEWTON_INDEX_SHIFT;
	const int32_t s = (int32_t)((uint32_t)sqr_length << FIX16_VEC_NEWTON_S_SHIFT);

	int32_t y = table[index - FIX16_VEC_NEWTON_INDEX_FIRST];

	/* Unrolled: GCC's -O2 kept the two steps as a loop with its counter and branch (08-12-2026, the test's ELF). */
#pragma GCC unroll 4
	for (uint32_t i = 0; i < steps; i++) {
		y = __fix16_vec_newton_step(y, s);
	}

	return (int32_t)((uint32_t)y >> FIX16_VEC_NEWTON_RECIPROCAL_SHIFT);
}

/* The scaled vector's length back at the vector's scale, fix16's largest when it is past it. */
static inline fix16_t __always_inline
__fix16_vec_length_unscaled(fix16_t length, const __fix16_vec_scale_t *scale)
{
	if (scale->direction == FIX16_VEC_SCALE_UP) {
		/* (2 * length) * 2^(31 - n) / 2^32, dmulu.l's MACH. */
		const uint64_t product = (uint64_t)((uint32_t)length << 1) * (uint64_t)scale->complement;

		return (fix16_t)(uint32_t)(product >> 32);
	}

	if (scale->direction == FIX16_VEC_SCALE_DOWN) {
		/* length * 2^n, dmulu.l: past fix16 when it passes INT32_MAX, as length > (INT32_MAX >> n) told. */
		const uint64_t product = (uint64_t)(uint32_t)length * (uint64_t)scale->power;

		if (product > (uint64_t)FIX16_VEC_LENGTH_MAX) {
			return FIX16_VEC_LENGTH_MAX;
		}

		return (fix16_t)(uint32_t)product;
	}

	return length;
}

/* #1270: a vector with a component of FIX16_VEC_SCALED_LIMIT (32.0) or more in magnitude takes its length from the
 * 64-bit sum of the raw components' squares, which is the length's square in steps: nothing is scaled, so nothing is
 * dropped, and the length is the exact root's floor. Scaled down by 2^n, as #136 did, the components lose their n low
 * bits (n up to 11), and the length was up to about 3000 steps short near 32767.0 (fix16_vec_length.py's figures). Under 32.0
 * nothing is dropped by the scale, and the path before it stays, bit for bit. The sum is from 2^42 up; 2^62 or more is
 * a length past fix16's largest, which the length gives. */
#define FIX16_VEC_SUM_HIGH_LIMIT        (1UL << 30)

static inline fix16_t __always_inline
__fix16_vec_length_wide(uint64_t sum)
{
	if ((uint32_t)(sum >> 32) >= FIX16_VEC_SUM_HIGH_LIMIT) {
		return FIX16_VEC_LENGTH_MAX;
	}

	return (fix16_t)__fix16_sqrt_wide(sum);
}

/* A component's square: a 32 x 32 signed product, dmuls.l on the SH-2, as unsigned (up to 2^62). */
static inline uint64_t __always_inline
__fix16_vec_square(fix16_t value)
{
	return (uint64_t)((int64_t)value * (int64_t)value);
}

#endif /* !_JANUS_GAMEMATH_FIX16_VEC_INTERNAL_H_ */
