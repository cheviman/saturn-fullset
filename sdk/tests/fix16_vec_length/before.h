/**
 *    Name:         before.h
 *    Description:  fix16_vec2_length, fix16_vec3_length and fix16_vec4_length as they were before #1270: the root of
 *                  the squared length of the vector scaled by a power of two, scaled back. main.c (the SH-2) and pc.c
 *                  (the PC) compare the library's against it. Not a library header: a test's copy.
 *    Version:      0.1.0
 *    Created:      01-01-2027
 *    Modified:     01-01-2027
 *    Author:       Sebastian Toyos
 */

#ifndef _FIX16_VEC_LENGTH_BEFORE_H_
#define _FIX16_VEC_LENGTH_BEFORE_H_

#include <gamemath/fix16/fix16_vec2.h>
#include <gamemath/fix16/fix16_vec3.h>
#include <gamemath/fix16/fix16_vec4.h>

/* gamemath's private header: the scale and the scaled vector's root, which didn't change. */
#include "fix16_vec-internal.h"

static inline fix16_t __always_inline
_before_scaled(fix16_t value, const __fix16_vec_scale_t *scale)
{
	if (scale->direction == FIX16_VEC_SCALE_DOWN) {
		return __fix16_vec_scaled_down(value, scale->complement);
	}

	if (scale->direction == FIX16_VEC_SCALE_UP) {
		return __fix16_vec_scaled_up(value, scale->power);
	}

	return value;
}

static __noinline fix16_t
_before_vec2_length(const fix16_vec2_t *v0)
{
	const uint32_t largest = __fix16_vec_magnitude(v0->x) | __fix16_vec_magnitude(v0->y);

	if (largest == 0) {
		return 0;
	}

	const __fix16_vec_scale_t scale = __fix16_vec_scale_get(largest);
	const fix16_vec2_t scaled = {
		.x = _before_scaled(v0->x, &scale),
		.y = _before_scaled(v0->y, &scale)
	};
	const fix16_t length = __fix16_vec_sqrt(fix16_vec2_sqr_length(&scaled));

	return __fix16_vec_length_unscaled(length, &scale);
}

static __noinline fix16_t
_before_vec3_length(const fix16_vec3_t *v0)
{
	const uint32_t largest = __fix16_vec_magnitude(v0->x) | __fix16_vec_magnitude(v0->y) |
		__fix16_vec_magnitude(v0->z);

	if (largest == 0) {
		return 0;
	}

	const __fix16_vec_scale_t scale = __fix16_vec_scale_get(largest);
	const fix16_vec3_t scaled = {
		.x = _before_scaled(v0->x, &scale),
		.y = _before_scaled(v0->y, &scale),
		.z = _before_scaled(v0->z, &scale)
	};
	const fix16_t length = __fix16_vec_sqrt(fix16_vec3_inline_dot(&scaled, &scaled));

	return __fix16_vec_length_unscaled(length, &scale);
}

static __noinline fix16_t
_before_vec4_length(const fix16_vec4_t *v0)
{
	const uint32_t largest = __fix16_vec_magnitude(v0->x) | __fix16_vec_magnitude(v0->y) |
		__fix16_vec_magnitude(v0->z) | __fix16_vec_magnitude(v0->w);

	if (largest == 0) {
		return 0;
	}

	const __fix16_vec_scale_t scale = __fix16_vec_scale_get(largest);
	const fix16_vec4_t scaled = {
		.x = _before_scaled(v0->x, &scale),
		.y = _before_scaled(v0->y, &scale),
		.z = _before_scaled(v0->z, &scale),
		.w = _before_scaled(v0->w, &scale)
	};
	const fix16_t length = __fix16_vec_sqrt(fix16_vec4_inline_dot(&scaled, &scaled));

	return __fix16_vec_length_unscaled(length, &scale);
}

#endif /* !_FIX16_VEC_LENGTH_BEFORE_H_ */
