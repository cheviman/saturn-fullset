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

/* #136: the length and the unit vector are worked out on a copy of the vector scaled by a power of two, so its
 * largest component is in [VEC3_SCALED_MIN, VEC3_SCALED_LIMIT), 16.0 to 32.0. libyaul's took them from
 * fix16_vec3_sqr_length on the vector itself, whose squared length overflows fix16 (32767) from a length of 181 on,
 * and from a length of 128 on fix16_sqrt was already wrong: its loop is exact only under 2^30 (16384.0), past
 * which the remainder's shift loses its top bit (modelled on the code, 28-11-2026; fix16_vec3.py measured the
 * length 160.15 for 173.2). The scaled vector's squared length is under 3 * 32^2 = 3072, inside both; its squares
 * add up to under 2^44, inside the 48 bits mac.l keeps when SR's S bit is set (it then saturates the sum at 48
 * bits; S is not measured here), so fix16_vec3_sqr_length's sum is right whatever S is; and its largest
 * component keeps 21 bits, so the scaling costs the length about one part in 2^19 when the vector is scaled down,
 * nothing when it is scaled up. A direction does not change with the scale, so the unit vector is the scaled
 * vector's. */
#define VEC3_SCALED_MIN                 0x00100000UL
#define VEC3_SCALED_LIMIT               0x00200000UL

/* The unit vector is each scaled component times 2^48 / length, the top word of the 64-bit product: one DIVU
 * division for the three, as libyaul's 1.0 / length, but with 26 bits or more in the reciprocal. libyaul's kept 16
 * bits minus the length's integer bits, so even under 181 its unit vectors were off: (30, 40, 0) gave x 0.59967,
 * 21.6 steps under 0.6 (fix16_vec3.py, 28-11-2026), and at a length of 30000 its reciprocal is 2 steps, 0.92 for
 * 1.0. The scaled length is in [2^20, 2^21.8), so the quotient is in (2^26.2, 2^28], inside 31 bits: the DIVU
 * divides DVDNTH:DVDNTL by DVSR as signed numbers, and a quotient past 32 signed bits would be its overflow, which
 * this division never reaches. VEC3_RECIPROCAL_HIGH is 2^48's high word, its low word 0. */
#define VEC3_RECIPROCAL_HIGH            0x00010000UL
#define VEC3_RECIPROCAL_LOW             0x00000000UL
/* Half of the product's low word: the component is rounded to the nearest step, not cut. */
#define VEC3_PRODUCT_HALF               0x80000000LL
#define VEC3_PRODUCT_SHIFT              32

/* fix16's largest value: the length of a vector whose components are near +-32768 is up to 32768 * sqrt(3), past
 * it, and fix16_vec3_length gives this instead (#136). */
#define VEC3_LENGTH_MAX                 ((fix16_t)INT32_MAX)

static inline uint32_t __always_inline
_vec3_magnitude(fix16_t value)
{
    /* As unsigned, so -32768.0 is 2^31 and not an overflow. */
    return ((value < 0) ? (0U - (uint32_t)value) : (uint32_t)value);
}

static inline fix16_t __always_inline
_vec3_shifted(fix16_t value, int32_t shift)
{
    if (shift >= 0) {
        /* Arithmetic: a negative component stays negative (GCC's >> on a signed value). */
        return (value >> shift);
    }

    /* Left as unsigned: shifting a negative value left is undefined in C. The scaled value fits, since the
     * largest component's magnitude ends under VEC3_SCALED_LIMIT. */
    return (fix16_t)((uint32_t)value << (uint32_t)(-shift));
}

/* The vector scaled by 2^-shift, its largest component in [VEC3_SCALED_MIN, VEC3_SCALED_LIMIT). False for the zero
 * vector, which has no such scale. */
static bool
_vec3_scale(const fix16_vec3_t *v0, fix16_vec3_t *scaled, int32_t *shift)
{
    uint32_t largest = _vec3_magnitude(v0->x);
    const uint32_t y = _vec3_magnitude(v0->y);
    const uint32_t z = _vec3_magnitude(v0->z);

    if (y > largest) {
        largest = y;
    }

    if (z > largest) {
        largest = z;
    }

    if (largest == 0) {
        return false;
    }

    int32_t s = 0;

    /* At most 11 steps down (from 2^31) or 20 up (from one step): the SH-2 has no count of leading zeros. */
    while (largest >= VEC3_SCALED_LIMIT) {
        largest >>= 1;
        s++;
    }

    while (largest < VEC3_SCALED_MIN) {
        largest <<= 1;
        s--;
    }

    scaled->x = _vec3_shifted(v0->x, s);
    scaled->y = _vec3_shifted(v0->y, s);
    scaled->z = _vec3_shifted(v0->z, s);

    *shift = s;

    return true;
}

static inline fix16_t __always_inline
_vec3_unit_component(fix16_t scaled, int32_t reciprocal)
{
    /* A 32 x 32 signed product, dmuls.l on the SH-2. */
    const int64_t product = ((int64_t)scaled * (int64_t)reciprocal) + VEC3_PRODUCT_HALF;

    return (fix16_t)(product >> VEC3_PRODUCT_SHIFT);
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

    cpu_divu_64_32_set(VEC3_RECIPROCAL_HIGH, VEC3_RECIPROCAL_LOW, (uint32_t)length);
}

static inline void __always_inline
_vec3_unit_end(fix16_vec3_t *v0)
{
    if ((v0->x == 0) && (v0->y == 0) && (v0->z == 0)) {
        return;
    }

    const int32_t reciprocal = (int32_t)cpu_divu_quotient_get();

    v0->x = _vec3_unit_component(v0->x, reciprocal);
    v0->y = _vec3_unit_component(v0->y, reciprocal);
    v0->z = _vec3_unit_component(v0->z, reciprocal);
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

    if (shift < 0) {
        return (length >> (-shift));
    }

    if (length > (VEC3_LENGTH_MAX >> shift)) {
        return VEC3_LENGTH_MAX;
    }

    return (length << shift);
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
