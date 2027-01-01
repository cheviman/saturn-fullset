/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes <abra185@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_FIX16_TRIG_H_
#define _JANUS_GAMEMATH_FIX16_TRIG_H_

/**
 * @file
 * @brief Declares fixed-point 16-bit trigonometric functions (sin, cos, tan, sincos, atan2) for computing with angle_t
 * and fix16_t types.
 *
 * Three sines and cosines, by what a program needs:
 *
 * | Functions                                                | Table    | Largest error | Cycles, the pair |
 * |----------------------------------------------------------|----------|---------------|------------------|
 * | fix16_sin, fix16_cos, fix16_sincos                       | 4 KB     | 396.05        | 14, 17, 23       |
 * | fix16_sin_fine, fix16_cos_fine, fix16_sincos_fine        | the same | 1.96          | 34, 37, 44       |
 * | fix16_sin_trunc, ... (gamemath/fix16/fix16_trig_trunc.h) | 32 KB    | under 1       | 36, 53, 57       |
 *
 * The errors are in steps of 1/65536, over all 65536 angles. The cycles are a call's less its loop, on the native
 * emulator (sdk/tests/fix16_sin_fine.py): of angles one apart, of scattered angles, and of scattered angles in a loop
 * that reads other data too, so that the cache is shared.
 *
 * The first reads the table's entry below the angle, so the value stays the same for 64 angles and then jumps: a slow
 * turn made with it moves in those jumps. For a slow turn take fix16_sincos_fine, which needs no table of its own, and
 * fix16_sincos_trunc where every value has to be the true one cut toward zero. The rotations that take a sine and
 * cosine pair (gamemath/fix16/fix16_mat43.h, #590) take any of the three.
 */

#include <gamemath/angle.h>
#include <gamemath/fix16.h>

/* fix16_sin's table: 1024 entries a turn, entry i sin(2 pi i / 1024) * 65536 cut toward zero (fix16_trig.c). For the
 * inline functions below; a program reads it through them. */
#define __FIX16_SIN_TABLE_COUNT         (1024)
/* The angle's bits under the table's index, and half a step of the table in angle_t, to go to the nearest entry. */
#define __FIX16_SIN_TABLE_BELOW_BITS    (6)
#define __FIX16_SIN_TABLE_HALF_STEP     (1 << (__FIX16_SIN_TABLE_BELOW_BITS - 1))
/* The table is read by byte offset, the index times the 4 bytes of an entry: one shift by 4 and one mask. */
#define __FIX16_SIN_TABLE_OFFSET_SHIFT  (__FIX16_SIN_TABLE_BELOW_BITS - 2)
#define __FIX16_SIN_TABLE_OFFSET_MASK   ((__FIX16_SIN_TABLE_COUNT - 1) * 4)
#define __FIX16_SIN_TABLE_QUARTER       ((__FIX16_SIN_TABLE_COUNT / 4) * 4)
/* An angle_t unit in radians with 32 bits of fraction: 2 pi / 65536 * 2^32 = 411774.8, so that the product's high word,
 * the SH-2's MACH, is the result with no shift. */
#define __FIX16_ANGLE_UNIT_RADIANS      (411775)

__BEGIN_DECLS

extern const fix16_t __fix16_sin_table[__FIX16_SIN_TABLE_COUNT];

/// @addtogroup MATH_FIX16_TRIG
/// @{

/// @brief Returns the sine of an angle as a fixed-point 16.16 value.
///
/// @param angle The angle whose sine to compute.
///
/// @return The sine of angle, in fix16_t.
///
/// ### Example
/// @code{.c}
/// angle_t angle = DEG2ANGLE(45.0);
/// fix16_sin(angle);
/// @endcode
extern fix16_t fix16_sin(angle_t angle);

/// @brief Returns the cosine of an angle as a fixed-point 16.16 value.
///
/// @param angle The angle whose cosine to compute.
///
/// @return The cosine of angle, in fix16_t.
///
/// ### Example
/// @code{.c}
/// angle_t angle = DEG2ANGLE(45.0);
/// fix16_cos(angle);
/// @endcode
extern fix16_t fix16_cos(angle_t angle);

/// @brief Returns the tangent of an angle as a fixed-point 16.16 value: fix16_sincos's sine times 1/cos, the reciprocal
/// from the division unit (DIVU).
///
/// @note It divides with the DIVU: not from an interrupt handler (cpu/divu.h says who may, #765).
///
/// @param angle The angle whose tangent to compute.
///
/// @return The tangent of angle, in fix16_t.
///
/// ### Example
/// @code{.c}
/// angle_t angle = DEG2ANGLE(45.0);
/// fix16_tan(angle);
/// @endcode
extern fix16_t fix16_tan(angle_t angle);

/// @brief Computes both the sine and cosine of an angle at once, writing the results through the output pointers.
///
/// @param angle The angle to evaluate.
/// @param[out] result_sin Where the sine result is written.
/// @param[out] result_cos Where the cosine result is written.
///
/// ### Example
/// @code{.c}
/// angle_t angle = DEG2ANGLE(45.0);
/// fix16_t s, c;
/// fix16_sincos(angle, &s, &c);
/// @endcode
extern void fix16_sincos(angle_t angle, fix16_t *result_sin,
    fix16_t *result_cos);

/// @brief Computes the sine and the cosine of an angle from fix16_sin's table, the entry nearest to the angle turned by
/// what is left (#1272).
///
/// @details With S and C the table's sine and cosine at the multiple of 64 nearest to the angle, and k the rest, -32 to
/// 31 angle_t units, in radians: S + C * k and C - S * k, each product rounded down. What that leaves out, k * k / 2, is
/// 0.31 steps of 1/65536 at most; with the table's own cut and the product's, the error is at most 1.96 steps
/// (sdk/tests/fix16_sin_fine.py, over the 65536 angles). At a multiple of 64 both are fix16_sincos's words. Between two
/// neighbouring angles the value may step back by 1/65536 where the nearest entry changes.
///
/// It is inline: a call would cost it the cycles it gains on fix16_sincos_trunc.
///
/// @param angle The angle to evaluate.
/// @param[out] result_sin Where the sine result is written.
/// @param[out] result_cos Where the cosine result is written.
///
/// @cost The pair's cycles less its loop, fix16_sincos_fine, fix16_sincos_trunc and fix16_sincos: of angles one apart, a
/// 	slow turn, 34.2, 35.9 and 14.1; of scattered angles 37.4, 52.5 and 17.1; of scattered angles with 8 cache lines
/// 	of other data read between calls 43.7, 56.6 and 22.5. With the cache purged before each call, code and table, 89
/// 	against 80 to 118 of fix16_sincos_trunc, by where the linker puts it. On the native emulator
/// 	(sdk/tests/fix16_sin_fine.py).
///
/// ### Example
/// @code{.c}
/// fix16_t sine, cosine;
/// fix16_sincos_fine(DEG2ANGLE(30.1), &sine, &cosine);
/// @endcode
static inline void __always_inline
fix16_sincos_fine(angle_t angle, fix16_t *result_sin, fix16_t *result_cos)
{
    const uint8_t * const table = (const uint8_t *)__fix16_sin_table;
    /* The bits over the angle's 16 are its sign's, and the mask drops them. */
#if defined(__cplusplus)
    const uint32_t nearest = (uint32_t)angle.value + __FIX16_SIN_TABLE_HALF_STEP;
#else
    const uint32_t nearest = (uint32_t)angle + __FIX16_SIN_TABLE_HALF_STEP;
#endif /* __cplusplus */
    const uint32_t offset = (nearest >> __FIX16_SIN_TABLE_OFFSET_SHIFT) & __FIX16_SIN_TABLE_OFFSET_MASK;
    const int32_t rest = (int32_t)(nearest & ((1 << __FIX16_SIN_TABLE_BELOW_BITS) - 1)) - __FIX16_SIN_TABLE_HALF_STEP;
    const int32_t radians = rest * __FIX16_ANGLE_UNIT_RADIANS;
    const int32_t sine = *(const int32_t *)(table + offset);
    const int32_t cosine = *(const int32_t *)(table +
      ((offset + __FIX16_SIN_TABLE_QUARTER) & __FIX16_SIN_TABLE_OFFSET_MASK));

    /* The angle is negated for the cosine, and not the product, so that it is the sine's word a quarter turn on. */
    *result_sin = fix16_raw_from(sine + (int32_t)(((int64_t)cosine * radians) >> 32));
    *result_cos = fix16_raw_from(cosine + (int32_t)(((int64_t)sine * -radians) >> 32));
}

/// @brief Returns the sine of an angle as fix16_sincos_fine gives it (#1272).
///
/// @param angle The angle whose sine to compute.
///
/// @return The sine of angle, in fix16_t.
///
/// ### Example
/// @code{.c}
/// fix16_t sine = fix16_sin_fine(DEG2ANGLE(30.1));
/// @endcode
static inline fix16_t __always_inline
fix16_sin_fine(angle_t angle)
{
    fix16_t sine;
    fix16_t cosine;

    fix16_sincos_fine(angle, &sine, &cosine);

    return sine;
}

/// @brief Returns the cosine of an angle as fix16_sincos_fine gives it: fix16_sin_fine of the angle plus a quarter
/// turn (#1272).
///
/// @param angle The angle whose cosine to compute.
///
/// @return The cosine of angle, in fix16_t.
///
/// ### Example
/// @code{.c}
/// fix16_t cosine = fix16_cos_fine(DEG2ANGLE(30.1));
/// @endcode
static inline fix16_t __always_inline
fix16_cos_fine(angle_t angle)
{
    fix16_t sine;
    fix16_t cosine;

    fix16_sincos_fine(angle, &sine, &cosine);

    return cosine;
}

/// @brief Returns the angle of the point (x, y) from the positive x axis, within 0.8 of an angle_t unit (0.0044
/// degrees) of the exact one: the point is turned into the first eighth of a turn, the smaller size over the larger
/// from one division by the division unit, and that ratio's arctangent is read between the two nearest of a table's
/// 257 entries. The 0.8 is the sum of the final rounding (0.5), the table's rounding (0.125), the line between
/// entries (0.013) and the ratio's truncation to 2^-16 (0.16). The origin gives 0.
///
/// @note It divides with the DIVU: not from an interrupt handler (cpu/divu.h says who may, #765).
///
/// @param y The vertical component, in fix16_t.
/// @param x The horizontal component, in fix16_t.
///
/// @return The angle from the positive x-axis to the point (x, y), in angle_t.
///
/// ### Example
/// @code{.c}
/// fix16_t dy = FIX16(0.5), dx = FIX16(1.0);
/// angle_t a = fix16_atan2(dy, dx);
/// @endcode
extern angle_t fix16_atan2(fix16_t y, fix16_t x);

__END_DECLS

#if defined(__cplusplus)
static inline fix16_t cos(angle_t angle) { return fix16_cos(angle); }

static inline fix16_t sin(angle_t angle) { return fix16_sin(angle); }

static inline fix16_t tan(angle_t angle) { return fix16_tan(angle); }

static inline void sincos(angle_t angle, fix16_t& out_sin, fix16_t& out_cos) {
    fix16_sincos(angle, &out_sin, &out_cos);
}

static inline fix16_t cos_fine(angle_t angle) { return fix16_cos_fine(angle); }

static inline fix16_t sin_fine(angle_t angle) { return fix16_sin_fine(angle); }

static inline void sincos_fine(angle_t angle, fix16_t& out_sin, fix16_t& out_cos) {
    fix16_sincos_fine(angle, &out_sin, &out_cos);
}
#endif /* __cplusplus */

/// @}

#endif /* !_JANUS_GAMEMATH_FIX16_TRIG_H_ */
