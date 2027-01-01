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
 * | Functions                                          | Table     | Largest error | Cycles, the pair |
 * |----------------------------------------------------|-----------|---------------|------------------|
 * | fix16_sin, fix16_cos, fix16_sincos                 | 4 KB      | 396.05        | 52 to 53         |
 * | fix16_sin_lerp, fix16_cos_lerp, fix16_sincos_lerp  | the same  | 1.70          | 96 to 98         |
 * | fix16_sin_trunc, ... (gamemath/fix16/fix16_trig_trunc.h) | 32 KB | under 1     | 64 to 77         |
 *
 * The cycles are a call's with the loop and the hash of sdk/tests/fix16_sin_lerp.py, 35 without the call, on the
 * native emulator. fix16_sincos_lerp is not the faster of the two finer ones: what it saves is the 32 KB table.
 * The errors are in steps of 1/65536, over all 65536 angles. The first reads the table's entry below the angle, so the
 * value stays the same for 64 angles and then jumps: a slow turn made with it moves in those jumps. For a slow turn
 * take fix16_sincos_trunc where the program can spend its 32 KB, and fix16_sincos_lerp where it can't; the
 * rotations that take a sine and cosine pair (gamemath/fix16/fix16_mat43.h, #590) take any of the three.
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

/// @brief Returns the sine of an angle on the line between the two entries of fix16_sin's table around it (#1268).
///
/// @details With T the table's 1024 entries, each sin(2 pi i / 1024) * 65536 cut toward zero, i the angle's
/// top 10 bits and w its low 6: T[i] + ((T[i + 1] - T[i]) * w + 32) / 64, the quotient rounded down. At a multiple of
/// 64 it is fix16_sin's word. The error is at most 1.70 steps of 1/65536 (sdk/tests/fix16_sin_lerp.py; the same
/// product cut down instead of rounded would give 2.19).
///
/// @param angle The angle whose sine to compute.
///
/// @return The sine of angle, in fix16_t.
///
/// ### Example
/// @code{.c}
/// fix16_t sine = fix16_sin_lerp(DEG2ANGLE(30.1));
/// @endcode
extern fix16_t fix16_sin_lerp(angle_t angle);

/// @brief Returns the cosine of an angle as fix16_sin_lerp returns the sine: fix16_sin_lerp of the angle plus a
/// quarter turn (#1268).
///
/// @param angle The angle whose cosine to compute.
///
/// @return The cosine of angle, in fix16_t.
///
/// ### Example
/// @code{.c}
/// fix16_t cosine = fix16_cos_lerp(DEG2ANGLE(30.1));
/// @endcode
extern fix16_t fix16_cos_lerp(angle_t angle);

/// @brief Computes the sine and the cosine of an angle, each as fix16_sin_lerp and fix16_cos_lerp give it (#1268).
///
/// @param angle The angle to evaluate.
/// @param[out] result_sin Where the sine result is written.
/// @param[out] result_cos Where the cosine result is written.
///
/// @cost 98.2 cycles a call with its loop and hash, against fix16_sincos's 53.3 and fix16_sincos_trunc's 76.9, the
/// 	angles 97 apart from call to call; one apart, a slow turn, 96.4, 52.1 and 63.9. The same loop with no call is
/// 	35.1. On the native emulator (sdk/tests/fix16_sin_lerp.py).
///
/// ### Example
/// @code{.c}
/// fix16_t sine, cosine;
/// fix16_sincos_lerp(DEG2ANGLE(30.1), &sine, &cosine);
/// @endcode
extern void fix16_sincos_lerp(angle_t angle, fix16_t *result_sin,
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

static inline fix16_t cos_lerp(angle_t angle) { return fix16_cos_lerp(angle); }

static inline fix16_t sin_lerp(angle_t angle) { return fix16_sin_lerp(angle); }

static inline void sincos_lerp(angle_t angle, fix16_t& out_sin, fix16_t& out_cos) {
    fix16_sincos_lerp(angle, &out_sin, &out_cos);
}
#endif /* __cplusplus */

/// @}

#endif /* !_JANUS_GAMEMATH_FIX16_TRIG_H_ */
