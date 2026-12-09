/**
 *    Name:         math3d_view.c
 *    Description:  The distance from the eye to the screen for a given tangent of half the field of view, and for a
 *                  field of view taken at its nearest step (#576): math3d_view_distance_tan_calc and
 *                  math3d_view_distance_fov_calc, the rules math3d.h states
 *    Version:      0.2.0
 *    Created:      08-12-2026
 *    Modified:     09-12-2026 (0.2.0: the field of view's tangent from fix16_tan_trunc_step4's 16 KB table, #623)
 *    Author:       Sebastian Toyos
 *
 *    Its own file, apart from math3d.c, because it is plain C with no SH-2 register: the PC checks of libsgl build
 *    it as it is (sdk/tests/sgl_list.py with --cc, over gamemath_host's headers).
 */

#include <stdint.h>

#include <gamemath/fix16/fix16_trig_trunc.h>
#include <gamemath/math3d.h>

/* (w / 2) / |t|, rounded down, saturated (math3d.h). w / 2 is a whole number of dots shifted up 32: the quotient
 * of a 16.16 value by a 16.16 value is a 16.16 value only with the dividend's 16 extra bits. */
#define VIEW_DISTANCE_DIVIDEND_SHIFT	32

fix16_t
math3d_view_distance_tan_calc(int16_t screen_width, fix16_t tan_half)
{
	const uint32_t size = (tan_half < 0) ? (0U - (uint32_t)tan_half) : (uint32_t)tan_half;

	if (size == 0U) {
		return MATH3D_VIEW_DISTANCE_MAX;
	}

	const uint64_t dividend = (uint64_t)(uint32_t)(screen_width / 2) << VIEW_DISTANCE_DIVIDEND_SHIFT;
	const uint64_t quotient = dividend / size;

	return (quotient < (uint64_t)MATH3D_VIEW_DISTANCE_MAX) ? (fix16_t)quotient : MATH3D_VIEW_DISTANCE_MAX;
}

fix16_t
math3d_view_distance_fov_calc(int16_t screen_width, angle_t fov_angle, uint32_t step_shift)
{
	/* The nearest step n, a half step rounded up, and the half of the angle n 2^step_shift (math3d.h): with a step
	 * of 8 or more a multiple of 4, whose tangent fix16_tan_trunc_step4 gives word for word as fix16_tan_trunc. */
	const uint32_t steps = ((uint32_t)(uint16_t)fov_angle + ((1UL << step_shift) >> 1)) >> step_shift;
	const angle_t half = (angle_t)(uint16_t)(steps << (step_shift - 1U));

	return math3d_view_distance_tan_calc(screen_width, fix16_tan_trunc_step4(half));
}
