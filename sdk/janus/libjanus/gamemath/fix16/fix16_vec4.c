/**
 *    Name:         fix16_vec4.c
 *    Description:  gamemath's 4-vector: its dot product, its length and its unit vector (#96)
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The length and the unit vector are fix16_vec3.c's and fix16_vec2.c's, with fix16_vec-internal.h's helpers: the
 *    vector scaled by a power of two into [16, 32) and one DIVU reciprocal. Four components are the most those take: the
 *    scaled squared length is under 4 * 2^26 = 2^28, which times the 2^4 __fix16_vec_sqrt gives it is still 32 bits, and
 *    the length is under 2^22, so the reciprocal 2^48 / length is in (2^26, 2^28].
 */

#include <gamemath/fix16/fix16_vec4.h>

#include "fix16_vec-internal.h"

/* False for the zero vector, which has no such scale. */
static inline bool __always_inline
_vec4_scale(const fix16_vec4_t *v0, fix16_vec4_t *scaled, __fix16_vec_scale_t *scale)
{
	const uint32_t largest = __fix16_vec_magnitude(v0->x) | __fix16_vec_magnitude(v0->y) |
		__fix16_vec_magnitude(v0->z) | __fix16_vec_magnitude(v0->w);

	if (largest == 0) {
		return false;
	}

	*scale = __fix16_vec_scale_get(largest);

	if (scale->direction == FIX16_VEC_SCALE_DOWN) {
		scaled->x = __fix16_vec_scaled_down(v0->x, scale->complement);
		scaled->y = __fix16_vec_scaled_down(v0->y, scale->complement);
		scaled->z = __fix16_vec_scaled_down(v0->z, scale->complement);
		scaled->w = __fix16_vec_scaled_down(v0->w, scale->complement);
	} else if (scale->direction == FIX16_VEC_SCALE_UP) {
		scaled->x = __fix16_vec_scaled_up(v0->x, scale->power);
		scaled->y = __fix16_vec_scaled_up(v0->y, scale->power);
		scaled->z = __fix16_vec_scaled_up(v0->z, scale->power);
		scaled->w = __fix16_vec_scaled_up(v0->w, scale->power);
	} else {
		*scaled = *v0;
	}

	return true;
}

//ok, 24-12-2026
fix16_t
fix16_vec4_dot(const fix16_vec4_t *v0, const fix16_vec4_t *v1)
{
	return fix16_vec4_inline_dot(v0, v1);
}

//ok, 24-12-2026
fix16_t
fix16_vec4_length(const fix16_vec4_t *v0)
{
	fix16_vec4_t scaled;
	__fix16_vec_scale_t scale;

	if (!_vec4_scale(v0, &scaled, &scale)) {
		return 0;
	}

	const fix16_t length = __fix16_vec_sqrt(fix16_vec4_inline_dot(&scaled, &scaled));

	return __fix16_vec_length_unscaled(length, &scale);
}

//ok, 24-12-2026
void
fix16_vec4_normalized(const fix16_vec4_t *v0, fix16_vec4_t *result)
{
	fix16_vec4_t scaled;
	__fix16_vec_scale_t scale;

	if (!_vec4_scale(v0, &scaled, &scale)) {
		fix16_vec4_set(0, 0, 0, 0, result);

		return;
	}

	const fix16_t length = __fix16_vec_sqrt(fix16_vec4_inline_dot(&scaled, &scaled));
	const int32_t reciprocal = __fix16_vec_reciprocal(length);

	result->x = __fix16_vec_unit_component(scaled.x, reciprocal);
	result->y = __fix16_vec_unit_component(scaled.y, reciprocal);
	result->z = __fix16_vec_unit_component(scaled.z, reciprocal);
	result->w = __fix16_vec_unit_component(scaled.w, reciprocal);
}
