/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Mattias Jansson
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <string.h>

#include <cpu/divu.h>

#include <gamemath/fix16/fix16_vec2.h>

#include "fix16_vec-internal.h"

/* #302: as fix16_vec3.c since #136, the length and the unit vector are worked out on the vector scaled by a power
 * of two into [16, 32), with fix16_vec-internal.h's helpers. libyaul's took them from the squared length of the
 * vector itself, which overflows fix16 from a length of 181 on, through fix16_sqrt, wrong from a length of 128 on
 * until #301, and made the unit vector with 1.0 / length through the DIVU, which keeps 16 bits minus the length's
 * integer bits. The scaled 2-vector's squared length is under 2 * 32^2 = 2048, inside fix16; its length is in
 * [2^20, 2^21.5), so the reciprocal 2^48 / length is in (2^26.5, 2^28]. */

/* The vector scaled by 2^-shift, its largest component in [FIX16_VEC_SCALED_MIN, FIX16_VEC_SCALED_LIMIT). False for
 * the zero vector, which has no such scale. */
static bool
_vec2_scale(const fix16_vec2_t *v0, fix16_vec2_t *scaled, int32_t *shift)
{
    uint32_t largest = __fix16_vec_magnitude(v0->x);
    const uint32_t y = __fix16_vec_magnitude(v0->y);

    if (y > largest) {
        largest = y;
    }

    if (largest == 0) {
        return false;
    }

    const int32_t s = __fix16_vec_scale_shift(largest);

    scaled->x = __fix16_vec_shifted(v0->x, s);
    scaled->y = __fix16_vec_shifted(v0->y, s);

    *shift = s;

    return true;
}

/* v0 / |v0| into result; result may be v0, since v0 is read whole before result is written. The zero vector
 * gives the zero vector, as libyaul's did (its 1.0 / 0 times 0). */
static void
_vec2_unit(const fix16_vec2_t *v0, fix16_vec2_t *result)
{
    fix16_vec2_t scaled;
    int32_t shift;

    if (!_vec2_scale(v0, &scaled, &shift)) {
        fix16_vec2_zero(result);

        return;
    }

    const fix16_t length = fix16_sqrt(fix16_vec2_sqr_length(&scaled));
    const int32_t reciprocal = __fix16_vec_reciprocal(length);

    result->x = __fix16_vec_unit_component(scaled.x, reciprocal);
    result->y = __fix16_vec_unit_component(scaled.y, reciprocal);
}

void
fix16_vec2_normalize(fix16_vec2_t *v0)
{
    _vec2_unit(v0, v0);
}

void
fix16_vec2_normalized(const fix16_vec2_t * __restrict v0,
    fix16_vec2_t * __restrict result)
{
    _vec2_unit(v0, result);
}

/* #588: the option beside the exact unit vector, as _vec2_unit with the reciprocal from fix16_vec-internal.h's table
 * and two Newton steps instead of fix16_sqrt's loop and the DIVU; result may be v0, as there. */
static void
_vec2_unit_table_newton2(const fix16_vec2_t *v0, fix16_vec2_t *result)
{
    fix16_vec2_t scaled;
    int32_t shift;

    if (!_vec2_scale(v0, &scaled, &shift)) {
        fix16_vec2_zero(result);

        return;
    }

    const int32_t reciprocal = __fix16_vec_reciprocal_newton(fix16_vec2_sqr_length(&scaled),
        __fix16_vec_newton_table, FIX16_VEC_NEWTON_STEPS);

    result->x = __fix16_vec_unit_component(scaled.x, reciprocal);
    result->y = __fix16_vec_unit_component(scaled.y, reciprocal);
}

//ok, 09-12-2026
void
fix16_vec2_normalize_table_newton2(fix16_vec2_t *v0)
{
    _vec2_unit_table_newton2(v0, v0);
}

//ok, 09-12-2026
void
fix16_vec2_normalized_table_newton2(const fix16_vec2_t * __restrict v0,
    fix16_vec2_t * __restrict result)
{
    _vec2_unit_table_newton2(v0, result);
}

fix16_t
fix16_vec2_length(const fix16_vec2_t *v0)
{
    fix16_vec2_t scaled;
    int32_t shift;

    if (!_vec2_scale(v0, &scaled, &shift)) {
        return FIX16(0.0);
    }

    /* Under 2^21.5: the scaled vector's largest component is under 32.0, so its length under 32 * sqrt(2). */
    const fix16_t length = fix16_sqrt(fix16_vec2_sqr_length(&scaled));

    return __fix16_vec_length_unscaled(length, shift);
}

fix16_t
fix16_vec2_sqr_length(const fix16_vec2_t *v0)
{
    const fix16_t r = fix16_vec2_inline_dot(v0, v0);

    return r;
}

fix16_t
fix16_vec2_dot(const fix16_vec2_t *v0, const fix16_vec2_t *v1)
{
    return fix16_vec2_inline_dot(v0, v1);
}

size_t
fix16_vec2_str(const fix16_vec2_t *v0, char *buffer, int32_t decimals)
{
    char *buffer_ptr;
    buffer_ptr = buffer;

    *buffer_ptr++ = '(';
    buffer_ptr += fix16_str(v0->x, buffer_ptr, decimals);
    *buffer_ptr++ = ',';

    buffer_ptr += fix16_str(v0->y, buffer_ptr, decimals);
    *buffer_ptr++ = ')';

    *buffer_ptr = '\0';

    return (buffer_ptr - buffer);
}
