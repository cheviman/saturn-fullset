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

/* The table under the name fix16_trig.h's inline functions read it by (#1272). An alias, so that the table stays one and
 * a program that doesn't call them is built as it was. macOS's object files have no aliases, and there gamemath is
 * only built for the PC (sdk/host): the table itself takes the name. */
#if defined(__APPLE__)
#define FIX16_LUT_SIN_TABLE_STORAGE     const
#define _lut_brads_sin                  __fix16_sin_table
#endif

#include "fix16_sin.inc"
#include "fix16_atan.inc"

#if !defined(__APPLE__)
extern const fix16_t __fix16_sin_table[FIX16_LUT_SIN_TABLE_COUNT] __attribute__((alias("_lut_brads_sin")));
#endif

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
