/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>
#include <stdbool.h>

#include <cpu/divu.h>

#include <gamemath/fix16/fix16_trig.h>

#include "fix16_sin.inc"
#include "fix16_atan.inc"

typedef uint32_t brad_t;

static inline brad_t __always_inline
_convert(angle_t angle)
{
    /* Shifting by (16 - shift) is equivalent to:
     * ((angle * FIX16_LUT_SIN_TABLE_COUNT) / 65536.0) */
    return (((uint32_t)angle >> (16 - FIX16_LUT_SIN_TABLE_SHIFT)) + FIX16_LUT_SIN_TABLE_COUNT);
}

static inline fix16_t __always_inline
_sin(brad_t bradians)
{
    return _lut_brads_sin[bradians & (FIX16_LUT_SIN_TABLE_COUNT - 1)];
}

static inline fix16_t __always_inline
_cos(brad_t bradians)
{
    /* Shift by (π/2),
     *    angle_t: 0x4000,
     *   bradians: (FIX16_LUT_SIN_TABLE_COUNT / 4) = π/2 */
    return _lut_brads_sin[(bradians + (FIX16_LUT_SIN_TABLE_COUNT / 4)) & (FIX16_LUT_SIN_TABLE_COUNT - 1)];
}

fix16_t
fix16_sin(angle_t angle)
{
    return _sin(_convert(angle));
}

fix16_t
fix16_cos(angle_t angle)
{
    return _cos(_convert(angle));
}

void
fix16_sincos(angle_t angle, fix16_t *result_sin, fix16_t *result_cos)
{
    const brad_t bradians = _convert(angle);

    *result_sin = _sin(bradians);
    *result_cos = _cos(bradians);
}

fix16_t
fix16_tan(const angle_t angle)
{
    fix16_t cos;
    fix16_t sin;

    fix16_sincos(angle, &sin, &cos);

    cpu_divu_fix16_set(FIX16(1.0), cos);

    const fix16_t quotient = cpu_divu_quotient_get();
    const fix16_t result = fix16_mul(sin, quotient);

    return result;
}

/* An eighth, a quarter and a half of a turn in angle_t, 65536 a turn (gamemath/angle.h). */
#define ATAN2_EIGHTH_TURN       (0x2000UL)
#define ATAN2_QUARTER_TURN      (0x4000UL)
#define ATAN2_HALF_TURN         (0x8000UL)
/* The division unit divides signed numbers (SH7604 Hardware Manual, 10.1.1, p.287), so its 32-bit divisor is under
 * 2^31: a size of 2^31, fix16's -32768.0 made positive, doesn't fit, and then both sizes are halved. */
#define ATAN2_SIZE_TOP_BIT      (0x80000000UL)
/* The ratio's fraction bits under the table's index: the interpolation weight. */
#define ATAN2_WEIGHT_BITS       (16 - FIX16_ATAN_TABLE_STEPS_SHIFT)
#define ATAN2_WEIGHT_MASK       ((1UL << ATAN2_WEIGHT_BITS) - 1)
/* The interpolated angle's fraction: the weight's bits and the table's own. */
#define ATAN2_SUM_SHIFT         (ATAN2_WEIGHT_BITS + FIX16_ATAN_TABLE_FRACTION_SHIFT)

/* The arctangent of a ratio from 0 to 1.0 (fix16) in angle_t units, 0 to an eighth of a turn: linear between the
 * table's two entries around it, rounded to the nearest unit. */
static inline uint32_t __always_inline
_atan_eighth(uint32_t ratio)
{
    const uint32_t index = ratio >> ATAN2_WEIGHT_BITS;

    if (index >= FIX16_ATAN_TABLE_STEPS) {
        return ATAN2_EIGHTH_TURN;
    }

    const uint32_t weight = ratio & ATAN2_WEIGHT_MASK;
    const uint32_t below = _lut_atan[index];
    const uint32_t above = _lut_atan[index + 1];
    const uint32_t sum = (below << ATAN2_WEIGHT_BITS) + ((above - below) * weight);

    return ((sum + (1UL << (ATAN2_SUM_SHIFT - 1))) >> ATAN2_SUM_SHIFT);
}

/* The ratio small / large in fix16, from the division unit; small <= large and 0 < large < 2^31. */
static inline uint32_t __always_inline
_ratio(uint32_t small, uint32_t large)
{
    cpu_divu_fix16_set((fix16_t)small, (fix16_t)large);

    return (uint32_t)cpu_divu_quotient_get();
}

/* The point is turned into the first eighth of a turn by its sizes (the smaller over the larger is the ratio, 0 to
 * 1.0), the eighth's angle comes from gen_atan.py's table, and the quadrant's signs turn it back (#735). */
angle_t
fix16_atan2(fix16_t y, fix16_t x)
{
    uint32_t x_size = (x < 0) ? -(uint32_t)x : (uint32_t)x;
    uint32_t y_size = (y < 0) ? -(uint32_t)y : (uint32_t)y;

    if ((x_size | y_size) == 0) {
        return 0;
    }

    if (((x_size | y_size) & ATAN2_SIZE_TOP_BIT) != 0) {
        x_size >>= 1;
        y_size >>= 1;
    }

    uint32_t angle;

    if (y_size <= x_size) {
        angle = _atan_eighth(_ratio(y_size, x_size));
    } else {
        angle = ATAN2_QUARTER_TURN - _atan_eighth(_ratio(x_size, y_size));
    }

    if (x < 0) {
        angle = ATAN2_HALF_TURN - angle;
    }

    if (y < 0) {
        angle = -angle;
    }

    return (angle_t)(uint16_t)angle;
}

/* The angle's bits under the table's index: the weight of the entry above, 0 to 63 (#1268). */
#define SIN_LERP_WEIGHT_BITS    (16 - FIX16_LUT_SIN_TABLE_SHIFT)
/* The weight is taken times 4, so that the product's fraction is 8 bits: SH-2 has no barrel shifter, and shifts 8 bits
 * in one instruction (shlr8) where 6 take several. The angle times 4 keeps those bits in its low byte. */
#define SIN_LERP_SCALE_BITS     (8 - SIN_LERP_WEIGHT_BITS)
#define SIN_LERP_FRACTION_BITS  (SIN_LERP_WEIGHT_BITS + SIN_LERP_SCALE_BITS)
#define SIN_LERP_WEIGHT_MASK    (((1UL << SIN_LERP_WEIGHT_BITS) - 1) << SIN_LERP_SCALE_BITS)
/* Half of the dropped fraction, added so the result is the nearest. */
#define SIN_LERP_HALF           (1 << (SIN_LERP_FRACTION_BITS - 1))
/* The table is read by byte offset: the angle's top 10 bits times the 4 bytes of an entry, one shift and one mask. */
#define SIN_LERP_OFFSET_SHIFT   (SIN_LERP_WEIGHT_BITS - 2)
#define SIN_LERP_OFFSET_MASK    ((FIX16_LUT_SIN_TABLE_COUNT - 1) * sizeof(fix16_t))
/* A quarter turn of the table, in bytes: cos(x) = sin(x + a quarter turn), with the sine's weight. */
#define SIN_LERP_QUARTER_OFFSET ((FIX16_LUT_SIN_TABLE_COUNT / 4) * sizeof(fix16_t))

/* The value on the line between the table's entry at offset and the next one, weight 256ths of the way, rounded to the
 * nearest. Neighbouring entries differ by 403 at most and the weight is 252 at most, so the product is a 16x16 one
 * (muls.w) and the step from the entry below fits 16 bits: the shift is unsigned (a signed one by 8 is a call to
 * libgcc) and the cast to 16 bits gives the sign back. The product cut down instead would be a constant's load and an
 * add shorter for each value, and 2.19 steps away from the true sine instead of 1.70 (the table's entries are cut
 * toward zero). */
static inline fix16_t __always_inline
_lerp(uint32_t offset, int16_t weight)
{
    const uint8_t * const table = (const uint8_t *)_lut_brads_sin;
    const fix16_t below = *(const fix16_t *)(table + offset);
    const fix16_t above = *(const fix16_t *)(table + ((offset + sizeof(fix16_t)) & SIN_LERP_OFFSET_MASK));
    const int32_t product = (int16_t)(above - below) * weight;

    return below + (int16_t)((uint32_t)(product + SIN_LERP_HALF) >> SIN_LERP_FRACTION_BITS);
}

/* The byte offset of the entry below the angle's 16 bits a, and the weight of the one above it. */
static inline uint32_t __always_inline
_lerp_offset(uint32_t a)
{
    return (a >> SIN_LERP_OFFSET_SHIFT) & SIN_LERP_OFFSET_MASK;
}

static inline int16_t __always_inline
_lerp_weight(uint32_t a)
{
    return (int16_t)((a << SIN_LERP_SCALE_BITS) & SIN_LERP_WEIGHT_MASK);
}

fix16_t
fix16_sin_lerp(angle_t angle)
{
    const uint32_t a = (uint16_t)angle;

    return _lerp(_lerp_offset(a), _lerp_weight(a));
}

fix16_t
fix16_cos_lerp(angle_t angle)
{
    const uint32_t a = (uint16_t)angle;

    return _lerp((_lerp_offset(a) + SIN_LERP_QUARTER_OFFSET) & SIN_LERP_OFFSET_MASK, _lerp_weight(a));
}

void
fix16_sincos_lerp(angle_t angle, fix16_t *result_sin, fix16_t *result_cos)
{
    const uint32_t a = (uint16_t)angle;
    const uint32_t offset = _lerp_offset(a);
    const int16_t weight = _lerp_weight(a);

    *result_sin = _lerp(offset, weight);
    *result_cos = _lerp((offset + SIN_LERP_QUARTER_OFFSET) & SIN_LERP_OFFSET_MASK, weight);
}
