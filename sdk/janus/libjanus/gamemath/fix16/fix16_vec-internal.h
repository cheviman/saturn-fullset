/**
 *    Name:         fix16_vec-internal.h
 *    Description:  What fix16_vec2.c and fix16_vec3.c share to take a vector's length and unit vector for any
 *                  vector fix16 holds (#136, #302): the vector scaled by a power of two into [16, 32), one DIVU
 *                  reciprocal 2^48 / length, each unit component rounded from it, and the length scaled back and
 *                  saturated at fix16's largest. Private to gamemath: not installed.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_GAMEMATH_FIX16_VEC_INTERNAL_H_
#define _JANUS_GAMEMATH_FIX16_VEC_INTERNAL_H_

#include <stdint.h>

#include <cpu/divu.h>

#include <gamemath/fix16.h>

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
 * so the unit vector is the scaled vector's. */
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

/* The power of two that brings a vector whose largest component's magnitude is largest (not 0) into
 * [FIX16_VEC_SCALED_MIN, FIX16_VEC_SCALED_LIMIT): the vector is scaled by 2^-shift. */
static inline int32_t __always_inline
__fix16_vec_scale_shift(uint32_t largest)
{
	int32_t shift = 0;

	/* At most 11 steps down (from 2^31) or 20 up (from one step): the SH-2 has no count of leading zeros. */
	while (largest >= FIX16_VEC_SCALED_LIMIT) {
		largest >>= 1;
		shift++;
	}

	while (largest < FIX16_VEC_SCALED_MIN) {
		largest <<= 1;
		shift--;
	}

	return shift;
}

static inline fix16_t __always_inline
__fix16_vec_shifted(fix16_t value, int32_t shift)
{
	if (shift >= 0) {
		/* Arithmetic: a negative component stays negative (GCC's >> on a signed value). */
		return (value >> shift);
	}

	/* Left as unsigned: shifting a negative value left is undefined in C. The scaled value fits, since the
	 * largest component's magnitude ends under FIX16_VEC_SCALED_LIMIT. */
	return (fix16_t)((uint32_t)value << (uint32_t)(-shift));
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

/* The scaled vector's length back at the vector's scale, fix16's largest when it is past it. */
static inline fix16_t __always_inline
__fix16_vec_length_unscaled(fix16_t length, int32_t shift)
{
	if (shift < 0) {
		return (length >> (-shift));
	}

	if (length > (FIX16_VEC_LENGTH_MAX >> shift)) {
		return FIX16_VEC_LENGTH_MAX;
	}

	return (length << shift);
}

#endif /* !_JANUS_GAMEMATH_FIX16_VEC_INTERNAL_H_ */
