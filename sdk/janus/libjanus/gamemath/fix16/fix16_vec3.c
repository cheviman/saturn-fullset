/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Mattias Jansson
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <string.h>

#include <cpu/divu.h>

#include <gamemath/fix16/fix16_vec3.h>

#include "fix16_vec-internal.h"

/* The scale, the reciprocal and the saturated length are fix16_vec-internal.h's, shared with fix16_vec2.c (#302):
 * the vector is scaled by a power of two into [16, 32) and its unit vector is one DIVU reciprocal 2^48 / length
 * (#136). The scaled 3-vector's squared length is under 3 * 32^2 = 3072. */

/* The vector scaled by 2^-shift, its largest component in [FIX16_VEC_SCALED_MIN, FIX16_VEC_SCALED_LIMIT). False for
 * the zero vector, which has no such scale. */
static bool
_vec3_scale(const fix16_vec3_t *v0, fix16_vec3_t *scaled, int32_t *shift)
{
    uint32_t largest = __fix16_vec_magnitude(v0->x);
    const uint32_t y = __fix16_vec_magnitude(v0->y);
    const uint32_t z = __fix16_vec_magnitude(v0->z);

    if (y > largest) {
        largest = y;
    }

    if (z > largest) {
        largest = z;
    }

    if (largest == 0) {
        return false;
    }

    const int32_t s = __fix16_vec_scale_shift(largest);

    scaled->x = __fix16_vec_shifted(v0->x, s);
    scaled->y = __fix16_vec_shifted(v0->y, s);
    scaled->z = __fix16_vec_shifted(v0->z, s);

    *shift = s;

    return true;
}

/* #304: the unit vector is worked out in two halves around the DIVU's division, so a program can do other work
 * while it divides. The SH7604's DIVU ends a 64 / 32 division 39 cycles after DVDNTL is written, and meanwhile
 * the CPU runs the instructions that do not access the DIVU, while a read of DVDNTL is held until the division
 * ends (SH7604 Hardware Manual, 10.3.1, p.292, and 10.4.1, p.293). The first half leaves the vector scaled in
 * place: the end needs the scaled components, and a copy of itself scaled by a power of two has the same
 * direction. The zero vector stays the zero vector and starts no division; any other one comes out of the first
 * half with its largest component at 16.0 or more, so the second half tells them apart by the vector alone. */
static inline void __always_inline
_vec3_unit_start(fix16_vec3_t *v0)
{
    int32_t shift;

    /* In place: _vec3_scale reads each component before it writes it. */
    if (!_vec3_scale(v0, v0, &shift)) {
        return;
    }

    const fix16_t length = fix16_sqrt(fix16_vec3_sqr_length(v0));

    __fix16_vec_reciprocal_start(length);
}

static inline void __always_inline
_vec3_unit_end(fix16_vec3_t *v0)
{
    if ((v0->x == 0) && (v0->y == 0) && (v0->z == 0)) {
        return;
    }

    const int32_t reciprocal = __fix16_vec_reciprocal_get();

    v0->x = __fix16_vec_unit_component(v0->x, reciprocal);
    v0->y = __fix16_vec_unit_component(v0->y, reciprocal);
    v0->z = __fix16_vec_unit_component(v0->z, reciprocal);
}

void
fix16_vec3_normalize(fix16_vec3_t *v0)
{
    _vec3_unit_start(v0);
    _vec3_unit_end(v0);
}

void
fix16_vec3_normalized(const fix16_vec3_t * __restrict v0,
  fix16_vec3_t * __restrict result)
{
    *result = *v0;

    _vec3_unit_start(result);
    _vec3_unit_end(result);
}

void
fix16_vec3_normalize_start(fix16_vec3_t *v0)
{
    _vec3_unit_start(v0);
}

void
fix16_vec3_normalize_end(fix16_vec3_t *v0)
{
    _vec3_unit_end(v0);
}

fix16_t
fix16_vec3_length(const fix16_vec3_t *v0)
{
    fix16_vec3_t scaled;
    int32_t shift;

    if (!_vec3_scale(v0, &scaled, &shift)) {
        return FIX16(0.0);
    }

    /* Under 2^21.8: the scaled vector's largest component is under 32.0, so its length under 32 * sqrt(3). */
    const fix16_t length = fix16_sqrt(fix16_vec3_sqr_length(&scaled));

    return __fix16_vec_length_unscaled(length, shift);
}

fix16_t
fix16_vec3_sqr_length(const fix16_vec3_t *v0)
{
    const fix16_vec3_t v0_shifted = {
        .x = v0->x,
        .y = v0->y,
        .z = v0->z
    };

    const fix16_vec3_t *v0_p1 = &v0_shifted;
    const fix16_vec3_t *v0_p2 = &v0_shifted;

    cpu_instr_clrmac();
    cpu_instr_macl(&v0_p1, &v0_p2);
    cpu_instr_macl(&v0_p1, &v0_p2);
    cpu_instr_macl(&v0_p1, &v0_p2);

    const fix16_t mach = cpu_instr_sts_mach();
    const fix16_t macl = cpu_instr_sts_macl();

    const fix16_t length = cpu_instr_xtrct(mach, macl);

    return length;
}

fix16_t
fix16_vec3_dot(const fix16_vec3_t *v0, const fix16_vec3_t *v1)
{
    return fix16_vec3_inline_dot(v0, v1);
}

void
fix16_vec3_cross(const fix16_vec3_t * const __restrict v0,
  const fix16_vec3_t * const __restrict v1, fix16_vec3_t * __restrict result)
{
    result->x = fix16_mul(v0->y, v1->z) - fix16_mul(v0->z, v1->y);
    result->y = fix16_mul(v0->z, v1->x) - fix16_mul(v0->x, v1->z);
    result->z = fix16_mul(v0->x, v1->y) - fix16_mul(v0->y, v1->x);
}

fix16_t
fix16_vec3_cross_mag(const fix16_vec3_t * __restrict v0,
  const fix16_vec3_t * __restrict v1)
{
    const fix16_t t1 = fix16_mul(v0->x, v1->y) - fix16_mul(v0->y, v1->x);
    const fix16_t t2 = fix16_mul(v0->y, v1->z) - fix16_mul(v0->z, v1->y);
    const fix16_t t3 = fix16_mul(v0->z, v1->x) - fix16_mul(v0->x, v1->z);

    const fix16_t t1_2 = fix16_mul(t1, t1);
    const fix16_t t2_2 = fix16_mul(t2, t2);
    const fix16_t t3_2 = fix16_mul(t3, t3);

    const fix16_t result = t1_2 + t2_2 + t3_2;

    return result;
}

size_t
fix16_vec3_str(const fix16_vec3_t *v0, char *buffer, int32_t decimals)
{
    char *buffer_ptr;
    buffer_ptr = buffer;

    *buffer_ptr++ = '(';
    buffer_ptr += fix16_str(v0->x, buffer_ptr, decimals);
    *buffer_ptr++ = ',';

    buffer_ptr += fix16_str(v0->y, buffer_ptr, decimals);
    *buffer_ptr++ = ',';

    buffer_ptr += fix16_str(v0->z, buffer_ptr, decimals);
    *buffer_ptr++ = ')';

    *buffer_ptr = '\0';

    return (buffer_ptr - buffer);
}
