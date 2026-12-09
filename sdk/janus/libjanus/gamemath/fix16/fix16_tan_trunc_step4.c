/**
 *    Name:         fix16_tan_trunc_step4.c
 *    Description:  The tangent of a 16-bit angle taken at its step of 4 below, truncated toward zero (#623): the rule
 *                  is fix16_trig_trunc.h's, the first quarter's values at every 4th angle gen_trig_trunc.py's
 *    Version:      0.1.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Its own file, apart from fix16_tan_trunc.c, so that a program that takes the tangent only at multiples of 4
 *    links this 16 KB table and not the 64 KB one: math3d_view_distance_fov_calc's half angle is always such a
 *    multiple (math3d.h), and slPerspective's distance with the 64 KB table no longer fitted in sgl_list's depth
 *    program, 26152 bytes into SGL's system area (round s484b's join, 09-12-2026).
 */

#include <stdint.h>

#include <gamemath/fix16/fix16_trig_trunc.h>

#include "fix16_tan_trunc_step4.inc"

/* The table's step, 4 angles, as a shift; the tangent's period, half a turn, and the quarter turn where it has no
 * value, in angle_t's steps. */
#define TAN4_SHIFT		2U
#define TAN4_HALF		32768U
#define TAN4_HALF_MASK		((TAN4_HALF - 1U) & ~((1U << TAN4_SHIFT) - 1U))
#define TAN4_QUARTER		16384U

fix16_t
fix16_tan_trunc_step4(angle_t angle)
{
	/* The angle's 2 lowest bits cleared, and the rest as fix16_tan_trunc: tan(32768 + a) = tan(a), and in the
	 * second quarter tan(32768 - h) = -tan(h), with 32768 - h a multiple of 4 too (fix16_tan_trunc.c). */
	const uint32_t h = (uint16_t)angle & TAN4_HALF_MASK;

	if (h < TAN4_QUARTER) {
		return (fix16_t)_fix16_tan_trunc_step4_quarter[h >> TAN4_SHIFT];
	}
	if (h == TAN4_QUARTER) {
		return FIX16_TAN_TRUNC_POLE;
	}

	return -(fix16_t)_fix16_tan_trunc_step4_quarter[(TAN4_HALF - h) >> TAN4_SHIFT];
}
