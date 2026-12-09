/**
 *    Name:         fix16_trig_trunc.h
 *    Description:  What libsgl's math.c and perspective.c take from gamemath's fix16_trig_trunc.h, for building
 *                  them on the PC (sgl_list.py, sgl_registers.py and sgl_math_records.py with --cc, #576)
 *    Version:      0.1.1
 *    Created:      08-12-2026
 *    Modified:     09-12-2026 (0.1.1: fix16_tan_trunc_step4, #623)
 *    Author:       Sebastian Toyos
 *
 *    gamemath's header takes angle.h and fix16.h, written for GCC on the SH-2. This folder stands first on the
 *    PC's include path, so <gamemath/fix16/fix16_trig_trunc.h> is this file there: the same declarations over
 *    fix16_mat43.h's types, and gamemath's own fix16_trig_trunc.c, fix16_tan_trunc.c and fix16_tan_trunc_step4.c
 *    compiled as they are
 *    (they are plain C). The rule is gamemath's header's; this one only declares it.
 */

#ifndef GAMEMATH_HOST_FIX16_TRIG_TRUNC_H
#define GAMEMATH_HOST_FIX16_TRIG_TRUNC_H

#include <stdint.h>

#include <gamemath/fix16/fix16_mat43.h>

/* angle_t: 16 bits, a turn (gamemath/angle.h). */
typedef int16_t angle_t;

#ifndef __always_inline
#define __always_inline
#endif

#define FIX16_TAN_TRUNC_POLE	((fix16_t)0x7FFFFFFF)

fix16_t fix16_sin_trunc(angle_t angle);
fix16_t fix16_cos_trunc(angle_t angle);
void fix16_sincos_trunc(angle_t angle, fix16_t *result_sin, fix16_t *result_cos);
void fix16_sincos_trunc_step(angle_t angle, uint32_t step_shift, fix16_t *result_sin, fix16_t *result_cos);
fix16_t fix16_tan_trunc(angle_t angle);
fix16_t fix16_tan_trunc_step4(angle_t angle);

static inline fix16_t __always_inline
fix16_angle_table_nearest_get(const fix16_t *table, uint32_t step_shift, angle_t angle)
{
	const uint32_t steps = (uint32_t)(uint16_t)angle + ((1UL << step_shift) >> 1);

	return table[steps >> step_shift];
}

#endif /* !GAMEMATH_HOST_FIX16_TRIG_TRUNC_H */
