/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes <abra185@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_FIX16_VEC3_H_
#define _JANUS_GAMEMATH_FIX16_VEC3_H_

/**
 * @file
 * @brief Declares fixed-point 3D vector operations including creation, arithmetic, dot and cross product,
 * normalization, and length computation.
 */

#include <cpu/divu.h>

#include <gamemath/fix16.h>

/// @addtogroup MATH_FIX16_VECTOR
/// @defgroup MATH_FIX16_VEC3 3-vector
/// @ingroup MATH_FIX16_VECTOR
/// @{

/// @brief Initializes a fix16_vec3_t as a brace-enclosed list of its three components, for use in a declaration.
///
/// @param x The x component, a number FIX16 converts (1.0 for one).
/// @param y The y component, a number FIX16 converts (1.0 for one).
/// @param z The z component, a number FIX16 converts (1.0 for one).
#define FIX16_VEC3_INITIALIZER(x, y, z)                                        \
{                                                                              \
    FIX16(x),                                                                  \
    FIX16(y),                                                                  \
    FIX16(z)                                                                   \
}                                                                              \

/// @brief Creates a fix16_vec3_t compound literal from three numbers, each converted with FIX16.
///
/// @param x The x component, a number FIX16 converts (1.0 for one).
/// @param y The y component, a number FIX16 converts (1.0 for one).
/// @param z The z component, a number FIX16 converts (1.0 for one).
#if !defined(__cplusplus)
#define FIX16_VEC3(x, y, z)                                                    \
((fix16_vec3_t){                                                               \
    FIX16(x),                                                                  \
    FIX16(y),                                                                  \
    FIX16(z)                                                                   \
})
#else
/* C++'s own way to make the value, with no compound literal (#1151) */
#define FIX16_VEC3(x, y, z) (fix16_vec3_t{ FIX16(x), FIX16(y), FIX16(z) })
#endif /* !__cplusplus */

#if !defined(__cplusplus)
/// @brief A 3D vector of three fixed-point components.
typedef struct fix16_vec3 {
    /// @brief The vector's x component.
    fix16_t x;
    /// @brief The vector's y component.
    fix16_t y;
    /// @brief The vector's z component.
    fix16_t z;
} fix16_vec3_t;
#else
// XXX: Forwarding. Nasty, but in order to fix this, we need to restructure the header files
struct fix16_quat_t;

/// @brief A 3D vector of three fixed-point components, as a C++ struct with arithmetic operators and utility methods.
struct fix16_vec3_t {
    /// @brief The vector's x component.
    fix16_t x;
    /// @brief The vector's y component.
    fix16_t y;
    /// @brief The vector's z component.
    fix16_t z;

    fix16_vec3_t() = default;
    fix16_vec3_t(fix16_vec3_t&&)      = default;
    fix16_vec3_t(const fix16_vec3_t&) = default;

    constexpr inline fix16_vec3_t(fix16_t x_, fix16_t y_, fix16_t z_);

    ~fix16_vec3_t() = default;

    fix16_vec3_t& operator=(const fix16_vec3_t& other) = default;
    fix16_vec3_t& operator=(fix16_vec3_t&& other)      = default;

    inline const fix16_vec3_t operator+(const fix16_vec3_t& other) const;
    inline const fix16_vec3_t operator-(const fix16_vec3_t& other) const;
    inline const fix16_vec3_t operator-() const;
    inline const fix16_vec3_t operator*(fix16_t scalar) const;
    inline const fix16_vec3_t operator*(int32_t scalar) const;
    inline const fix16_vec3_t operator*(uint32_t scalar) const;
    inline const fix16_vec3_t operator*(const fix16_quat_t& other) const;
    inline const fix16_vec3_t operator/(const fix16_t& other) const;

    inline fix16_vec3_t& operator+=(const fix16_vec3_t& rhs);
    inline fix16_vec3_t& operator-=(const fix16_vec3_t& rhs);
    inline fix16_vec3_t& operator*=(fix16_t rhs);
    inline fix16_vec3_t& operator*=(int32_t rhs);
    inline fix16_vec3_t& operator/=(fix16_t rhs);

    bool is_near_zero(fix16_t epsilon = 0.001_fp) const;

    inline fix16_t length() const;

    inline fix16_t length_sqrt() const;

    inline void normalize();

    inline fix16_vec3_t normalized();

    inline void start_normalization();

    inline void end_normalization();

    inline size_t to_string(char* buffer, int32_t decimals = 7) const;

    static constexpr inline fix16_vec3_t zero();

    static constexpr inline fix16_vec3_t unit_x();

    static constexpr inline fix16_vec3_t unit_y();

    static constexpr inline fix16_vec3_t unit_z();

    static inline fix16_t dot_product(const fix16_vec3_t& a, const fix16_vec3_t& b);

    static inline fix16_vec3_t cross_product(const fix16_vec3_t& a, const fix16_vec3_t& b);

    static fix16_vec3_t reflect(const fix16_vec3_t& v, const fix16_vec3_t& normal);

    static inline constexpr fix16_vec3_t from_double(double x, double y, double z);
};
#endif /* !__cplusplus */

#if !defined(__cplusplus)
/// @brief Sets all three components of a vector to zero.
///
/// @param[out] result The vector to zero out.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t myVec;
/// fix16_vec3_zero(&myVec);
/// @endcode
static inline void __always_inline
fix16_vec3_zero(fix16_vec3_t *result)
{
    result->x = FIX16(0.0);
    result->y = FIX16(0.0);
    result->z = FIX16(0.0);
}

/// @brief Sets a vector's components to the given values.
///
/// @param x The x component.
/// @param y The y component.
/// @param z The z component.
/// @param[out] result The vector to set.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t myVec;
/// fix16_vec3_set(FIX16(1.0), FIX16(2.0), FIX16(3.0), &myVec);
/// @endcode
static inline void __always_inline
fix16_vec3_set(fix16_t x, fix16_t y, fix16_t z, fix16_vec3_t *result)
{
    result->x = x;
    result->y = y;
    result->z = z;
}

/// @brief Copies the three components of one vector into another.
///
/// @param v0 The source vector to copy from.
/// @param[out] result The vector to copy into.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t src = FIX16_VEC3(1.0, 2.0, 3.0), dst;
/// fix16_vec3_dup(&src, &dst);
/// @endcode
static inline void __always_inline
fix16_vec3_dup(const fix16_vec3_t * __restrict v0,
  fix16_vec3_t * __restrict result)
{
    result->x = v0->x;
    result->y = v0->y;
    result->z = v0->z;
}

/// @brief Adds v0 and v1 component by component into result.
///
/// @param v0 The first operand vector.
/// @param v1 The second operand vector.
/// @param[out] result The sum vector.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t a = FIX16_VEC3(1.0, 2.0, 3.0), b = FIX16_VEC3(0.5, 0.5, 0.5);
/// fix16_vec3_t sum;
/// fix16_vec3_add(&a, &b, &sum);
/// @endcode
static inline void __always_inline
fix16_vec3_add(const fix16_vec3_t * __restrict v0,
  const fix16_vec3_t * __restrict v1, fix16_vec3_t * __restrict result)
{
    result->x = v0->x + v1->x;
    result->y = v0->y + v1->y;
    result->z = v0->z + v1->z;
}

/// @brief Subtracts v0 from v1 component by component into result.
///
/// @param v1 The vector to subtract from.
/// @param v0 The vector to subtract.
/// @param[out] result The difference vector.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t a = FIX16_VEC3(1.0, 2.0, 3.0), b = FIX16_VEC3(0.5, 0.5, 0.5);
/// fix16_vec3_t diff;
/// fix16_vec3_sub(&a, &b, &diff);
/// @endcode
static inline void __always_inline
fix16_vec3_sub(const fix16_vec3_t * __restrict v1,
  const fix16_vec3_t * __restrict const v0, fix16_vec3_t * __restrict const result)
{
    result->x = v1->x - v0->x;
    result->y = v1->y - v0->y;
    result->z = v1->z - v0->z;
}

/// @brief Multiplies a vector's components in place by a scalar using fix16_mul.
///
/// @param scalar The fixed-point scalar to multiply by.
/// @param[out] result The vector to scale in place.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t myVec = FIX16_VEC3(1.0, 2.0, 3.0);
/// fix16_vec3_scale(FIX16(2.0), &myVec);
/// @endcode
static inline void __always_inline
fix16_vec3_scale(fix16_t scalar, fix16_vec3_t *result)
{
    result->x = fix16_mul(scalar, result->x);
    result->y = fix16_mul(scalar, result->y);
    result->z = fix16_mul(scalar, result->z);
}

/// @brief Multiplies each component of v by scalar into result, leaving v unchanged.
///
/// @param scalar The fixed-point number to multiply each component by.
/// @param v The vector to scale.
/// @param[out] result The scaled vector.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t v = FIX16_VEC3(1.0, 2.0, 3.0);
/// fix16_vec3_t result;
/// fix16_vec3_scaled(FIX16(2.0), &v, &result);
/// @endcode
static inline void __always_inline
fix16_vec3_scaled(fix16_t scalar, const fix16_vec3_t *v,
  fix16_vec3_t *result)
{
    result->x = fix16_mul(scalar, v->x);
    result->y = fix16_mul(scalar, v->y);
    result->z = fix16_mul(scalar, v->z);
}

/// @brief The dot product of two vectors, computed with the SH-2's mac instructions in one inline assembly block.
///
/// @param a The first vector.
/// @param b The second vector.
///
/// @return The dot product.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t v0 = FIX16_VEC3(1.0, 2.0, 3.0), v1 = FIX16_VEC3(4.0, 5.0, 6.0);
/// fix16_t d = fix16_vec3_inline_dot(&v0, &v1);
/// @endcode
__BEGIN_ASM
static inline fix16_t __always_inline
fix16_vec3_inline_dot(const fix16_vec3_t *a, const fix16_vec3_t *b)
{
#if defined(__sh__)
    __register uint32_t aux0;
    __register uint32_t aux1;

    /* Each "m" operand is its vector whole, all 12 bytes, so GCC writes what it holds before the asm reads it, with LTO
     * too, and keeps everything else in registers, which "memory" didn't let it (#927). */
    __declare_asm("\tclrmac\n"
                  "\tmac.l @%[a]+, @%[b]+\n"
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
    const uint64_t mac = (uint64_t)((int64_t)a->x * b->x) + (uint64_t)((int64_t)a->y * b->y) +
      (uint64_t)((int64_t)a->z * b->z);

    return (fix16_t)(uint32_t)(mac >> 16);
#endif /* __sh__ */
}
__END_ASM
#endif /* !__cplusplus */

__BEGIN_DECLS

/// @brief The length of a vector, for any vector fix16 holds (#136).
///
/// @details It does not take @ref fix16_vec3_sqr_length's range.
///
/// @details The largest error against the exact length, in steps of 1/65536, over 2 million vectors in each range
/// (sdk/tests/fix16_vec_length.py, which prints these figures):
///
/// | Length                | Error | Before #1270 |
/// |-----------------------|-------|--------------|
/// | under 32.0            | 1.03  | 1.03         |
/// | 32.0 to 181.0         | 1.01  | 19.71        |
/// | 181.0 to 1000.0       | 1.00  | 85.97        |
/// | 1000.0 to 32767.0     | 1.00  | 2797.14      |
///
/// With every component under 32.0 the length is the root of the vector scaled by a power of two into [16.0, 32.0)
/// (fix16_vec3.c). With one of 32.0 or more (#1270) it is the floor of the exact root, of the 64-bit sum of the raw squares:
/// under the true length by less than a step. About 180 to 195 cycles under 32.0 and 180 (62 saturated) past it on the
/// emulator. There is no division: an interrupt handler may call it.
///
/// @param v0 The vector.
///
/// @returns The length; fix16's largest value when the length is past it (a vector whose components are near
/// +-32768 is up to 32768 * sqrt(3) long).
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t pos = FIX16_VEC3(3.0, 4.0, 0.0);
/// fix16_t len = fix16_vec3_length(&pos);
/// @endcode
extern fix16_t fix16_vec3_length(const fix16_vec3_t *v0);

/// @brief The squared length of a vector, in fix16.
///
/// @details The squares are summed by mac.l and the middle 32 bits taken, so the result is right only while it
/// fits fix16: a squared length under 32768.0, a length under 181. Past it the sum wraps (#136).
///
/// @param v0 The vector.
///
/// @returns The squared length.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t pos = FIX16_VEC3(3.0, 4.0, 0.0);
/// fix16_t sq = fix16_vec3_sqr_length(&pos);
/// @endcode
extern fix16_t fix16_vec3_sqr_length(const fix16_vec3_t *v0);

/// @brief Turns a vector into its unit vector, for any vector fix16 holds (#136).
///
/// @details Each component within 0.63 steps of the vector's own divided by its length (#628), from three parts:
/// - the rounding to the nearest step, half a step;
/// - the length, which the root cuts to the step below it (and the squared length to its own step before it): the
///   scaled vector's length, 2^20 or more, under 1 + 2^-5 of a step short, so a component is up to 0.065 steps
///   over (at a unit component, less as the component is less);
/// - the scale, which cuts each component to 21 bits when the vector is scaled down (largest past 32.0): the
///   direction moves by under sqrt(3) / 16 = 0.11 steps, at right angles to the unit vector, so a component moves
///   by that times sqrt(1 - u^2) for its unit component u.
/// The last two add up to under sqrt(0.11^2 + 0.065^2) = 0.126 steps for any u, and the reciprocal's own cut to
/// under 2^-11 of a step more: 0.627. Measured (sdk/tests/fix16_vec_unit_bound.py, 10-12-2026): 0.53 steps at most
/// over 1096 vectors on the native, at #588's (100616314, -57557076, 23909852), 31 of them past half a step, and
/// 0.56 over a million more in the same arithmetic worked out in Python. Exactly half a step needs each component
/// near a tie checked against the exact unit vector in integers: 1.44 times the cycles on average for the test's
/// variant, so the bound stands (Sebas, #628, 10-12-2026).
/// The zero vector stays the zero vector.
///
/// @note It divides with the DIVU: not from an interrupt handler, which has @ref fix16_vec3_normalize_table_newton2
/// (cpu/divu.h says who may, #765).
///
/// @param v0 The vector, made unit in place.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t dir = FIX16_VEC3(3.0, 4.0, 0.0);
/// fix16_vec3_normalize(&dir);
/// @endcode
extern void fix16_vec3_normalize(fix16_vec3_t *v0);

/// @brief The unit vector of a vector, for any vector fix16 holds (#136), as @ref fix16_vec3_normalize.
///
/// @note It divides with the DIVU: not from an interrupt handler, which has
/// @ref fix16_vec3_normalized_table_newton2 (cpu/divu.h says who may, #765).
///
/// @param      v0     The vector.
/// @param[out] result Its unit vector; the zero vector for the zero vector.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t dir = FIX16_VEC3(3.0, 4.0, 0.0);
/// fix16_vec3_t unit;
/// fix16_vec3_normalized(&dir, &unit);
/// @endcode
extern void fix16_vec3_normalized(const fix16_vec3_t * __restrict v0,
  fix16_vec3_t * __restrict result);

/// @brief The first half of fix16_vec3_normalize(): starts the DIVU's division, so the program can do other
/// work while it divides (#304).
///
/// @details The DIVU divides for 39 cycles after it is started, the CPU running meanwhile whatever does not access
/// it, and a read of its result waits until the division ends (SH7604 Hardware Manual, 10.4.1, p.293). Between
/// this and @ref fix16_vec3_normalize_end the vector holds a copy of itself scaled by a power of two, with the same
/// direction, and nothing may use the DIVU: a division there (@ref fix16_div, the cpu_divu functions) takes its
/// registers, and the end then reads that division's quotient. An interrupt handler that divides with the DIVU is
/// such a division, so neither half is called from one, and the program's handlers don't divide with it (cpu/divu.h
/// says who may, #765).
///
/// @param v0 The vector, scaled in place.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t dir = FIX16_VEC3(3.0, 4.0, 0.0);
/// fix16_vec3_normalize_start(&dir);
/// fix16_vec3_t other = FIX16_VEC3(1.0, 2.0, 3.0);
/// fix16_vec3_scaled(FIX16(2.0), &other, &other);
/// // No DIVU use between start and end; the vector is scaled until then.
/// fix16_vec3_normalize_end(&dir);
/// @endcode
extern void fix16_vec3_normalize_start(fix16_vec3_t *v0);

/// @brief The second half of fix16_vec3_normalize(): turns the vector @ref fix16_vec3_normalize_start left
/// into the unit vector, within 0.63 steps at any length, as @ref fix16_vec3_normalize (#304, #628).
///
/// @param v0 The vector @ref fix16_vec3_normalize_start was given, unchanged since; made unit in place.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t dir = FIX16_VEC3(3.0, 4.0, 0.0);
/// fix16_vec3_normalize_start(&dir);
/// fix16_vec3_t other = FIX16_VEC3(1.0, 2.0, 3.0);
/// fix16_vec3_scaled(FIX16(2.0), &other, &other);
/// fix16_vec3_normalize_end(&dir);
/// @endcode
extern void fix16_vec3_normalize_end(fix16_vec3_t *v0);

/// @brief Turns a vector into its unit vector with a table's guess and two Newton steps: an option beside
/// @ref fix16_vec3_normalize for a program that wants the cycles back (#588). The exact one stays the default.
///
/// @details The vector is scaled as @ref fix16_vec3_normalize scales it (its largest component in [16.0, 32.0),
/// #136), and 1 / length comes from a table of 88 guesses of 2^42 / sqrt(S), indexed by the top bits of the scaled
/// vector's squared length S (a raw fix16, in [2^24, 3 * 2^26)): S >> 21, 8 to 95, each entry the guess whose
/// relative error is the same at both ends of its range (gen_vec_newton.py). Two Newton steps on 1 / sqrt refine
/// it, with multiplications only (dmuls.l): no square root and no DIVU division, so nothing to start and end
/// apart. Each component is then the scaled one times the reciprocal, rounded, as the exact one.
///
/// Its error against the exact unit vector (worked out in Python with exact integers, sdk/tests/fix16_vec_newton.py,
/// every entry's range at both ends and a sweep across fix16's range): each component within 0.79 steps, from half a
/// step of rounding, 0.17 steps of the guess and the steps (their reciprocal is from 2.6e-6 under to 0.1e-6 over the
/// exact one), 0.11 steps of the scale (a component cut to 21 bits when the vector is scaled down) and 0.01 of the
/// other cuts; the unit vector's length within 1.04 steps of 1.0. Measured over the test's 439 vectors: 0.53 steps
/// and 0.70, the exact one's the same 0.53 and 0.69.
///
/// Its cost on the native (fix16_vec_newton.py, 21-12-2026, passes of the exact and the option interleaved, the
/// option faster in every pair): 163 cycles a unit vector against the exact one's 189 for vectors already in
/// [16.0, 32.0), 206 against 230 over every scale of fix16, the call taken out. The native doesn't charge the
/// DIVU's 39 cycles, which the exact one pays and this one doesn't. Before #927 the exact one took its root in a
/// loop, 443 and 512 cycles against 181 and 251.
///
/// @param v0 The vector, made unit in place; the zero vector stays the zero vector.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t v = FIX16_VEC3(100.0, 200.0, 150.0);
/// fix16_vec3_normalize_table_newton2(&v);
/// @endcode
extern void fix16_vec3_normalize_table_newton2(fix16_vec3_t *v0);

/// @brief The unit vector of a vector with a table's guess and two Newton steps, as
/// @ref fix16_vec3_normalize_table_newton2 (#588): an option beside @ref fix16_vec3_normalized.
///
/// @param      v0     The vector.
/// @param[out] result Its unit vector; the zero vector for the zero vector.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t v = FIX16_VEC3(100.0, 200.0, 150.0);
/// fix16_vec3_t unit;
/// fix16_vec3_normalized_table_newton2(&v, &unit);
/// @endcode
extern void fix16_vec3_normalized_table_newton2(const fix16_vec3_t * __restrict v0,
  fix16_vec3_t * __restrict result);

/// @brief The dot product of two vectors.
///
/// @param v0 The first vector.
/// @param v1 The second vector.
///
/// @return The dot product.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t v0 = FIX16_VEC3(1.0, 2.0, 3.0), v1 = FIX16_VEC3(4.0, 5.0, 6.0);
/// fix16_t d = fix16_vec3_dot(&v0, &v1);
/// @endcode
extern fix16_t fix16_vec3_dot(const fix16_vec3_t *v0, const fix16_vec3_t *v1);

/// @brief The cross product v0 x v1, each component the exact one rounded to the nearest step, for any two
/// vectors fix16 holds (#338).
///
/// @details Each component, (v0.y * v1.z - v0.z * v1.y) for x and so on, is worked out exactly in 64 bits and
/// rounded once to the nearest step, a half step away from zero, so it is within half a step of the exact value
/// and v1 x v0 is -(v0 x v1) to the step. A component that rounds past fix16, under -32768.0 or over 32767.99998,
/// is fix16's most negative or largest value, with its sign; it does not wrap. Any two vectors fix16 holds are
/// taken, up to components of +-32768.0: the 64-bit products never overflow. For example, (1.5, 0, 0) x
/// (0, 2.25, 0) is (0, 0, 3.375) exactly, and (200, 0, 0) x (0, 200, 0) is (0, 0, 32767.99998), the largest,
/// where its 40000.0 does not fit.
///
/// The cost is six dmuls.l and each component's 64-bit subtraction, rounding and range check: 132 cycles a call
/// on the native emulator, against 68 for libyaul's fix16_mul(a, d) - fix16_mul(b, c), whose products cut down
/// to the step left a component up to a step off and which wrapped one past fix16 (fix16_vec3_cross.py,
/// 30-11-2026; not measured on the console).
///
/// @param      v0     The first vector.
/// @param      v1     The second vector.
/// @param[out] result v0 x v1. It must not be v0 or v1: they are read while it is written.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t a = FIX16_VEC3(1.5, 0.0, 0.0);
/// fix16_vec3_t b = FIX16_VEC3(0.0, 2.25, 0.0);
/// fix16_vec3_t result;
/// fix16_vec3_cross(&a, &b, &result);
/// @endcode
extern void fix16_vec3_cross(const fix16_vec3_t * const __restrict v0,
  const fix16_vec3_t * const __restrict v1, fix16_vec3_t * __restrict result);

/// @brief The squared magnitude of the cross product, |v0 x v1|^2, for any two vectors fix16 holds (#303).
///
/// @details The square, as its name does not say: no root is taken. The cross product is worked out exactly in
/// 64 bits (fix16_vec3.c), so the result is the exact squared magnitude rounded to the nearest step wherever it
/// fits fix16: a squared magnitude under 32768.0 less half a step, a cross product under 181.02 long. Past it the
/// result is fix16's largest value.
///
/// @param      v0 The first vector.
/// @param      v1 The second vector.
///
/// @returns |v0 x v1|^2 rounded to the nearest step; fix16's largest value when it is past it.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t a = FIX16_VEC3(1.0, 0.0, 0.0);
/// fix16_vec3_t b = FIX16_VEC3(0.0, 1.0, 0.0);
/// fix16_t mag_sq = fix16_vec3_cross_mag(&a, &b);
/// @endcode
extern fix16_t fix16_vec3_cross_mag(const fix16_vec3_t * __restrict v0,
  const fix16_vec3_t * __restrict v1);

/// @brief Formats a vector as "(x,y,z)" into buffer.
///
/// @param v0 The vector to format.
/// @param buffer The buffer to write the string into.
/// @param decimals The number of decimal places for each component.
///
/// @return The number of characters written, not counting the NUL terminator.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t v = FIX16_VEC3(1.0, 2.0, 3.0);
/// char buf[64];
/// fix16_vec3_str(&v, buf, 3);
/// @endcode
extern size_t fix16_vec3_str(const fix16_vec3_t *v0, char *buffer, int32_t decimals);

__END_DECLS

#if defined(__cplusplus)
constexpr inline fix16_vec3_t::fix16_vec3_t(fix16_t x_, fix16_t y_, fix16_t z_) : x(x_), y(y_), z(z_) {}

inline const fix16_vec3_t fix16_vec3_t::operator+(const fix16_vec3_t& v) const { return fix16_vec3_t{x + v.x, y + v.y, z + v.z}; }
inline const fix16_vec3_t fix16_vec3_t::operator-(const fix16_vec3_t& v) const { return fix16_vec3_t{x - v.x, y - v.y, z - v.z}; }
inline const fix16_vec3_t fix16_vec3_t::operator-() const { return fix16_vec3_t{-x, -y, -z}; }
inline const fix16_vec3_t fix16_vec3_t::operator*(fix16_t scalar) const { return fix16_vec3_t{x * scalar, y * scalar, z * scalar}; }
inline const fix16_vec3_t fix16_vec3_t::operator*(int32_t scalar) const { return fix16_vec3_t{x * scalar, y * scalar, z * scalar}; }
inline const fix16_vec3_t fix16_vec3_t::operator*(uint32_t scalar) const { return fix16_vec3_t{x * scalar, y * scalar, z * scalar}; }

// XXX: Nasty, but in order to fix this, we need to restructure the header files
extern "C" void fix16_quat_vec3_mul(const fix16_quat_t *q0, const fix16_vec3_t *v0, fix16_vec3_t *result);

inline const fix16_vec3_t fix16_vec3_t::operator*(const fix16_quat_t& other) const {
    fix16_vec3_t result;
    fix16_quat_vec3_mul(&other, this, &result);

    return result;
}

inline fix16_vec3_t& fix16_vec3_t::operator+=(const fix16_vec3_t& v) {
    x += v.x;
    y += v.y;
    z += v.z;

    return *this;
}

inline fix16_vec3_t& fix16_vec3_t::operator-=(const fix16_vec3_t& v) {
    x -= v.x;
    y -= v.y;
    z -= v.z;

    return *this;
}

inline fix16_vec3_t& fix16_vec3_t::operator*=(fix16_t value) {
    x = x * value;
    y = y * value;
    z = z * value;

    return *this;
}

inline fix16_vec3_t& fix16_vec3_t::operator/=(fix16_t value) {
    const fix16_t inv_value = 1.0_fp / value;
    x = x * inv_value;
    y = y * inv_value;
    z = z * inv_value;

    return *this;
}

inline fix16_t fix16_vec3_t::length() const { return fix16_vec3_length(this); }

inline fix16_t fix16_vec3_t::length_sqrt() const { return fix16_vec3_sqr_length(this); }

inline void fix16_vec3_t::normalize() { fix16_vec3_normalize(this); }

inline fix16_vec3_t fix16_vec3_t::normalized() {
    fix16_vec3_t result;
    fix16_vec3_normalized(this, &result);

    return result;
}

// #304: the C halves, which fix16_vec3_normalize is made of. libyaul's pair scaled by 1.0 / length() in fix16, a
// reciprocal of 16 bits minus the length's integer bits: at 30000 it was 2 steps, 0.92 for 1.0.
inline void fix16_vec3_t::start_normalization() { fix16_vec3_normalize_start(this); }

inline void fix16_vec3_t::end_normalization() { fix16_vec3_normalize_end(this); }

constexpr inline fix16_vec3_t fix16_vec3_t::zero() { return fix16_vec3_t{0.0_fp, 0.0_fp, 0.0_fp}; }

constexpr inline fix16_vec3_t fix16_vec3_t::unit_x() { return fix16_vec3_t{1.0_fp, 0.0_fp, 0.0_fp}; }

constexpr inline fix16_vec3_t fix16_vec3_t::unit_y() { return fix16_vec3_t{0.0_fp, 1.0_fp, 0.0_fp}; }

constexpr inline fix16_vec3_t fix16_vec3_t::unit_z() { return fix16_vec3_t{0.0_fp, 0.0_fp, 1.0_fp}; }

constexpr inline fix16_vec3_t fix16_vec3_t::from_double(double x, double y, double z) {
    return fix16_vec3_t{fix16_t::from_double(x), fix16_t::from_double(y), fix16_t::from_double(z)};
}

inline fix16_t fix16_vec3_t::dot_product(const fix16_vec3_t& a, const fix16_vec3_t& b) {
    return fix16_vec3_dot(&a, &b);
}

inline fix16_vec3_t fix16_vec3_t::cross_product(const fix16_vec3_t& a, const fix16_vec3_t& b) {
    fix16_vec3_t result;
    fix16_vec3_cross(&a, &b, &result);

    return result;
}

inline size_t fix16_vec3_t::to_string(char* buffer, int32_t decimals) const { return fix16_vec3_str(this, buffer, decimals); }
#endif /* __cplusplus */

/// @}

#endif /* !_JANUS_GAMEMATH_FIX16_VEC3_H_ */
