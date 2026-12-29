/**
 *    Name:         fix16_trig_trunc.h
 *    Description:  The sine, cosine and tangent of a 16-bit angle at every one of its 65536 steps, truncated toward
 *                  zero, and a value read from the program's own table at the angle's nearest step (#576)
 *    Version:      0.2.2
 *    Created:      08-12-2026
 *    Modified:     18-12-2026 (0.2.2: an example for every function, #44);
 *                  13-12-2026 (0.2.1: a doc comment for every public name, #44);
 *                  09-12-2026 (0.2.0: fix16_tan_trunc_step4, the tangent at the step of 4 below from a 16 KB table,
 *                  #623; 0.1.1: the table's read builds in C++, where angle_t is a struct)
 *    Author:       Sebastian Toyos
 *
 *    The rule, the same for the three: for the angle a (angle_t's 16 bits, 0 to 65535, 65536 a turn) and
 *    x = 2 pi a / 65536, the result is the true value times 65536, truncated toward zero, as a fix16_t:
 *
 *    - fix16_sin_trunc(a)  = trunc(sin(x) * 65536): from -1.0 to 1.0, both reached (a = 49152 and 16384);
 *    - fix16_cos_trunc(a)  = trunc(cos(x) * 65536) = fix16_sin_trunc(a + 16384): the identity is exact for the true
 *      values, so it is for their truncations;
 *    - fix16_tan_trunc(a)  = trunc(tan(x) * 65536). At a quarter and three quarters of a turn (16384, 49152) the
 *      tangent has no value: the function gives FIX16_TAN_TRUNC_POLE, fix16's largest. Next to them the true value
 *      fits: tan(2 pi 16383 / 65536) is 10430.4, under fix16's 32768.
 *
 *    Truncation toward zero keeps every symmetry of the true values (it is odd), so a negative angle's sine is the
 *    positive one's negated, word for word, and the tables hold a quarter of a turn (fix16_trig_trunc.c and
 *    fix16_tan_trunc.c, written by gen_trig_trunc.py from the rule). The sine and cosine's table is 32 KB, the
 *    tangent's 64 KB, each in its own object file: a program links only the one it calls.
 *
 *    fix16_tan_trunc_step4(a) = fix16_tan_trunc(a with its 2 lowest bits cleared): the tangent at the angle's step
 *    of 4 below, from the same quarter's values at every 4th angle, 16 KB in its own object file
 *    (fix16_tan_trunc_step4.c, #623). For a multiple of 4 it is fix16_tan_trunc word for word; a field of view's
 *    half taken at a step of 8 angles or more is always one (math3d_view_distance_fov_calc, gamemath/math3d.h).
 *
 *    gamemath's older fix16_sin, fix16_cos, fix16_sincos and fix16_tan (fix16_trig.h) are unchanged: they read a
 *    table of 1024 steps, the angle's top 10 bits, which this rule's test takes as its control.
 *
 *    The program's own table: fix16_angle_table_nearest_get reads a table the caller gives, one value for every
 *    2^step_shift angles, at the angle's nearest step, a half step rounded up. Rounding up from the turn's last
 *    step reaches 65536 >> step_shift, so the table holds (65536 >> step_shift) + 1 values: the last is the
 *    caller's for the angles in the turn's last half step. What the values mean is the caller's: a table of
 *    tangents of half the angle (a field of view's) is read the same way.
 */

/**
 * @file
 * @brief The sine, cosine and tangent of a 16-bit angle at every one of its 65536 steps, truncated toward zero, and a
 * value read from the program's own table at the angle's nearest step (#576).
 */

#ifndef _JANUS_GAMEMATH_FIX16_TRIG_TRUNC_H_
#define _JANUS_GAMEMATH_FIX16_TRIG_TRUNC_H_

#include <stdint.h>

#include <gamemath/angle.h>
#include <gamemath/fix16.h>

__BEGIN_DECLS

/// @addtogroup MATH_FIX16_TRIG
/// @{

/// The tangent fix16_tan_trunc gives at a quarter and three quarters of a turn, where the true one has no value:
/// fix16's largest, 32767.99998.
#define FIX16_TAN_TRUNC_POLE	((fix16_t)INT32_C(0x7FFFFFFF))

/// @brief The sine of the angle, trunc(sin(2 pi a / 65536) * 65536) (the file's header).
///
/// @param angle The angle, 65536 a turn.
/// @return trunc(sin(2 pi angle / 65536) * 65536).
///
/// ### Example
/// @code{.c}
/// fix16_t sine = fix16_sin_trunc(DEG2ANGLE(90.0)); // FIX16(1.0)
/// @endcode
extern fix16_t fix16_sin_trunc(angle_t angle);

/// @brief The cosine of the angle, trunc(cos(2 pi a / 65536) * 65536) (the file's header).
///
/// @param angle The angle, 65536 a turn.
/// @return trunc(cos(2 pi angle / 65536) * 65536).
///
/// ### Example
/// @code{.c}
/// fix16_t cosine = fix16_cos_trunc(DEG2ANGLE(90.0)); // 0
/// @endcode
extern fix16_t fix16_cos_trunc(angle_t angle);

/// @brief The sine and the cosine of the angle, each as fix16_sin_trunc and fix16_cos_trunc give it.
///
/// @param      angle      The angle, 65536 a turn.
/// @param[out] result_sin Its sine.
/// @param[out] result_cos Its cosine.
///
/// @cost 113.5 cycles a call with its loop and hash, against fix16_sincos's 64.8, on the native emulator
/// 	(sdk/tests/fix16_trig_trunc.py; docs/decisions.md, the truncated tables).
///
/// ### Example
/// @code{.c}
/// fix16_t sine, cosine;
/// fix16_sincos_trunc(DEG2ANGLE(30.0), &sine, &cosine);
/// @endcode
extern void fix16_sincos_trunc(angle_t angle, fix16_t *result_sin, fix16_t *result_cos);

/// @brief The sine and the cosine of the angle taken at its step below, for a turn of fewer steps.
///
/// @details The angle's lowest step_shift bits are cleared, a = (angle >> step_shift) << step_shift, and the
/// results are fix16_sincos_trunc's at a: a turn of 65536 >> step_shift steps, every angle within a step giving its
/// first angle's values. With step_shift 1 the turn has 32768 steps and a and a + 1 give the same values for every
/// even a; with 0 it is fix16_sincos_trunc.
///
/// @param      angle      The angle, 65536 a turn.
/// @param      step_shift The step, a power of two: 0 to 15.
/// @param[out] result_sin Its sine.
/// @param[out] result_cos Its cosine.
///
/// ### Example
/// @code{.c}
/// fix16_t sine, cosine;
/// fix16_sincos_trunc_step(DEG2ANGLE(30.0), 2, &sine, &cosine);
/// @endcode
extern void fix16_sincos_trunc_step(angle_t angle, uint32_t step_shift, fix16_t *result_sin, fix16_t *result_cos);

/// @brief The tangent of the angle, trunc(tan(2 pi a / 65536) * 65536); FIX16_TAN_TRUNC_POLE at 16384 and 49152.
///
/// @param angle The angle, 65536 a turn.
/// @return trunc(tan(2 pi angle / 65536) * 65536); FIX16_TAN_TRUNC_POLE at 16384 and 49152.
///
/// @cost 67.6 cycles a call with its loop and hash, against fix16_tan's 76.7, on the native emulator
/// 	(sdk/tests/fix16_trig_trunc.py; docs/decisions.md, the truncated tables).
///
/// ### Example
/// @code{.c}
/// fix16_t tangent = fix16_tan_trunc(DEG2ANGLE(45.0));
/// if (fix16_tan_trunc(DEG2ANGLE(90.0)) == FIX16_TAN_TRUNC_POLE) {
/// 	// a quarter turn has no tangent
/// }
/// @endcode
extern fix16_t fix16_tan_trunc(angle_t angle);

/// @brief The tangent of the angle taken at its step of 4 below: fix16_tan_trunc(a & ~3), from a 16 KB table (the
/// file's header).
///
/// @param angle The angle, 65536 a turn; its 2 lowest bits are cleared before the lookup.
/// @return fix16_tan_trunc of the angle with its 2 lowest bits cleared, from a 16 KB table.
///
/// @cost 65.3 cycles a call, against fix16_tan_trunc's 64.7, on the native emulator (sdk/tests/fix16_trig_trunc.py;
/// 	docs/decisions.md, #623).
///
/// ### Example
/// @code{.c}
/// fix16_t tangent = fix16_tan_trunc_step4(DEG2ANGLE(45.0));
/// @endcode
extern fix16_t fix16_tan_trunc_step4(angle_t angle);

/// @brief The value of the caller's table at the angle's nearest step (the file's header).
///
/// @param table      One value for every 2^step_shift angles, (65536 >> step_shift) + 1 of them.
/// @param step_shift The table's step, a power of two: 0 to 16.
/// @param angle      The angle, 65536 a turn.
///
/// @returns table[(angle + 2^step_shift / 2) >> step_shift].
///
/// ### Example
/// @code{.c}
/// // the program's own table: a value every 2^10 angles, 65 of them for the whole turn
/// extern const fix16_t half_tangents[65];
/// fix16_t value = fix16_angle_table_nearest_get(half_tangents, 10, DEG2ANGLE(22.5));
/// @endcode
static inline fix16_t __always_inline
fix16_angle_table_nearest_get(const fix16_t *table, uint32_t step_shift, angle_t angle)
{
	/* angle_t is signed: its 16 bits are taken as 0 to 65535, a turn. In C++ angle_t is a struct whose 16 bits are
	 * its value (gamemath/angle.h). */
#if defined(__cplusplus)
	const uint32_t steps = (uint32_t)(uint16_t)angle.value + ((1UL << step_shift) >> 1);
#else
	const uint32_t steps = (uint32_t)(uint16_t)angle + ((1UL << step_shift) >> 1);
#endif /* __cplusplus */

	return table[steps >> step_shift];
}

/// @}

__END_DECLS

#endif /* !_JANUS_GAMEMATH_FIX16_TRIG_TRUNC_H_ */
