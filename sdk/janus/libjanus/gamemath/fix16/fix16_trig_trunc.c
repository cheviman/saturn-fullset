/**
 *    Name:         fix16_trig_trunc.c
 *    Description:  The sine and cosine of a 16-bit angle at every one of its 65536 steps, truncated toward zero
 *                  (#576): the rule is fix16_trig_trunc.h's, the quarter wave gen_trig_trunc.py's
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    //ok, 08-12-2026: the 65536 angles' sine and cosine checked against the exact values (fix16_trig_trunc.py).
 */

#include <stdint.h>

#include <gamemath/fix16/fix16_trig_trunc.h>

#include "fix16_sin_trunc.inc"

/* A quarter turn in angle_t's steps, and the field of an angle that picks the quarter (its top two bits). */
#define TRIG_QUARTER		16384U
#define TRIG_QUARTER_MASK	(TRIG_QUARTER - 1U)
#define TRIG_QUARTER_SHIFT	14
/* sin(16384), a quarter turn: 1.0 in 16.16, the one value the quarter wave's 16 bits don't hold. */
#define TRIG_ONE		((fix16_t)0x00010000)

/* The sine of the angle's 16 bits a, from the quarter wave: in the second quarter sin(16384 + q) = sin(16384 - q),
 * in the second half sin(32768 + a) = -sin(a). Both are exact for the true values, and truncation toward zero is
 * odd, so for the table's too (fix16_trig_trunc.h). */
static inline fix16_t __always_inline
_sin_trunc(uint32_t a)
{
	const uint32_t q = a & TRIG_QUARTER_MASK;
	const uint32_t quarter = (a >> TRIG_QUARTER_SHIFT) & 3U;
	fix16_t value;

	if ((quarter & 1U) == 0U) {
		value = (fix16_t)_fix16_sin_trunc_quarter[q];
	} else if (q == 0U) {
		value = TRIG_ONE;
	} else {
		value = (fix16_t)_fix16_sin_trunc_quarter[TRIG_QUARTER - q];
	}

	return (quarter & 2U) ? -value : value;
}

fix16_t
fix16_sin_trunc(angle_t angle)
{
	return _sin_trunc((uint16_t)angle);
}

fix16_t
fix16_cos_trunc(angle_t angle)
{
	/* cos(x) = sin(x + a quarter turn), exact (fix16_trig_trunc.h). */
	return _sin_trunc((uint16_t)angle + TRIG_QUARTER);
}

void
fix16_sincos_trunc(angle_t angle, fix16_t *result_sin, fix16_t *result_cos)
{
	*result_sin = _sin_trunc((uint16_t)angle);
	*result_cos = _sin_trunc((uint16_t)angle + TRIG_QUARTER);
}

void
fix16_sincos_trunc_step(angle_t angle, uint32_t step_shift, fix16_t *result_sin, fix16_t *result_cos)
{
	/* The step's first angle: the lowest step_shift bits cleared (fix16_trig_trunc.h). */
	const uint32_t a = ((uint32_t)(uint16_t)angle >> step_shift) << step_shift;

	*result_sin = _sin_trunc(a);
	*result_cos = _sin_trunc(a + TRIG_QUARTER);
}
