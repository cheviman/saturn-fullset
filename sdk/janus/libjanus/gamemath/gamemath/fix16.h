/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

/*-
 * Copyright (c) Authors of libfixmath
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
 * LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
 * OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
 * WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#ifndef _JANUS_GAMEMATH_FIX16_H_
#define _JANUS_GAMEMATH_FIX16_H_

/**
 * @file
 * @brief Declares the fix16_t Q16.16 fixed-point type with inline arithmetic, conversion, and low-level multiplication
 * primitives for the Sega Saturn.
 */

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>

#include <gamemath/defs.h>

/// @defgroup MATH_FIX16 Fix16
/// @ingroup MATH

/// @defgroup MATH_FIX16_VECTOR Fix16 Vector
/// @ingroup MATH

/// @defgroup MATH_FIX16_MATRIX Fix16 Matrix
/// @ingroup MATH

/// @defgroup MATH_FIX16_PLANES Fix16 Planes
/// @ingroup MATH

/// @defgroup MATH_FIX16_TRIG Fix16 Trigonometry
/// @ingroup MATH

/// @addtogroup MATH_FIX16
/// @{

/// @brief Macro for defininge @p fix16_t constant values.
///
/// @note The argument is evaluated multiple times, and also otherwise you
/// should only use this for constant values. For runtime-conversions, use the
/// inlined functions below.
///
/// @param x The constant value.
#if !defined(__cplusplus)
#define FIX16(x) ((fix16_t)(((x) >= 0)                                         \
    ? ((double)(x) * 65536.0 + 0.5)                                            \
    : ((double)(x) * 65536.0 - 0.5)))
#else
/* The same arithmetic (from_double, below), constexpr, so the constants of the C examples are written the same (#1151) */
#define FIX16(x) (fix16_t::from_double(x))
#endif /* !__cplusplus */

#if !defined(__cplusplus)
/// @brief Fixed point Q16.16.
typedef int32_t fix16_t;
#else
/// @brief Fixed point Q16.16.
struct fix16_t {
    int32_t value;

    fix16_t() = default;

    explicit constexpr fix16_t(int32_t v);

    explicit constexpr fix16_t(uint32_t v);

    // For dealing with C
    explicit constexpr operator int32_t() const { return value; }
    explicit constexpr operator uint32_t() const { return value; }

    inline fix16_t operator+(fix16_t other) const;
    inline fix16_t operator-(fix16_t other) const;
    constexpr inline fix16_t operator-() const;
    inline fix16_t operator*(fix16_t other) const;
    inline fix16_t operator*(int32_t other) const;
    inline fix16_t operator*(uint32_t other) const;
    inline fix16_t operator/(fix16_t other) const;
    inline fix16_t operator>>(int32_t i) const;
    inline fix16_t operator<<(int32_t i) const;

    inline fix16_t& operator+=(fix16_t rhs);
    inline fix16_t& operator-=(fix16_t rhs);
    inline fix16_t& operator*=(fix16_t rhs);
    inline fix16_t& operator*=(int32_t rhs);
    inline fix16_t& operator*=(uint32_t rhs);
    inline fix16_t& operator/=(fix16_t rhs);
    inline fix16_t& operator>>=(int32_t i);
    inline fix16_t& operator<<=(int32_t i);

    inline bool operator<(fix16_t other) const;
    inline bool operator<(int32_t other) const;
    inline bool operator>(fix16_t other) const;
    inline bool operator>(int32_t other) const;
    inline bool operator<=(fix16_t other) const;
    inline bool operator<=(int32_t other) const;
    inline bool operator>=(fix16_t other) const;
    inline bool operator>=(int32_t other) const;
    inline bool operator==(fix16_t other) const;
    inline bool operator==(int32_t other) const;

    constexpr inline int16_t fractional() const;

    inline bool is_near_zero(fix16_t epsilon = from_double(0.001)) const;

    inline bool is_near(fix16_t other, fix16_t epsilon = from_double(0.001)) const;

    inline bool is_negative() const;

    inline bool is_positive() const;

    constexpr inline int16_t to_int() const;

    inline size_t to_string(char* buffer, int32_t decimals = 7) const;

    constexpr static inline fix16_t from_double(double value);
};

static_assert(sizeof(fix16_t) == 4, "fix16_t is passed to and from C as its int32_t");
#endif /* !__cplusplus */

/* The 16.16 bits of a fix16_t, and a fix16_t of those bits, for inline code of a header that C and C++ compile: in
 * C++ fix16_t is a class of one int32_t, which the SH-2 passes and returns as it does the int32_t, in the same
 * registers (#1151, docs/decisions.md). In C both are the value itself */

/// @brief The 32 bits of a fix16 value, 16.16.
///
/// @param value The fix16 value.
///
/// @return Its bits.
///
/// ### Example
/// @code{.c}
/// int32_t bits = fix16_raw_to(FIX16(1.5)); // 0x18000
/// @endcode
static inline int32_t __always_inline
fix16_raw_to(fix16_t value)
{
#if !defined(__cplusplus)
    return value;
#else
    return value.value;
#endif /* !__cplusplus */
}

/// @brief The fix16 value of 32 bits, 16.16.
///
/// @param bits The bits.
///
/// @return The fix16 value.
///
/// ### Example
/// @code{.c}
/// fix16_t value = fix16_raw_from(0x18000); // FIX16(1.5)
/// @endcode
static inline fix16_t __always_inline
fix16_raw_from(int32_t bits)
{
#if !defined(__cplusplus)
    return bits;
#else
    return fix16_t{bits};
#endif /* !__cplusplus */
}

/// @brief The low 32 bits of the 64-bit product of two fix16 values: the SH-2's dmuls.l, its MACL.
///
/// @param a Operand.
/// @param b Operand.
///
/// @return The low 32 bits of a × b.
///
/// ### Example
/// @code{.c}
/// fix16_low_mul(FIX16(2.5), FIX16(4.0));
/// @endcode
__BEGIN_ASM
static inline int32_t __always_inline
fix16_low_mul(fix16_t a, fix16_t b)
{
#if defined(__sh__)
    __register int32_t out;

    __declare_asm("\tdmuls.l %[a], %[b]\n"
                  "\tsts macl, %[out]\n"
                  /* Output */
                  : [out] "=&r" (out)
                  /* Input */
                  : [a] "r" (a),
                    [b] "r" (b)
                  : "macl");

    return out;
#else
    /* A game's logic built for the PC (sdk/host, #27), here and below. */
    return (int32_t)(uint32_t)((int64_t)a * b);
#endif /* __sh__ */
}
__END_ASM

/// @brief The high 32 bits of the 64-bit product of two fix16 values: the SH-2's dmuls.l, its MACH.
///
/// @param a Operand.
/// @param b Operand.
///
/// @return The high 32 bits of a × b.
///
/// ### Example
/// @code{.c}
/// fix16_high_mul(FIX16(2.5), FIX16(4.0));
/// @endcode
__BEGIN_ASM
static inline int32_t __always_inline
fix16_high_mul(fix16_t a, fix16_t b)
{
#if defined(__sh__)
    __register int32_t out;

    __declare_asm("\tdmuls.l %[a], %[b]\n"
                  "\tsts mach, %[out]\n"
                  /* Output */
                  : [out] "=&r" (out)
                  /* Input */
                  : [a] "r" (a),
                    [b] "r" (b)
                  : "mach");

    return out;
#else
    return (int32_t)(((int64_t)a * b) >> 32);
#endif /* __sh__ */
}
__END_ASM

/// @brief Multiplies two fix16 values: the 64-bit product of dmuls.l shifted right 16 bits (xtrct of MACH and MACL),
/// its fraction cut toward negative infinity.
///
/// @param a Operand.
/// @param b Operand.
///
/// @return The product a × b in fix16.
///
/// ### Example
/// @code{.c}
/// fix16_mul(FIX16(2.5), FIX16(4.0));
/// @endcode
__BEGIN_ASM
static inline fix16_t __always_inline
fix16_mul(fix16_t a, fix16_t b)
{
#if defined(__sh__)
    __register uint32_t mach;
    __register int32_t out; // not a fix16_t: a C++ class in a register warns on every include (#1151)

    __declare_asm("\tdmuls.l %[a], %[b]\n"
                  "\tsts mach, %[mach]\n"
                  "\tsts macl, %[out]\n"
                  "\txtrct %[mach], %[out]\n"
                  /* Output */
                  : [mach] "=&r" (mach),
                    [out] "=&r" (out)
                  /* Input */
                  : [a] "r" (a),
                    [b] "r" (b)
                  : "mach", "macl");

    return fix16_raw_from(out);
#else
    return (fix16_t)(uint32_t)(((int64_t)a * b) >> 16);
#endif /* __sh__ */
}
__END_ASM

#if !defined(__cplusplus)
/// @brief Converts a 32-bit integer to fix16 by shifting left 16 bits.
///
/// @param value The integer to convert.
///
/// @return The integer as a fix16 value.
///
/// ### Example
/// @code{.c}
/// fix16_int32_from(42);
/// @endcode
static inline fix16_t __always_inline
fix16_int32_from(int32_t value)
{
    return (value * FIX16(1.0));
}

/// @brief Converts a fix16 value to a 32-bit integer by shifting right 16 bits, truncating toward negative infinity.
///
/// @param value The fix16 value to convert.
///
/// @return The integer part of the fix16 value.
///
/// ### Example
/// @code{.c}
/// fix16_int32_to(FIX16(2.5));
/// @endcode
static inline int32_t __always_inline
fix16_int32_to(fix16_t value)
{
    return (value >> 16);
}

/// @brief Converts a fix16 value to a 32-bit integer, rounding to nearest, a half away from zero.
///
/// @param value The fix16 value to convert.
///
/// @return The nearest integer to the fix16 value, -32768 to 32768.
///
/// ### Example
/// @code{.c}
/// fix16_round_int32_to(FIX16(2.5));
/// @endcode
static inline int32_t __always_inline
fix16_round_int32_to(fix16_t value)
{
    /* Unsigned: with half added, a size from 32767.5 up is past what a signed 32 bits hold (#953). */
    const uint32_t half = 0x8000U;

    if (value >= 0) {
        return (int32_t)(((uint32_t)value + half) >> 16);
    }

    return -(int32_t)(((0U - (uint32_t)value) + half) >> 16);
}

/// @brief Returns the integer part of a fix16 value as raw bits (the high 16 bits shifted into a 32-bit word).
///
/// @param value The fix16 value.
///
/// @return The integer part in raw form (value & 0xFFFF0000).
///
/// ### Example
/// @code{.c}
/// fix16_integral(FIX16(2.5));
/// @endcode
static inline uint32_t __always_inline
fix16_integral(fix16_t value)
{
    return (value & 0xFFFF0000UL);
}

/// @brief Returns the fractional part of a fix16 value as raw bits (the low 16 bits).
///
/// @param value The fix16 value.
///
/// @return The fractional part in raw form (value & 0x0000FFFF).
///
/// ### Example
/// @code{.c}
/// fix16_fractional(FIX16(2.5));
/// @endcode
static inline uint32_t __always_inline
fix16_fractional(fix16_t value)
{
    return (value & 0x0000FFFFUL);
}

// TODO: Does not compile for C++
/// @brief Rounds a fix16 value down to the nearest integer, keeping the result in fix16 form.
///
/// @param value The fix16 value.
///
/// @return The value rounded down to an integer, as fix16.
///
/// ### Example
/// @code{.c}
/// fix16_floor(FIX16(2.7));
/// @endcode
static inline fix16_t __always_inline
fix16_floor(fix16_t value)
{
    return (value & 0xFFFF0000);
}

// TODO: Does not compile for C++
/// @brief Rounds a fix16 value up to the nearest integer, keeping the result in fix16 form.
///
/// @param value The fix16 value.
///
/// @return The value rounded up to an integer, as fix16.
///
/// ### Example
/// @code{.c}
/// fix16_ceil(FIX16(2.1));
/// @endcode
static inline fix16_t __always_inline
fix16_ceil(fix16_t value)
{
    return ((value & 0xFFFF0000UL) + ((value & 0x0000FFFFUL) ? FIX16(1.0) : 0));
}
#endif /* !__cplusplus */

__BEGIN_DECLS

/// @brief Adds two fix16 values, telling whether the sum overflowed.
///
/// @param      a   Operand.
/// @param      b   Operand.
/// @param[out] sum The sum; left as it was when the sum overflows.
///
/// @returns true when the sum overflowed.
///
/// ### Example
/// @code{.c}
/// fix16_t sum;
/// if (fix16_overflow_add(FIX16(30000.0), FIX16(5000.0), &sum)) {
/// 	// past fix16's range: sum is left as it was
/// }
/// @endcode
extern bool fix16_overflow_add(fix16_t a, fix16_t b, fix16_t *sum);

/// @brief Subtracts @p b from @p a, telling whether the difference overflowed.
///
/// @param      a    Operand.
/// @param      b    Operand.
/// @param[out] diff The difference; left as it was when it overflows.
///
/// @returns true when the difference overflowed.
///
/// ### Example
/// @code{.c}
/// fix16_t difference;
/// if (fix16_overflow_sub(FIX16(-30000.0), FIX16(5000.0), &difference)) {
/// 	// past fix16's range: difference is left as it was
/// }
/// @endcode
extern bool fix16_overflow_sub(fix16_t a, fix16_t b, fix16_t *diff);

/// @brief The fixed-point ratio @p dividend / @p divisor: (dividend << 16) / divisor by the division unit, 64 by
/// 32 bits and signed (SH7604 Hardware Manual 10.3.1, p.292), the quotient truncated toward zero, its remainder
/// with the dividend's sign as 10.3.3 (p.293) has it for two negatives (#585).
///
/// @details The division unit overflows when the dividend's magnitude in ones' complement (the dividend, or
/// ~dividend when negative) is at or past 2^31 times the divisor's, and when the divisor is 0: the test the console
/// showed (#519). With DVCR's OVFIE at 0, as Janus leaves it, the result is then H'7FFFFFFF when the signs agree and
/// H'80000000 when not (10.3.3, p.293). So a quotient outside signed 32 bits gives the end its sign has, but for two
/// negatives whose quotient is exactly 2^31 (-32768.0 / -1.0): that one doesn't overflow, and it wraps to H'80000000.
///
/// @note It divides with the DIVU: not from an interrupt handler (cpu/divu.h says who may, #765).
///
/// When the divisor is a constant, use @ref fix16_div_const, the same word by products, with no DIVU (#1269).
///
/// @param dividend Operand.
/// @param divisor  Operand.
///
/// @returns The quotient.
///
/// ### Example
/// @code{.c}
/// fix16_t result = fix16_div(FIX16(10.0), FIX16(3.0));
/// @endcode
extern fix16_t fix16_div(fix16_t dividend, fix16_t divisor);

/// @brief Linearly interpolates between two fix16 values by a fraction t.
///
/// @param a The start value.
/// @param b The end value.
/// @param t The interpolation factor (0.0 to 1.0 for a result between a and b).
///
/// @return a × (1 − t) + b × t, the two 64-bit products added and then cut to fix16 toward negative infinity. With t
/// from 0.0 to 1.0 the result is never outside a and b, t = 0.0 gives a, t = 1.0 gives b, and a = b gives a.
///
/// ### Example
/// @code{.c}
/// fix16_lerp(FIX16(0.0), FIX16(10.0), FIX16(0.5));
/// @endcode
extern fix16_t fix16_lerp(fix16_t a, fix16_t b, fix16_t t);

/// @brief Linearly interpolates between two fix16 values by an 8-bit fraction, where t = 0 gives a and t = 255 gives b.
///
/// @param a The start value.
/// @param b The end value.
/// @param t The interpolation factor, 0 to 255.
///
/// @return a × (1 − t/255) + b × (t/255), with t/255 rounded to nearest in fix16 and the sum cut once, as
/// fix16_lerp() does: never outside a and b, t = 0 gives a, t = 255 gives b, and a = b gives a.
///
/// ### Example
/// @code{.c}
/// fix16_lerp8(FIX16(0.0), FIX16(10.0), 128);
/// @endcode
extern fix16_t fix16_lerp8(fix16_t a, fix16_t b, const uint8_t t);

/// @brief The square root, cut to the step below (the floor of the exact root).
///
/// @details Exact for every value from 0 to 0x7FFFFFFF raw (32767.99998, whose root is 181.01933, 0xB504F3)
/// since #301. A negative value has no root: its 32 bits are read as unsigned, the value plus 65536.0, and the
/// result is that one's root, also exact.
///
/// @param value Operand, 0 or more.
///
/// @returns The root.
///
/// ### Example
/// @code{.c}
/// fix16_t root = fix16_sqrt(FIX16(144.0));
/// @endcode
extern fix16_t fix16_sqrt(fix16_t value);

/// @brief Formats a fix16 value as a decimal string with a chosen number of decimal places.
///
/// @param value The fix16 value to format.
/// @param buffer The buffer to write into; must hold the sign, the integer digits, a dot, the decimal digits, and a
/// NUL.
/// @param decimals The number of decimal places (0 to 7).
///
/// @return The string length, not counting the `NUL` character.
///
/// ### Example
/// @code{.c}
/// char buf[64];
/// fix16_str(FIX16(3.14159), buf, 3);
/// @endcode
extern size_t fix16_str(fix16_t value, char *buffer, int32_t decimals);

__END_DECLS

#if defined(__cplusplus)
static inline fix16_t abs(fix16_t a) {
    return fix16_t{::abs(a.value)};
}

constexpr fix16_t operator"" _fp(long double v) { return fix16_t::from_double(v); }

constexpr fix16_t::fix16_t(int32_t v) : value(v) {}

constexpr fix16_t::fix16_t(uint32_t v) : value(v) {}

inline fix16_t fix16_t::operator+(fix16_t other) const { return fix16_t{value + other.value}; }
inline fix16_t fix16_t::operator-(fix16_t other) const { return fix16_t{value - other.value}; }
constexpr inline fix16_t fix16_t::operator-() const { return fix16_t{-value}; }
inline fix16_t fix16_t::operator*(fix16_t other) const { return fix16_mul(*this, other); }
inline fix16_t fix16_t::operator*(int32_t other) const { return fix16_mul(*this, fix16_t{other}); }
inline fix16_t fix16_t::operator*(uint32_t other) const { return fix16_mul(*this, fix16_t{other}); }
inline fix16_t fix16_t::operator/(fix16_t other) const { return fix16_div(*this, other); }

inline fix16_t fix16_t::operator>>(int32_t i) const { return fix16_t{value >> i}; }
inline fix16_t fix16_t::operator<<(int32_t i) const { return fix16_t{value << i}; }

inline fix16_t& fix16_t::operator+=(fix16_t rhs) {
    value = value + rhs.value;
    return *this;
}

inline fix16_t& fix16_t::operator-=(fix16_t rhs) {
    value = value - rhs.value;
    return *this;
}

inline fix16_t& fix16_t::operator*=(fix16_t rhs) {
    *this = fix16_mul(*this, rhs);
    return *this;
}

inline fix16_t& fix16_t::operator*=(int32_t rhs) {
    *this = fix16_mul(*this, fix16_t{rhs});
    return *this;
}

inline fix16_t& fix16_t::operator*=(uint32_t rhs) {
    *this = fix16_mul(*this, fix16_t{rhs});
    return *this;
}

inline fix16_t& fix16_t::operator/=(fix16_t rhs) {
    *this = fix16_div(*this, rhs);
    return *this;
}

inline fix16_t& fix16_t::operator>>=(int32_t i) {
    value = value >> i;
    return *this;
}

inline fix16_t& fix16_t::operator<<=(int32_t i) {
    value = value >> i;
    return *this;
}

inline bool fix16_t::operator<(fix16_t other) const { return value < other.value; }
inline bool fix16_t::operator<(int32_t other) const { return value < other; }
inline bool fix16_t::operator>(fix16_t other) const { return value > other.value; }
inline bool fix16_t::operator>(int32_t other) const { return value > other; }
inline bool fix16_t::operator<=(fix16_t other) const { return value <= other.value; }
inline bool fix16_t::operator<=(int32_t other) const { return value <= other; }
inline bool fix16_t::operator>=(fix16_t other) const { return value >= other.value; }
inline bool fix16_t::operator>=(int32_t other) const { return value >= other; }
inline bool fix16_t::operator==(fix16_t other) const { return value == other.value; }
inline bool fix16_t::operator==(int32_t other) const { return value == other; }

constexpr inline fix16_t fix16_t::from_double(double value) {
    return fix16_t{static_cast<int32_t>((value >= 0) ? ((value * 65536.0) + 0.5) : ((value * 65536.0) - 0.5))};
}

static inline fix16_t sqrt(fix16_t value) { return fix16_sqrt(value); }

constexpr inline int16_t fix16_t::fractional() const { return (value & 0x0000FFFF); }

inline bool fix16_t::is_near_zero(fix16_t epsilon) const { return abs(*this) <= epsilon; }

inline bool fix16_t::is_near(fix16_t other, fix16_t epsilon) const { return abs(*this - other) <= epsilon; }

inline bool fix16_t::is_negative() const { return (value < 0); }

inline bool fix16_t::is_positive() const { return (value >= 0); }

constexpr inline int16_t fix16_t::to_int() const { return (value / 65536); }

inline size_t fix16_t::to_string(char* buffer, int32_t decimals) const { return fix16_str(*this, buffer, decimals); }
#endif /* __cplusplus */

/* fix16_div_const (#1269), below: q = trunc(dividend x 65536 / D) for a constant D, as a product of the magnitudes.
 *
 * With m = |D|, n = |dividend| (0 to 2^31), k = the lesser of 16 and the trailing zeros of m, d = m >> k and
 * p = 65536 >> k: 65536 / m = p / d. The magnitude of the quotient is floor(n x p / d), taken as
 * floor(n x M / 2^s) for one of four (M, s), chosen at compile time:
 *   1. d = 1:                M = p, s = 0: a shift to the left.
 *   2. d a power of two:     M = 1, s = log2 d: a shift to the right.
 *   3. p = 1 (D is whole):   M = ceil(2^(31 + L) / d), s = 31 + L, L = the bits of d - 1 (d <= 2^L): M < 2^32.
 *   4. else (D has a fraction, and then d is odd): M = ceil(p x 2^64 / d), s = 64, three words.
 * Exact for every n: with e = M x m - 2^(s + 16), 0 <= e < m, n x M / 2^s = n x 65536 / m + n x e / (m x 2^s), and
 * the fraction of n x 65536 / m is at most (m - g) / m, g = gcd(65536, m) = 2^k. So the floor is kept while
 * n x e < g x 2^s, that is n x (M x d - p x 2^s) < 2^s. In 3, M x d - 2^s < d <= 2^L and n <= 2^31. In 4,
 * M x d - p x 2^64 < d <= 2^31 and n <= 2^31: under 2^62. 1 and 2 have e = 0. The sign is applied after, so the
 * quotient is cut toward zero, as the DIVU cuts it. sdk/tests/fix16_div_const checks the inequality over the
 * constants these macros give, and the quotient of every dividend on the PC. */
#define __FIX16_DC_M(D)		(((D) < 0) ? (uint32_t)(0U - (uint32_t)(D)) : (uint32_t)(D))
#define __FIX16_DC_K(D)		((__builtin_ctz(__FIX16_DC_M(D)) < 16) ? __builtin_ctz(__FIX16_DC_M(D)) : 16)
#define __FIX16_DC_ODD(D)	((uint32_t)(__FIX16_DC_M(D) >> __FIX16_DC_K(D)))
#define __FIX16_DC_P(D)		((uint32_t)(0x10000U >> __FIX16_DC_K(D)))
#define __FIX16_DC_POW2(D)	((__FIX16_DC_ODD(D) & (__FIX16_DC_ODD(D) - 1U)) == 0U)
#define __FIX16_DC_LOG2(D)	(__builtin_ctz(__FIX16_DC_ODD(D)))
/* The | 1 keeps __builtin_clz from 0 where d = 1, an arm not taken */
#define __FIX16_DC_L(D)		(32 - __builtin_clz((__FIX16_DC_ODD(D) - 1U) | 1U))
#define __FIX16_DC_M3(D)									\
	((uint32_t)((((uint64_t)1 << (31 + __FIX16_DC_L(D))) + __FIX16_DC_ODD(D) - 1U) / __FIX16_DC_ODD(D)))
/* 4's M: p / d its first word, and (p % d) x 2^64 / d by two divisions, plus one, the remainder never 0 (d is odd
 * and over 1). These divisions are the compiler's, of constants */
#define __FIX16_DC_I(D)		((uint32_t)(__FIX16_DC_P(D) / __FIX16_DC_ODD(D)))
#define __FIX16_DC_R(D)		((uint64_t)(__FIX16_DC_P(D) % __FIX16_DC_ODD(D)) << 32)
#define __FIX16_DC_F(D)										\
	((((__FIX16_DC_R(D) / __FIX16_DC_ODD(D)) << 32) |					\
	    (((__FIX16_DC_R(D) % __FIX16_DC_ODD(D)) << 32) / __FIX16_DC_ODD(D))) + 1U)

/* The magnitude's quotient, its low 32 bits. A macro and not a function, so that every count of the shifts is a
 * constant at any -O: by a variable the SH-2 would shift by a call into libgcc */
#define __FIX16_DC_MAG(n, D)										\
	((__FIX16_DC_ODD(D) == 1U) ? ((n) << (16 - __FIX16_DC_K(D))) :					\
	    __FIX16_DC_POW2(D) ? ((n) >> __FIX16_DC_LOG2(D)) :						\
	    (__FIX16_DC_P(D) == 1U) ? (__fix16_dc_high((n), __FIX16_DC_M3(D)) >> (__FIX16_DC_L(D) - 1)) :	\
	    (((n) * __FIX16_DC_I(D)) + __fix16_dc_high3((n), (uint32_t)(__FIX16_DC_F(D) >> 32),		\
	        (uint32_t)__FIX16_DC_F(D))))

/* The high 32 bits of the unsigned 64-bit product: dmulu.l's MACH */
__BEGIN_ASM
static inline uint32_t __always_inline
__fix16_dc_high(uint32_t n, uint32_t m)
{
#if defined(__sh__)
    __register uint32_t out;

    __declare_asm("\tdmulu.l %[n], %[m]\n"
                  "\tsts mach, %[out]\n"
                  /* Output */
                  : [out] "=r" (out)
                  /* Input */
                  : [n] "r" (n),
                    [m] "r" (m)
                  : "macl", "mach");

    return out;
#else
    return (uint32_t)(((uint64_t)n * m) >> 32);
#endif /* __sh__ */
}

/* (n x high + the high word of n x low) >> 32: two dmulu.l and the carry between them */
static inline uint32_t __always_inline
__fix16_dc_high3(uint32_t n, uint32_t high, uint32_t low)
{
#if defined(__sh__)
    __register uint32_t out;
    __register uint32_t carried;
    __register uint32_t sum;

    __declare_asm("\tdmulu.l %[n], %[low]\n"
                  "\tsts mach, %[carried]\n"
                  "\tdmulu.l %[n], %[high]\n"
                  "\tsts macl, %[sum]\n"
                  "\tsts mach, %[out]\n"
                  "\tclrt\n"
                  "\taddc %[carried], %[sum]\n"
                  "\tmovt %[sum]\n"
                  "\tadd %[sum], %[out]\n"
                  /* Output */
                  : [out] "=&r" (out),
                    [carried] "=&r" (carried),
                    [sum] "=&r" (sum)
                  /* Input */
                  : [n] "r" (n),
                    [high] "r" (high),
                    [low] "r" (low)
                  : "macl", "mach", "t");

    return out;
#else
    return (uint32_t)((((uint64_t)n * high) + (((uint64_t)n * low) >> 32)) >> 32);
#endif /* __sh__ */
}
__END_ASM

/* The body C and C++ share: a is the dividend's 32 bits, D the divisor's as a constant expression, and s, n and q
 * the names it takes */
#define __FIX16_DIV_CONST_BODY(a, D, s, n, q)								\
	const uint32_t s = (uint32_t)((int32_t)(a) >> 31);							\
	const uint32_t n = ((uint32_t)(a) ^ s) - s;								\
	const uint32_t q = (__FIX16_DC_MAG(n, D) ^ s) - s;

/// @brief @ref fix16_div by a constant divisor, by products, without the division unit: the same word as
/// fix16_div(dividend, divisor) for every dividend whose quotient fits, cut toward zero (-7.0 / 2.0 = -3.5, and a
/// quotient under one step is 0, on either side).
///
/// @details The divisor is a fix16, as fix16_div's: in C, FIX16(3.0) or another constant expression (a \#define, an
/// enum), and 3 alone is three steps of 1/65536; in C++ any constant fix16_t, constexpr variables too. A divisor
/// that isn't one, or 0, doesn't build, at any -O. A const variable of a C function isn't a constant expression:
/// GCC knows it only when it optimizes, so it builds with -Os or -O2 and not with -O0. The compiler
/// makes the reciprocal, so there is no table, no call to libgcc and no register of the DIVU: an interrupt handler
/// may divide with it (#765).
///
/// **When the quotient doesn't fit** in a fix16, possible only for a divisor nearer 0 than 1.0: fix16_div
/// saturates, this doesn't. It gives the low 32 bits of the exact quotient (fix16_div_const(FIX16(30000.0),
/// FIX16(0.1)) is not the largest fix16). -32768.0 by -1.0 wraps to -32768.0 in both.
///
/// **Cost** on the emulator (sdk/tests/fix16_div_const, which prints them), cycles a call beyond an empty loop:
/// 6 to 9 by 1.0, -1.0, 2.0, -32768.0 and one step, 14 to 17 by the other whole divisors, 24 to 29 by one with a
/// fraction. fix16_div's figure there is 9, but the emulator doesn't charge the division unit's 39 cycles
/// (saturn-chevoz#217), which on the console its read of the quotient waits. //? not measured on the console
///
/// @param dividend The dividend, evaluated once.
/// @param divisor  The divisor, a constant, not 0.
///
/// @returns The quotient.
///
/// ### Example
/// @code{.c}
/// fix16_t third = fix16_div_const(FIX16(10.0), FIX16(3.0));
/// fix16_t columns = fix16_div_const(FIX16(320.0), FIX16(2.5));
/// @endcode
///
/// @code{.cxx}
/// constexpr fix16_t aspect = 2.5_fp;
/// fix16_t width = fix16_div_const(100.0_fp, aspect);
/// @endcode
#if !defined(__cplusplus)
#define fix16_div_const(dividend, divisor) __FIX16_DIV_CONST((dividend), (divisor), __COUNTER__)
#define __FIX16_DIV_CONST(dividend, divisor, id) __FIX16_DIV_CONST_(dividend, divisor, id)
#define __FIX16_DIV_CONST_(dividend, divisor, id)							\
	__extension__ ({										\
		_Static_assert(__builtin_constant_p(divisor),						\
		    "fix16_div_const: the divisor isn't a constant (fix16_div divides by a variable)");	\
		_Static_assert(__builtin_choose_expr(__builtin_constant_p(divisor), (divisor), 1) != 0,	\
		    "fix16_div_const: the divisor is 0");						\
		const fix16_t __fix16_dc_a##id = (dividend);						\
		__FIX16_DIV_CONST_BODY(__fix16_dc_a##id,						\
		    (int32_t)__builtin_choose_expr(__builtin_constant_p(divisor), (divisor), 1),	\
		    __fix16_dc_s##id, __fix16_dc_n##id, __fix16_dc_q##id)				\
		(fix16_t)((((int32_t)__builtin_choose_expr(__builtin_constant_p(divisor), (divisor), 1)) < 0) ? \
		    (0U - __fix16_dc_q##id) : __fix16_dc_q##id);					\
	})
#else
extern "C++" {
template <int32_t D>
static inline fix16_t __always_inline
__fix16_div_const(fix16_t dividend)
{
    static_assert(D != 0, "fix16_div_const: the divisor is 0");

    __FIX16_DIV_CONST_BODY(dividend.value, D, sign, magnitude, quotient)

    return fix16_t{static_cast<int32_t>((D < 0) ? (0U - quotient) : quotient)};
}
} /* extern "C++" */

/* A template's argument: a divisor that isn't a constant expression is an error at any -O, and a constexpr call such
 * as FIX16's is worked out by the compiler also at -O0 */
#define fix16_div_const(dividend, divisor) (__fix16_div_const<static_cast<int32_t>(divisor)>(dividend))
#endif /* !__cplusplus */

/// @}

#endif /* !_JANUS_GAMEMATH_FIX16_H_ */
