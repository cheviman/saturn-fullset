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

/* The vector scaled by a power of two, its largest component in [FIX16_VEC_SCALED_MIN, FIX16_VEC_SCALED_LIMIT), by
 * products and not shifts by a count (#627, fix16_vec-internal.h). False for the zero vector, which has no such
 * scale. In place when scaled is v0: each component is read before it is written. Inlined, so each caller keeps
 * only the multiplier it uses and its scaled vector stays in registers: called, it took 19 to 43 cycles more a call
 * than inlined (fix16_vec_scale.py, 10-12-2026, the same words either way). fix16_vec3.c's code is 2968 bytes with
 * every function linked, 2152 before #627. */
static inline bool __always_inline
_vec3_scale(const fix16_vec3_t *v0, fix16_vec3_t *scaled, __fix16_vec_scale_t *scale)
{
    /* The OR has the largest magnitude's highest bit, all the scale needs (#927, __fix16_vec_scale_get). */
    const uint32_t largest = __fix16_vec_magnitude(v0->x) | __fix16_vec_magnitude(v0->y) |
        __fix16_vec_magnitude(v0->z);

    if (largest == 0) {
        return false;
    }

    *scale = __fix16_vec_scale_get(largest);

    if (scale->direction == FIX16_VEC_SCALE_DOWN) {
        scaled->x = __fix16_vec_scaled_down(v0->x, scale->complement);
        scaled->y = __fix16_vec_scaled_down(v0->y, scale->complement);
        scaled->z = __fix16_vec_scaled_down(v0->z, scale->complement);
    } else if (scale->direction == FIX16_VEC_SCALE_UP) {
        scaled->x = __fix16_vec_scaled_up(v0->x, scale->power);
        scaled->y = __fix16_vec_scaled_up(v0->y, scale->power);
        scaled->z = __fix16_vec_scaled_up(v0->z, scale->power);
    } else if (scaled != v0) {
        *scaled = *v0;
    }

    return true;
}

/* #304: the unit vector is worked out in two halves around the DIVU's division, so a program can do other work
 * while it divides. The SH7604's DIVU ends a 64 / 32 division 39 cycles after DVDNTL is written, and meanwhile
 * the CPU runs the instructions that do not access the DIVU, while a read of DVDNTL is held until the division
 * ends (SH7604 Hardware Manual, 10.3.1, p.292, and 10.4.1, p.293). The first half leaves the vector scaled in
 * place: the end needs the scaled components, and a copy of itself scaled by a power of two has the same
 * direction. The zero vector stays the zero vector and starts no division; any other one comes out of the first
 * half with its largest component at 16.0 or more, so the second half tells them apart by the vector alone. */
static inline bool __always_inline
_vec3_unit_start(const fix16_vec3_t *v0, fix16_vec3_t *result)
{
    __fix16_vec_scale_t scale;

    /* In place too: _vec3_scale reads each component before it writes it. */
    if (!_vec3_scale(v0, result, &scale)) {
        fix16_vec3_zero(result);

        return false;
    }

    const fix16_t length = __fix16_vec_sqrt(fix16_vec3_inline_dot(result, result));

    __fix16_vec_reciprocal_start(length);

    return true;
}

/* The second half, for a vector the first one started a division for. */
static inline void __always_inline
_vec3_unit_end(fix16_vec3_t *v0)
{
    const int32_t reciprocal = __fix16_vec_reciprocal_get();

    v0->x = __fix16_vec_unit_component(v0->x, reciprocal);
    v0->y = __fix16_vec_unit_component(v0->y, reciprocal);
    v0->z = __fix16_vec_unit_component(v0->z, reciprocal);
}

void
fix16_vec3_normalize(fix16_vec3_t *v0)
{
    if (_vec3_unit_start(v0, v0)) {
        _vec3_unit_end(v0);
    }
}

void
fix16_vec3_normalized(const fix16_vec3_t * __restrict v0,
  fix16_vec3_t * __restrict result)
{
    if (_vec3_unit_start(v0, result)) {
        _vec3_unit_end(result);
    }
}

void
fix16_vec3_normalize_start(fix16_vec3_t *v0)
{
    (void)_vec3_unit_start(v0, v0);
}

void
fix16_vec3_normalize_end(fix16_vec3_t *v0)
{
    if ((v0->x | v0->y | v0->z) != 0) {
        _vec3_unit_end(v0);
    }
}

/* #588: the option beside the exact unit vector, the same scale and components with the reciprocal from
 * fix16_vec-internal.h's table and two Newton steps instead of the exact root and the DIVU. In place, as
 * _vec3_unit_start: _vec3_scale reads each component before it writes it. The zero vector stays the zero vector. */
static inline void __always_inline
_vec3_unit_table_newton2(const fix16_vec3_t *v0, fix16_vec3_t *result)
{
    __fix16_vec_scale_t scale;

    if (!_vec3_scale(v0, result, &scale)) {
        fix16_vec3_zero(result);

        return;
    }

    const int32_t reciprocal = __fix16_vec_reciprocal_newton(fix16_vec3_inline_dot(result, result),
        __fix16_vec_newton_table, FIX16_VEC_NEWTON_STEPS);

    result->x = __fix16_vec_unit_component(result->x, reciprocal);
    result->y = __fix16_vec_unit_component(result->y, reciprocal);
    result->z = __fix16_vec_unit_component(result->z, reciprocal);
}

//ok, 09-12-2026
void
fix16_vec3_normalize_table_newton2(fix16_vec3_t *v0)
{
    _vec3_unit_table_newton2(v0, v0);
}

//ok, 09-12-2026
void
fix16_vec3_normalized_table_newton2(const fix16_vec3_t * __restrict v0,
  fix16_vec3_t * __restrict result)
{
    _vec3_unit_table_newton2(v0, result);
}

/* #1270: the length of a vector with a component of 32.0 or more (fix16_vec-internal.h). Apart, and not inlined, so the
 * shorter vectors' path keeps the registers and the frame it had. */
static fix16_t __noinline
_vec3_length_wide(fix16_t x, fix16_t y, fix16_t z)
{
    return __fix16_vec_length_wide(__fix16_vec_square(x) + __fix16_vec_square(y) +
        __fix16_vec_square(z));
}

fix16_t
fix16_vec3_length(const fix16_vec3_t *v0)
{
    fix16_vec3_t scaled;
    __fix16_vec_scale_t scale;

    if ((__fix16_vec_magnitude(v0->x) | __fix16_vec_magnitude(v0->y) | __fix16_vec_magnitude(v0->z)) >=
        FIX16_VEC_SCALED_LIMIT) {
        return _vec3_length_wide(v0->x, v0->y, v0->z);
    }

    if (!_vec3_scale(v0, &scaled, &scale)) {
        return FIX16(0.0);
    }

    /* Under 2^21.8: the scaled vector's largest component is under 32.0, so its length under 32 * sqrt(3). */
    const fix16_t length = __fix16_vec_sqrt(fix16_vec3_inline_dot(&scaled, &scaled));

    return __fix16_vec_length_unscaled(length, &scale);
}

fix16_t
fix16_vec3_sqr_length(const fix16_vec3_t *v0)
{
    /* mac.l reads both its operands through v0 (#927: libyaul's took them from a copy on the stack). */
    return fix16_vec3_inline_dot(v0, v0);
}

fix16_t
fix16_vec3_dot(const fix16_vec3_t *v0, const fix16_vec3_t *v1)
{
    return fix16_vec3_inline_dot(v0, v1);
}

/* #338: each component of fix16_vec3_cross is the exact a * d - b * c, rounded once to the nearest step, half a
 * step away from zero, and saturated at fix16's ends. libyaul's took fix16_mul(a, d) - fix16_mul(b, c): each
 * product cut down to the step below and the difference kept modulo 2^32 steps, so a component was up to a step
 * under or over the exact (fix16_vec3_cross.py, 30-11-2026) and one past fix16 wrapped to the other sign.
 *
 * As #303's fix16_vec3_cross_mag, the difference is taken from the two 64-bit dmuls.l products, in units of 2^-32:
 * each is at most 2^62 in magnitude, so the difference is under 2^63 and exact. The component in steps is that
 * over 2^16, which the high word's low half and the low word's high half give (xtrct), after adding the rounding:
 * VEC3_CROSS_ROUND, half a step, less one unit for a negative difference, so that a tie at -k.5 goes to -(k + 1)
 * as k.5 goes to k + 1 and the cross product stays antisymmetric, v1 x v0 = -(v0 x v1), to the step. The result
 * fits fix16 when the rounded high word is in [-2^15, 2^15), its low half's sign extended being itself (exts.w; a shift
 * of 15 is a libgcc call on the SH-2, which shifts only by 1, 2, 8 and 16); past it the component is fix16's
 * largest or its most negative, so a cross product too large keeps each component's sign.
 *
 * The result must not be v0 or v1, as the __restrict says: libyaul's, as GCC built it (-O2, 30-11-2026), wrote
 * result->x before it read v0->x and v1->x, so a shared result never worked, and #338 does not start promising it. */
/* In 32 bits on a 64-bit PC too, where long isn't (#27). */
#define VEC3_CROSS_ROUND                UINT32_C(0x00008000)
/* -VEC3_CROSS_ROUND in 64 bits, for subc to take away. */
#define VEC3_CROSS_ROUND_MINUS_LOW      (UINT32_C(0) - VEC3_CROSS_ROUND)
#define VEC3_CROSS_ROUND_MINUS_HIGH     UINT32_C(0xFFFFFFFF)
#define VEC3_CROSS_COMPONENT_MAX        ((fix16_t)INT32_MAX)
#define VEC3_CROSS_COMPONENT_MIN        ((fix16_t)INT32_MIN)

static inline fix16_t __always_inline
_vec3_cross_rounded(fix16_t a, fix16_t d, fix16_t b, fix16_t c)
{
#if defined(__sh__)
    __register uint32_t high;
    __register uint32_t low;
    __register uint32_t other;

    /* The two 32 x 32 signed products and their exact 64-bit difference (clrt, subc). Then the rounding (#927):
     * shll puts the difference's sign in T, and taking away -VEC3_CROSS_ROUND, as 64 bits, and T adds half a step, or
     * half a step less one unit, in the two subc that carry it. GCC's own way there was a mask of the sign, an add and
     * two addc, 8 instructions for 4. */
    __declare_asm("\tdmuls.l %[a], %[d]\n"
                  "\tclrt\n"
                  "\tsts mach, %[high]\n"
                  "\tsts macl, %[low]\n"
                  "\tdmuls.l %[b], %[c]\n"
                  "\tsts macl, %[other]\n"
                  "\tsubc %[other], %[low]\n"
                  "\tsts mach, %[other]\n"
                  "\tsubc %[other], %[high]\n"
                  "\tmov %[high], %[other]\n"
                  "\tshll %[other]\n"
                  "\tsubc %[round_low], %[low]\n"
                  "\tsubc %[round_high], %[high]\n"
                  : [high] "=&r" (high),
                    [low] "=&r" (low),
                    [other] "=&r" (other)
                  : [a] "r" (a),
                    [d] "r" (d),
                    [b] "r" (b),
                    [c] "r" (c),
                    [round_low] "r" (VEC3_CROSS_ROUND_MINUS_LOW),
                    [round_high] "r" (VEC3_CROSS_ROUND_MINUS_HIGH)
                  : "mach", "macl", "t");
#else
    /* The PC's (#27): the same sum in 64 bits, half a step, or half a step less one unit for a negative difference. */
    const int64_t difference = ((int64_t)a * (int64_t)d) - ((int64_t)b * (int64_t)c);
    const int64_t rounded = difference + (int64_t)(VEC3_CROSS_ROUND + (uint32_t)(difference >> 63));
    const uint32_t high = (uint32_t)((uint64_t)rounded >> 32);
    const uint32_t low = (uint32_t)rounded;
#endif /* __sh__ */

    /* Seldom, so the component that fits is the one without a branch taken. */
    if (__builtin_expect((int32_t)high != (int32_t)(int16_t)high, 0)) {
        return (((int32_t)high < 0) ? VEC3_CROSS_COMPONENT_MIN : VEC3_CROSS_COMPONENT_MAX);
    }

    /* rounded >> 16: the high word's low half over the low word's high half. */
    return (fix16_t)cpu_instr_xtrct(high, low);
}

void
fix16_vec3_cross(const fix16_vec3_t * const __restrict v0,
  const fix16_vec3_t * const __restrict v1, fix16_vec3_t * __restrict result)
{
    result->x = _vec3_cross_rounded(v0->y, v1->z, v0->z, v1->y);
    result->y = _vec3_cross_rounded(v0->z, v1->x, v0->x, v1->z);
    result->z = _vec3_cross_rounded(v0->x, v1->y, v0->y, v1->x);
}

/* #303: fix16_vec3_cross_mag is the cross product's squared magnitude, exact and rounded to the nearest step for
 * any two vectors fix16 holds, wherever the result fits fix16. libyaul's took each component as a difference of
 * two fix16_mul products, each cut down to its step, so a component was up to a step off and its square up to
 * 2 * |component| steps off: 153.8 steps for a cross product 179.6 long (fix16_cross.py, 29-11-2026). And it
 * added three fix16_mul squares that wrapped once the sum passed 32767, a cross product 181 long. The products'
 * own overflow did not matter: fix16_mul keeps the product modulo 2^32 steps, and the difference of two of them
 * is right modulo 2^32 too (products of 40000 to 1000125 gave the right result there).
 *
 * The vectors are not scaled by a power of two as fix16_vec3_length's under 32.0 is (#136): the cross product of
 * two nearly parallel vectors is the difference of two close products, and the low bits a scale drops are the ones that
 * difference keeps. Each component is instead the exact 64-bit difference of two dmuls.l products, in units of
 * 2^-32: each product is at most 2^62 in magnitude, so the difference stays under 2^63. The result in fix16 is
 * the sum of their squares over 2^48, and it fits fix16 only under 2^79: a component of VEC3_CROSS_LIMIT (2^40,
 * a component of 256.0) squares to 2^80 alone, so one that large saturates at once, and under it a component is
 * a high word under 2^8 and a low word. Its square over 2^32 is then high^2 * 2^32 + 2 * high * low +
 * low^2 / 2^32, low^2 by dmulu.l, under 2^49 each; the three add up under 2^50, the low words' remainders
 * carried in, and that sum over 2^16 (fix16's fraction bits) rounded to the nearest step is the result. */
#define VEC3_CROSS_LIMIT                (1ULL << 40)
#define VEC3_WORD_SHIFT                 32
#define VEC3_CROSS_SHIFT                16
/* Half of the last step dropped: the result is rounded to the nearest step, not cut. */
#define VEC3_CROSS_HALF                 0x8000ULL

/* The magnitude of the cross product's component a * d - b * c, in units of 2^-32, as unsigned. */
static inline uint64_t __always_inline
_vec3_cross_component(fix16_t a, fix16_t d, fix16_t b, fix16_t c)
{
    /* Two 32 x 32 signed products, dmuls.l on the SH-2. */
    const int64_t component = ((int64_t)a * (int64_t)d) - ((int64_t)b * (int64_t)c);

    return ((component < 0) ? (0ULL - (uint64_t)component) : (uint64_t)component);
}

/* Adds magnitude^2 / 2^32 to *sum, cut down, and magnitude^2's low word to *remainders, so the caller carries
 * the remainders into the sum once. magnitude is under VEC3_CROSS_LIMIT. */
static inline void __always_inline
_vec3_square_add(uint64_t magnitude, uint64_t *sum, uint64_t *remainders)
{
    const uint32_t high = (uint32_t)(magnitude >> VEC3_WORD_SHIFT);
    const uint32_t low = (uint32_t)magnitude;

    /* A 32 x 32 unsigned product, dmulu.l on the SH-2. */
    const uint64_t low_square = (uint64_t)low * (uint64_t)low;

    *sum += ((uint64_t)(high * high) << VEC3_WORD_SHIFT) + (((uint64_t)high * (uint64_t)low) << 1) +
            (low_square >> VEC3_WORD_SHIFT);
    *remainders += (uint32_t)low_square;
}

fix16_t
fix16_vec3_cross_mag(const fix16_vec3_t * __restrict v0,
  const fix16_vec3_t * __restrict v1)
{
    const uint64_t x = _vec3_cross_component(v0->y, v1->z, v0->z, v1->y);
    const uint64_t y = _vec3_cross_component(v0->z, v1->x, v0->x, v1->z);
    const uint64_t z = _vec3_cross_component(v0->x, v1->y, v0->y, v1->x);

    /* The OR's highest bit is the largest component's. A result past fix16 gives fix16's largest, as
     * fix16_vec3_length does (#136). */
    if ((x | y | z) >= VEC3_CROSS_LIMIT) {
        return FIX16_VEC_LENGTH_MAX;
    }

    uint64_t sum = 0;
    uint64_t remainders = 0;

    _vec3_square_add(x, &sum, &remainders);
    _vec3_square_add(y, &sum, &remainders);
    _vec3_square_add(z, &sum, &remainders);

    /* The remainders' fractions are under one unit of the sum, so they cannot move the rounding below. */
    sum += (remainders >> VEC3_WORD_SHIFT);

    const uint64_t result = (sum + VEC3_CROSS_HALF) >> VEC3_CROSS_SHIFT;

    if (result > (uint64_t)FIX16_VEC_LENGTH_MAX) {
        return FIX16_VEC_LENGTH_MAX;
    }

    return (fix16_t)result;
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
