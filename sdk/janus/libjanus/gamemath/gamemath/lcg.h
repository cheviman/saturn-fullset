/**
 *    Name:         lcg.h
 *    Description:  A linear congruential generator modulo 2^32 and the rounded upper half of its state (#509, #484)
 *    Version:      0.2.0
 *    Created:      14-12-2026
 *    Modified:     25-12-2026 (0.2.0: lcg_unit_round and lcg_unit_next, a 16.16 value from 0 to 1.0, #774);
 *                  18-12-2026 (0.1.1: examples under ### Example, which clangd's hover shows as a title, #867; an
 *                  example for every function, #44);
 *                  14-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The state is the caller's: it says where it lives, how many steps a frame or a call takes, and what it starts
 *    at. The multiplier and the increment are the caller's too; LCG_ISO_C_MULTIPLIER and LCG_ISO_C_INCREMENT are the
 *    pair of the C standard's example rand (ISO/IEC 9899, 7.22.2.2's example), which libsgl passes (sprite.md, "The
 *    generator", #509). The value is the state's upper 16 bits rounded to the nearest, (S + 8000H) >> 16: the
 *    truncated upper half is a shift a caller writes itself. libc's prng.h has two other generators (xorshift32,
 *    xorwow) with a state of their own, which a caller can't step for a frame or keep apart from another's. Plain C
 *    with no Janus header: libsgl's list builds it on the PC too (sgl_list.py's host build).
 */

#ifndef _JANUS_GAMEMATH_LCG_H_
#define _JANUS_GAMEMATH_LCG_H_

/**
 * @file
 * @brief A linear congruential generator modulo 2^32, S' = S x multiplier + increment, and its state's upper 16 bits
 * rounded.
 */


#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/// @addtogroup MATH
/// @defgroup MATH_LCG Linear congruential generator
/// @ingroup MATH
/// @{

/// @brief The multiplier of the C standard's example rand (ISO/IEC 9899, 7.22.2.2).
#define LCG_ISO_C_MULTIPLIER	UINT32_C(1103515245)
/// @brief The increment of the C standard's example rand (ISO/IEC 9899, 7.22.2.2).
#define LCG_ISO_C_INCREMENT	UINT32_C(12345)

/// @brief The generator: its state and its two constants.
typedef struct lcg {
    /// The state S, which each step replaces with S x multiplier + increment modulo 2^32.
    uint32_t state;
    /// The multiplier.
    uint32_t multiplier;
    /// The increment.
    uint32_t increment;
} lcg_t;

/// @brief Moves the generator one step: S' = S x multiplier + increment, modulo 2^32 (unsigned arithmetic wraps).
///
/// @param lcg The generator.
///
/// ### Example
/// @code{.c}
/// lcg_t lcg = { .state = 0, .multiplier = LCG_ISO_C_MULTIPLIER, .increment = LCG_ISO_C_INCREMENT };
/// lcg_step(&lcg);
/// @endcode
static inline void
lcg_step(lcg_t *lcg)
{
    lcg->state = (lcg->state * lcg->multiplier) + lcg->increment;
}

/// @brief Moves the generator count steps.
///
/// @param lcg   The generator.
/// @param count How many steps.
///
/// ### Example
/// @code{.c}
/// lcg_t lcg = { .state = 1, .multiplier = LCG_ISO_C_MULTIPLIER, .increment = LCG_ISO_C_INCREMENT };
/// lcg_steps(&lcg, 60); // where 60 calls of lcg_next would leave it
/// @endcode
static inline void
lcg_steps(lcg_t *lcg, uint32_t count)
{
    for (uint32_t k = 0; k < count; k++) {
        lcg_step(lcg);
    }
}

/// @brief A state's upper 16 bits rounded to the nearest: (S + 8000H) >> 16. From S = FFFF8000H on the sum wraps
/// modulo 2^32 and the value is 0.
///
/// @param state The state.
///
/// @return The rounded upper half, 0 to FFFFH.
///
/// ### Example
/// @code{.c}
/// lcg_t lcg = { .state = 0, .multiplier = LCG_ISO_C_MULTIPLIER, .increment = LCG_ISO_C_INCREMENT };
/// lcg_steps(&lcg, 100);
/// uint16_t value = lcg_high_round(lcg.state);
/// @endcode
static inline uint16_t
lcg_high_round(uint32_t state)
{
    return (uint16_t)((state + UINT32_C(0x8000)) >> 16);
}

/// @brief The value of the state the generator has, rounded (lcg_high_round), then one step.
///
/// @param lcg The generator.
///
/// @return The rounded upper half of the state before the step.
///
/// ### Example
/// @code{.c}
/// lcg_t lcg = { .state = 1, .multiplier = LCG_ISO_C_MULTIPLIER, .increment = LCG_ISO_C_INCREMENT };
/// uint16_t value = lcg_next(&lcg);
/// @endcode
static inline uint16_t
lcg_next(lcg_t *lcg)
{
    const uint16_t value = lcg_high_round(lcg->state);

    lcg_step(lcg);

    return value;
}

/// @brief A state's upper 16 bits rounded to the nearest with the carry kept: a 16.16 fixed-point value (fix16_t's
/// format) from 0 to 1.0, both ends included. lcg_high_round() gives 0 where this one gives 1.0 (00010000H), from
/// S = FFFF8000H on.
///
/// @param state The state.
///
/// @return The value, 0 to 00010000H.
///
/// ### Example
/// @code{.c}
/// lcg_t lcg = { .state = 0, .multiplier = LCG_ISO_C_MULTIPLIER, .increment = LCG_ISO_C_INCREMENT };
/// lcg_steps(&lcg, 100);
/// uint32_t value = lcg_unit_round(lcg.state);
/// @endcode
static inline uint32_t
lcg_unit_round(uint32_t state)
{
    /* The sum of the 32 bits and 8000H carries where the lower half's top bit is 1 */
    return (state >> 16) + ((state >> 15) & 1);
}

/// @brief The value of the state the generator has, from 0 to 1.0 (lcg_unit_round), then one step.
///
/// @param lcg The generator.
///
/// @return The 16.16 value of the state before the step.
///
/// ### Example
/// @code{.c}
/// lcg_t lcg = { .state = 1, .multiplier = LCG_ISO_C_MULTIPLIER, .increment = LCG_ISO_C_INCREMENT };
/// uint32_t value = lcg_unit_next(&lcg); // times a fix16_t range, a number in it
/// @endcode
static inline uint32_t
lcg_unit_next(lcg_t *lcg)
{
    const uint32_t value = lcg_unit_round(lcg->state);

    lcg_step(lcg);

    return value;
}

/// @}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* _JANUS_GAMEMATH_LCG_H_ */
