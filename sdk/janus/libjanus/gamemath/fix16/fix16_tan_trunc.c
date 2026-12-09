/**
 *    Name:         fix16_tan_trunc.c
 *    Description:  The tangent of a 16-bit angle at every one of its 65536 steps, truncated toward zero (#576): the
 *                  rule is fix16_trig_trunc.h's, the first quarter's values gen_trig_trunc.py's
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Its own file, apart from the sine's, so that the 64 KB of its table come only into a program that calls it.
 *
 *    //ok, 08-12-2026: the 65536 angles' tangent checked against the exact values (fix16_trig_trunc.py).
 */

#include <stdint.h>

#include <gamemath/fix16/fix16_trig_trunc.h>

#include "fix16_tan_trunc.inc"

/* The tangent's period, half a turn, and the quarter turn where it has no value, in angle_t's steps. */
#define TAN_HALF		32768U
#define TAN_HALF_MASK		(TAN_HALF - 1U)
#define TAN_QUARTER		16384U

fix16_t
fix16_tan_trunc(angle_t angle)
{
	/* tan(32768 + a) = tan(a), and in the second quarter tan(32768 - h) = -tan(h): exact for the true values, and
	 * truncation toward zero is odd, so for the table's too (fix16_trig_trunc.h). */
	const uint32_t h = (uint16_t)angle & TAN_HALF_MASK;

	if (h < TAN_QUARTER) {
		return (fix16_t)_fix16_tan_trunc_quarter[h];
	}
	if (h == TAN_QUARTER) {
		return FIX16_TAN_TRUNC_POLE;
	}

	return -(fix16_t)_fix16_tan_trunc_quarter[TAN_HALF - h];
}
