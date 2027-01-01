/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes <abra185@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_FIX16_VEC2_H_
#define _JANUS_GAMEMATH_FIX16_VEC2_H_

/**
 * @file
 * @brief Declares the 2D fixed-point vector type and the functions for its length, normalization, dot product and
 * string form.
 */

#include <gamemath/fix16.h>

/// @addtogroup MATH_FIX16_VECTOR
/// @defgroup MATH_FIX16_VEC2 2-vector
/// @ingroup MATH_FIX16_VECTOR
/// @{

#if !defined(__cplusplus)
/// @brief Initializes a 2D fixed-point vector with the given x and y components.
///
/// @param x The x component, converted to fix16.
/// @param y The y component, converted to fix16.
#define FIX16_VEC2_INITIALIZER(x, y)                                           \
{                                                                              \
        FIX16(x),                                                              \
        FIX16(y)                                                               \
}

/// @brief Creates a 2D fixed-point vector literal with the given x and y components.
///
/// @param x The x component, converted to fix16.
/// @param y The y component, converted to fix16.
#define FIX16_VEC2(x, y)                                                       \
((fix16_vec2_t){                                                               \
        FIX16(x),                                                              \
        FIX16(y)                                                               \
})
#endif /* !__cplusplus */

#if !defined(__cplusplus)
/// @brief A 2D vector of fixed-point numbers.
typedef struct fix16_vec2 {
    /// @brief The vector's x component.
    fix16_t x;
    /// @brief The vector's y component.
    fix16_t y;
} fix16_vec2_t;
#else
/// @brief The C++ form of the 2D fixed-point vector type.
struct fix16_vec2_t {
    /// @brief The vector's x component.
    fix16_t x;
    /// @brief The vector's y component.
    fix16_t y;

    fix16_vec2_t() { }
    fix16_vec2_t(fix16_vec2_t&&)      = default;
    fix16_vec2_t(const fix16_vec2_t&) = default;
};

static_assert(sizeof(fix16_vec2_t) == 8);
#endif /* !__cplusplus */

#if !defined(__cplusplus)
/// @brief Sets a vector to zero.
///
/// @param result The vector to set.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t v;
/// fix16_vec2_zero(&v);
/// @endcode
static inline void __always_inline
fix16_vec2_zero(fix16_vec2_t *result)
{
    result->x = FIX16(0.0);
    result->y = FIX16(0.0);
}

/// @brief Copies a vector.
///
/// @param v0 The vector to copy.
/// @param[out] result The destination vector.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t src = FIX16_VEC2(1.0, 2.0), dst;
/// fix16_vec2_dup(&src, &dst);
/// @endcode
static inline void __always_inline
fix16_vec2_dup(const fix16_vec2_t * __restrict v0,
  fix16_vec2_t * __restrict result)
{
    result->x = v0->x;
    result->y = v0->y;
}

/// @brief Adds two vectors, component by component.
///
/// @param v0 The first vector.
/// @param v1 The second vector.
/// @param[out] result The sum.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t a = FIX16_VEC2(1.0, 2.0), b = FIX16_VEC2(3.0, 4.0), sum;
/// fix16_vec2_add(&a, &b, &sum);
/// @endcode
static inline void __always_inline
fix16_vec2_add(const fix16_vec2_t * __restrict v0,
  const fix16_vec2_t * __restrict v1, fix16_vec2_t * __restrict result)
{
    result->x = v0->x + v1->x;
    result->y = v0->y + v1->y;
}

/// @brief Subtracts v0 from v1, component by component.
///
/// @param v1 The vector to subtract from.
/// @param v0 The vector to subtract.
/// @param[out] result The difference.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t a = FIX16_VEC2(1.0, 2.0), b = FIX16_VEC2(3.0, 4.0), diff;
/// fix16_vec2_sub(&a, &b, &diff);
/// @endcode
static inline void __always_inline
fix16_vec2_sub(const fix16_vec2_t * __restrict v1,
  const fix16_vec2_t * __restrict v0, fix16_vec2_t * __restrict result)
{
    result->x = v1->x - v0->x;
    result->y = v1->y - v0->y;
}

/// @brief Multiplies a vector in place by a scalar.
///
/// @param scalar The factor.
/// @param result The vector to scale in place.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t v = FIX16_VEC2(1.0, 2.0);
/// fix16_vec2_scale(FIX16(2.0), &v);
/// @endcode
static inline void __always_inline
fix16_vec2_scale(fix16_t scalar, fix16_vec2_t *result)
{
    result->x = fix16_mul(scalar, result->x);
    result->y = fix16_mul(scalar, result->y);
}

/// @brief Multiplies a vector by a scalar into a separate result.
///
/// @param scalar The factor.
/// @param v0 The vector to scale.
/// @param[out] result The scaled vector.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t v = FIX16_VEC2(1.0, 2.0);
/// fix16_vec2_t out;
/// fix16_vec2_scaled(FIX16(2.0), &v, &out);
/// @endcode
static inline void __always_inline
fix16_vec2_scaled(fix16_t scalar, const fix16_vec2_t * __restrict v0,
  fix16_vec2_t * __restrict result)
{
    result->x = fix16_mul(scalar, v0->x);
    result->y = fix16_mul(scalar, v0->y);
}

/// @brief Computes the dot product of two vectors using the SH-2 MAC instructions.
///
/// @param a The first vector.
/// @param b The second vector.
///
/// @return The dot product.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t a = FIX16_VEC2(1.0, 2.0), b = FIX16_VEC2(3.0, 4.0);
/// fix16_t d = fix16_vec2_inline_dot(&a, &b);
/// @endcode
__BEGIN_ASM
static inline fix16_t __always_inline
fix16_vec2_inline_dot(const fix16_vec2_t *a, const fix16_vec2_t *b)
{
#if defined(__sh__)
    __register uint32_t aux0;
    __register uint32_t aux1;

    /* Each "m" operand is its vector whole, all 8 bytes, so GCC writes what it holds before the asm reads it, with LTO
     * too, and keeps everything else in registers, which "memory" didn't let it (#927). */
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
                  : "mach", "macl");

    return aux1;
#else
    /* A game's logic built for the PC (sdk/host, #27): MAC wraps at 64 bits, so the sum is unsigned. */
    const uint64_t mac = (uint64_t)((int64_t)a->x * b->x) + (uint64_t)((int64_t)a->y * b->y);

    return (fix16_t)(uint32_t)(mac >> 16);
#endif /* __sh__ */
}
__END_ASM
#endif /* !__cplusplus */

__BEGIN_DECLS

/// @brief The length of a vector, for any vector fix16 holds (#302).
///
/// @details It does not take @ref fix16_vec2_sqr_length's range.
///
/// @details The largest error against the exact length, in steps of 1/65536, over 2 million vectors in each range
/// (sdk/tests/fix16_vec_length.py, which prints these figures):
///
/// | Length                | Error | Before #1270 |
/// |-----------------------|-------|--------------|
/// | under 32.0            | 1.03  | 1.03         |
/// | 32.0 to 181.0         | 1.01  | 18.02        |
/// | 181.0 to 1000.0       | 1.00  | 76.39        |
/// | 1000.0 to 32767.0     | 1.00  | 2486.24      |
///
/// With every component under 32.0 the length is the root of the vector scaled by a power of two into [16.0, 32.0)
/// (fix16_vec2.c). With one of 32.0 or more (#1270) it is the floor of the exact root, of the 64-bit sum of the raw squares:
/// under the true length by less than a step. About 165 to 175 cycles under 32.0 and 160 (46 saturated) past it on the
/// emulator. There is no division: an interrupt handler may call it.
///
/// @param v0 The vector.
///
/// @returns The length; fix16's largest value when the length is past it (a vector whose components are near
/// +-32768 is up to 32768 * sqrt(2) long).
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t v = FIX16_VEC2(3.0, 4.0);
/// fix16_t len = fix16_vec2_length(&v);
/// @endcode
extern fix16_t fix16_vec2_length(const fix16_vec2_t *v0);

/// @brief The squared length of a vector, in fix16.
///
/// @details The squares are summed by mac.l and the middle 32 bits taken, so the result is right only while it
/// fits fix16: a squared length under 32768.0, a length under 181. Past it the sum wraps (#302).
///
/// @param v0 The vector.
///
/// @returns The squared length.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t v = FIX16_VEC2(3.0, 4.0);
/// fix16_t sq = fix16_vec2_sqr_length(&v);
/// @endcode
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
/// @note It divides with the DIVU: not from an interrupt handler, which has @ref fix16_vec2_normalize_table_newton2
/// (cpu/divu.h says who may, #765).
///
/// @param v0 The vector, made unit in place.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t v = FIX16_VEC2(3.0, 4.0);
/// fix16_vec2_normalize(&v);
/// @endcode
extern void fix16_vec2_normalize(fix16_vec2_t *v0);

/// @brief The unit vector of a vector, for any vector fix16 holds (#302), as @ref fix16_vec2_normalize.
///
/// @note It divides with the DIVU: not from an interrupt handler, which has
/// @ref fix16_vec2_normalized_table_newton2 (cpu/divu.h says who may, #765).
///
/// @param      v0     The vector.
/// @param[out] result Its unit vector; the zero vector for the zero vector.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t v = FIX16_VEC2(3.0, 4.0);
/// fix16_vec2_t unit;
/// fix16_vec2_normalized(&v, &unit);
/// @endcode
extern void fix16_vec2_normalized(const fix16_vec2_t * __restrict v0, fix16_vec2_t * __restrict result);

/// @brief Turns a vector into its unit vector with a table's guess and two Newton steps: an option beside
/// @ref fix16_vec2_normalize for a program that wants the cycles back (#588). The exact one stays the default.
///
/// @details As fix16_vec3_normalize_table_newton2 (fix16_vec3.h): the vector scaled into [16.0, 32.0), a guess of
/// 1 / length from the same table of 88 entries indexed by the scaled squared length S >> 21 (a 2-vector's S is in
/// [2^24, 2^27): indices 8 to 63), two Newton steps with multiplications only, no square root and no DIVU.
///
/// Its error against the exact unit vector (worked out in Python with exact integers, sdk/tests/fix16_vec_newton.py):
/// each component within 0.77 steps, from half a step of rounding, 0.17 steps of the guess and the steps, 0.09 of
/// the scale and 0.01 of the other cuts; the unit vector's length within 0.88 steps of 1.0. Measured over the
/// test's 375 vectors: 0.52 steps and 0.62, the exact one's 0.51 and 0.60.
///
/// Its cost on the native (fix16_vec_newton.py, 21-12-2026, passes interleaved, the option faster in every pair):
/// 131 cycles a unit vector against the exact one's 154 for vectors already in [16.0, 32.0), 167 against 187 over
/// every scale of fix16, the call taken out and the exact one's division not charged, as fix16_vec3.h says. Before
/// #927 the exact one took 381 and 432 against 130 and 182.
///
/// @param v0 The vector, made unit in place; the zero vector stays the zero vector.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t v = FIX16_VEC2(3.0, 4.0);
/// fix16_vec2_normalize_table_newton2(&v);
/// @endcode
extern void fix16_vec2_normalize_table_newton2(fix16_vec2_t *v0);

/// @brief The unit vector of a vector with a table's guess and two Newton steps, as
/// @ref fix16_vec2_normalize_table_newton2 (#588): an option beside @ref fix16_vec2_normalized.
///
/// @param      v0     The vector.
/// @param[out] result Its unit vector; the zero vector for the zero vector.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t v = FIX16_VEC2(3.0, 4.0);
/// fix16_vec2_t unit;
/// fix16_vec2_normalized_table_newton2(&v, &unit);
/// @endcode
extern void fix16_vec2_normalized_table_newton2(const fix16_vec2_t * __restrict v0,
    fix16_vec2_t * __restrict result);

/// @brief Computes the dot product of two vectors.
///
/// @param v0 The first vector.
/// @param v1 The second vector.
///
/// @return The dot product.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t a = FIX16_VEC2(1.0, 2.0), b = FIX16_VEC2(3.0, 4.0);
/// fix16_t d = fix16_vec2_dot(&a, &b);
/// @endcode
extern fix16_t fix16_vec2_dot(const fix16_vec2_t *v0, const fix16_vec2_t *v1);

/// @brief Writes a vector's components as a parenthesized, comma-separated string into a caller-provided buffer.
///
/// @param v0 The vector whose components are formatted.
/// @param[out] buffer The character buffer receiving the string; must be large enough for the output plus a NUL
/// terminator.
/// @param decimals The number of fractional digits to show in each component's fixed-point representation.
///
/// @return The number of characters written to buffer, not counting the NUL terminator.
///
/// ### Example
/// @code{.c}
/// fix16_vec2_t v = FIX16_VEC2(1.0, 2.0);
/// char buf[64];
/// fix16_vec2_str(&v, buf, 3);
/// @endcode
extern size_t fix16_vec2_str(const fix16_vec2_t *v0, char *buffer, int32_t decimals);

/// @}

__END_DECLS

#endif /* !_JANUS_GAMEMATH_FIX16_VEC2_H_ */
