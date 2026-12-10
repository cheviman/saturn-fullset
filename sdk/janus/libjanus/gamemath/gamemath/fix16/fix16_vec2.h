/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes <abra185@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_FIX16_VEC2_H_
#define _JANUS_GAMEMATH_FIX16_VEC2_H_

#include <gamemath/fix16.h>

/// @addtogroup MATH_FIX16_VECTOR
/// @defgroup MATH_FIX16_VEC2 2-vector
/// @ingroup MATH_FIX16_VECTOR
/// @{

#if !defined(__cplusplus)
/// @brief Not yet documented.
///
/// @param x Not yet documented.
/// @param y Not yet documented.
#define FIX16_VEC2_INITIALIZER(x, y)                                           \
{                                                                              \
        FIX16(x),                                                              \
        FIX16(y)                                                               \
}

/// @brief Not yet documented.
///
/// @param x Not yet documented.
/// @param y Not yet documented.
#define FIX16_VEC2(x, y)                                                       \
((fix16_vec2_t){                                                               \
        FIX16(x),                                                              \
        FIX16(y)                                                               \
})
#endif /* !__cplusplus */

#if !defined(__cplusplus)
/// @param x Not yet documented.
typedef struct fix16_vec2 {
    /// @param x Not yet documented.
    fix16_t x;
    /// @param x Not yet documented.
    fix16_t y;
} fix16_vec2_t;
#else
/// @brief Not yet documented.
struct fix16_vec2_t {
    /// @brief Not yet documented.
    fix16_t x;
    /// @brief Not yet documented.
    fix16_t y;

    fix16_vec2_t() { }
    fix16_vec2_t(fix16_vec2_t&&)      = default;
    fix16_vec2_t(const fix16_vec2_t&) = default;
};

static_assert(sizeof(fix16_vec2_t) == 8);
#endif /* !__cplusplus */

#if !defined(__cplusplus)
/// @brief Not yet documented.
///
/// @param result Not yet documented.
static inline void __always_inline
fix16_vec2_zero(fix16_vec2_t *result)
{
    result->x = FIX16(0.0);
    result->y = FIX16(0.0);
}

/// @brief Not yet documented.
///
/// @param      v0     Not yet documented.
/// @param[out] result Not yet documented.
static inline void __always_inline
fix16_vec2_dup(const fix16_vec2_t * __restrict v0,
  fix16_vec2_t * __restrict result)
{
    result->x = v0->x;
    result->y = v0->y;
}

/// @brief Not yet documented.
///
/// @param      v0     Not yet documented.
/// @param      v1     Not yet documented.
/// @param[out] result Not yet documented.
static inline void __always_inline
fix16_vec2_add(const fix16_vec2_t * __restrict v0,
  const fix16_vec2_t * __restrict v1, fix16_vec2_t * __restrict result)
{
    result->x = v0->x + v1->x;
    result->y = v0->y + v1->y;
}

/// @brief Not yet documented.
///
/// @param      v1     Not yet documented.
/// @param      v0     Not yet documented.
/// @param[out] result Not yet documented.
static inline void __always_inline
fix16_vec2_sub(const fix16_vec2_t * __restrict v1,
  const fix16_vec2_t * __restrict v0, fix16_vec2_t * __restrict result)
{
    result->x = v1->x - v0->x;
    result->y = v1->y - v0->y;
}

/// @brief Not yet documented.
///
/// @param      scalar Not yet documented.
/// @param[out] result Not yet documented.
static inline void __always_inline
fix16_vec2_scale(fix16_t scalar, fix16_vec2_t *result)
{
    result->x = fix16_mul(scalar, result->x);
    result->y = fix16_mul(scalar, result->y);
}

/// @brief Not yet documented.
///
/// @param      scalar Not yet documented.
/// @param      v0     Not yet documented.
/// @param[out] result Not yet documented.
static inline void __always_inline
fix16_vec2_scaled(fix16_t scalar, const fix16_vec2_t * __restrict v0,
  fix16_vec2_t * __restrict result)
{
    result->x = fix16_mul(scalar, v0->x);
    result->y = fix16_mul(scalar, v0->y);
}

/// @brief Not yet documented.
///
/// @param a Not yet documented.
/// @param b Not yet documented.
///
/// @returns The value.
__BEGIN_ASM
static inline fix16_t __always_inline
fix16_vec2_inline_dot(const fix16_vec2_t *a, const fix16_vec2_t *b)
{
    __register uint32_t aux0;
    __register uint32_t aux1;

    __declare_asm("\tclrmac\n"
                  "\tmac.l @%[a]+, @%[b]+\n"
                  "\tmac.l @%[a]+, @%[b]+\n"
                  "\tsts mach, %[aux0]\n"
                  "\tsts macl, %[aux1]\n"
                  "\txtrct %[aux0], %[aux1]\n"
                  : [a] "+r" (a),
                    [b] "+r" (b),
                    [aux0] "=&r" (aux0),
                    [aux1] "=&r" (aux1)
                  : "m" (*a),
                    "m" (*b)
                  : "mach", "macl", "memory");

    return aux1;
}
__END_ASM
#endif /* !__cplusplus */

__BEGIN_DECLS

/// @brief The length of a vector, for any vector fix16 holds (#302).
///
/// @details Worked out on the vector scaled by a power of two (fix16_vec2.c, as fix16_vec3.c since #136), so it
/// does not take @ref fix16_vec2_sqr_length's range: within one step, or one part in 2^19 for a vector past 32.0.
///
/// @param v0 The vector.
///
/// @returns The length; fix16's largest value when the length is past it (a vector whose components are near
/// +-32768 is up to 32768 * sqrt(2) long).
extern fix16_t fix16_vec2_length(const fix16_vec2_t *v0);

/// @brief The squared length of a vector, in fix16.
///
/// @details The squares are summed by mac.l and the middle 32 bits taken, so the result is right only while it
/// fits fix16: a squared length under 32768.0, a length under 181. Past it the sum wraps (#302).
///
/// @param v0 The vector.
///
/// @returns The squared length.
extern fix16_t fix16_vec2_sqr_length(const fix16_vec2_t *v0);

/// @brief Turns a vector into its unit vector, for any vector fix16 holds (#302).
///
/// @details Each component within 0.61 steps of the vector's own divided by its length (#628), from the same three
/// parts as fix16_vec3_normalize's (fix16_vec3.h): half a step of rounding, up to 0.065 of the length cut to its
/// step and sqrt(2) / 16 = 0.088 of the scale's cut to 21 bits, at right angles to the unit vector, the two under
/// sqrt(0.088^2 + 0.065^2) = 0.110 together, and under 2^-11 of the reciprocal's cut: 0.610. Measured
/// (sdk/tests/fix16_vec_unit_bound.py, 10-12-2026): 0.52 steps at most over 1096 vectors on the native
/// (0.51 at #588's (-500, -404)), 21 of them past half a step, and 0.57 over a million more in the same arithmetic
/// worked out in Python. Exactly half a step needs each component near a tie checked against the exact unit vector
/// in integers: 1.41 times the cycles on average for the test's variant, so the bound stands (Sebas, #628).
/// The zero vector stays the zero vector.
///
/// @param v0 The vector, made unit in place.
extern void fix16_vec2_normalize(fix16_vec2_t *v0);

/// @brief The unit vector of a vector, for any vector fix16 holds (#302), as @ref fix16_vec2_normalize.
///
/// @param      v0     The vector.
/// @param[out] result Its unit vector; the zero vector for the zero vector.
extern void fix16_vec2_normalized(const fix16_vec2_t * __restrict v0, fix16_vec2_t * __restrict result);

/// @brief Turns a vector into its unit vector with a table's guess and two Newton steps: an option beside
/// @ref fix16_vec2_normalize for a program that wants the cycles back (#588). The exact one stays the default.
///
/// @details As fix16_vec3_normalize_table_newton2 (fix16_vec3.h): the vector scaled into [16.0, 32.0), a guess of
/// 1 / length from the same table of 88 entries indexed by the scaled squared length S >> 21 (a 2-vector's S is in
/// [2^24, 2^27): indices 8 to 63), two Newton steps with multiplications only, no square root loop and no DIVU.
///
/// Its error against the exact unit vector (worked out in Python with exact integers, sdk/tests/fix16_vec_newton.py):
/// each component within 0.77 steps, from half a step of rounding, 0.17 steps of the guess and the steps, 0.09 of
/// the scale and 0.01 of the other cuts; the unit vector's length within 0.88 steps of 1.0. Measured over the
/// test's 375 vectors: 0.52 steps and 0.62, the exact one's 0.51 and 0.60.
///
/// Its cost on the native (fix16_vec_newton.py, 10-12-2026, passes interleaved, the option faster in every pair):
/// 130 cycles a unit vector against the exact one's 381 for vectors already in [16.0, 32.0), 182 against 432 over
/// every scale of fix16, the call taken out (180 and 434, 265 and 517 before #627's scale by products).
///
/// @param v0 The vector, made unit in place; the zero vector stays the zero vector.
extern void fix16_vec2_normalize_table_newton2(fix16_vec2_t *v0);

/// @brief The unit vector of a vector with a table's guess and two Newton steps, as
/// @ref fix16_vec2_normalize_table_newton2 (#588): an option beside @ref fix16_vec2_normalized.
///
/// @param      v0     The vector.
/// @param[out] result Its unit vector; the zero vector for the zero vector.
extern void fix16_vec2_normalized_table_newton2(const fix16_vec2_t * __restrict v0,
    fix16_vec2_t * __restrict result);

/// @brief Not yet documented.
///
/// @param v0 Not yet documented.
/// @param v1 Not yet documented.
///
/// @returns The value.
extern fix16_t fix16_vec2_dot(const fix16_vec2_t *v0, const fix16_vec2_t *v1);

/// @brief Not yet documented.
///
/// @param      v0       Not yet documented.
/// @param[out] buffer   Not yet documented.
/// @param      decimals Not yet documunted.
///
/// @returns The string length, not counting the `NUL` character.
extern size_t fix16_vec2_str(const fix16_vec2_t *v0, char *buffer, int32_t decimals);

/// @}

__END_DECLS

#endif /* !_JANUS_GAMEMATH_FIX16_VEC2_H_ */
