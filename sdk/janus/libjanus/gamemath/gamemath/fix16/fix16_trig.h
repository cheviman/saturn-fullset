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
 */

#include <gamemath/angle.h>
#include <gamemath/fix16.h>

__BEGIN_DECLS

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
#endif /* __cplusplus */

/// @}

#endif /* !_JANUS_GAMEMATH_FIX16_TRIG_H_ */
