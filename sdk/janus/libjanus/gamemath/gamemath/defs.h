/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_DEFS_H_
#define _JANUS_GAMEMATH_DEFS_H_

/**
 * @file
 * @brief Declares math constants and portable type-safe macros for min, max, sign, clamp, and abs across C and C++.
 */

#include <stdint.h>
/* Before abs below (#48). libyaul's stdlib.h declared no abs, so the order didn't matter; picolibc's declares
 * int abs(int), which in C a later <stdlib.h> had turned into the macro's _Generic, which doesn't compile, and in
 * C++ libstdc++'s <stdlib.h> declares ::abs for int, long and long long, which this file's own overloads for
 * them made a second time ("'int abs(int)' was declared 'extern' and later 'static'", libyaul-examples' c++). */
#include <stdlib.h>

/* <math.h> defines these eight too, as double, picolibc's without asking whether they are there (#1171). Included
 * first, its own stay: defining them again warned, and made them float. Included after, its definitions replace these,
 * with no warning from a system header. So a program with <math.h> has them as double in either order, and one without
 * it as float, which the SH-2's soft float works out faster */
#ifndef M_PI
/** pi */
#define M_PI       (3.14159265358979323846f)
#endif
#ifndef M_PI_2
/** pi/2 */
#define M_PI_2     (1.57079632679489661923f)
#endif
#ifndef M_PI_4
/** pi/4 */
#define M_PI_4     (0.78539816339744830962f)
#endif
#ifndef M_1_PI
/** 1/pi */
#define M_1_PI     (0.31830988618379067154f)
#endif
#ifndef M_2_PI
/** 2/pi */
#define M_2_PI     (0.63661977236758134308f)
#endif
#ifndef M_2_SQRTPI
/** 2/sqrt(pi) */
#define M_2_SQRTPI (1.12837916709551257390f)
#endif
#ifndef M_SQRT2
/** sqrt(2) */
#define M_SQRT2    (1.41421356237309504880f)
#endif
#ifndef M_SQRT1_2
/** 1/sqrt(2) */
#define M_SQRT1_2  (0.70710678118654752440f)
#endif

/* Shamelessly stolen from:
 *   https://stackoverflow.com/a/73484677/604033 */

#ifndef min
#if !defined(__cplusplus)
#define __DEFINE_MIN(name, T)                                                  \
    static inline T name(T a, T b) { return (a < b) ? a : b; }

/**
 * Smaller of two _Bool values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The smaller of the two.
 *
 * ### Example
 * @code{.c}
 * min_bool(1, 0);
 * @endcode
 */
__DEFINE_MIN(min_bool, _Bool)
/**
 * Smaller of two char values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The smaller of the two.
 *
 * ### Example
 * @code{.c}
 * min_char('a', 'b');
 * @endcode
 */
__DEFINE_MIN(min_char, char)
/**
 * Smaller of two signed char values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The smaller of the two.
 *
 * ### Example
 * @code{.c}
 * min_schar((signed char)-1, (signed char)1);
 * @endcode
 */
__DEFINE_MIN(min_schar, signed char)
/**
 * Smaller of two unsigned char values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The smaller of the two.
 *
 * ### Example
 * @code{.c}
 * min_uchar((unsigned char)10, (unsigned char)20);
 * @endcode
 */
__DEFINE_MIN(min_uchar, unsigned char)
/**
 * Smaller of two short values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The smaller of the two.
 *
 * ### Example
 * @code{.c}
 * min_short((short)10, (short)20);
 * @endcode
 */
__DEFINE_MIN(min_short, short)
/**
 * Smaller of two unsigned short values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The smaller of the two.
 *
 * ### Example
 * @code{.c}
 * min_ushort((unsigned short)10, (unsigned short)20);
 * @endcode
 */
__DEFINE_MIN(min_ushort, unsigned short)
/**
 * Smaller of two int values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The smaller of the two.
 *
 * ### Example
 * @code{.c}
 * min_int(10, 20);
 * @endcode
 */
__DEFINE_MIN(min_int, int)
/**
 * Smaller of two unsigned int values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The smaller of the two.
 *
 * ### Example
 * @code{.c}
 * min_uint(10u, 20u);
 * @endcode
 */
__DEFINE_MIN(min_uint, unsigned)
/**
 * Smaller of two long values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The smaller of the two.
 *
 * ### Example
 * @code{.c}
 * min_long(10L, 20L);
 * @endcode
 */
__DEFINE_MIN(min_long, long)
/**
 * Smaller of two unsigned long values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The smaller of the two.
 *
 * ### Example
 * @code{.c}
 * min_ulong(10UL, 20UL);
 * @endcode
 */
__DEFINE_MIN(min_ulong, unsigned long)
/**
 * Smaller of two long long values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The smaller of the two.
 *
 * ### Example
 * @code{.c}
 * min_llong(10LL, 20LL);
 * @endcode
 */
__DEFINE_MIN(min_llong, long long)
/**
 * Smaller of two unsigned long long values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The smaller of the two.
 *
 * ### Example
 * @code{.c}
 * min_ullong(10ULL, 20ULL);
 * @endcode
 */
__DEFINE_MIN(min_ullong, unsigned long long)

#undef __DEFINE_MIN

/** Smaller of two values, dispatched to the right typed helper by the expression's type through _Generic. */
#define min(a, b)                                                              \
    _Generic(((a) < (b)) ? (a) : (b),                                          \
             _Bool: min_bool,                                                  \
              char: min_char,                                                  \
       signed char: min_schar,                                                 \
     unsigned char: min_uchar,                                                 \
             short: min_short,                                                 \
    unsigned short: min_ushort,                                                \
               int: min_int,                                                   \
          unsigned: min_uint,                                                  \
              long: min_long,                                                  \
     unsigned long: min_ulong,                                                 \
         long long: min_llong,                                                 \
unsigned long long: min_ullong,                                                \
         default: "bad type for min")(a, b)
#else
template <typename _T>
static inline const _T& min(const _T& _a, const _T& _b) {
  return (_a < _b) ? _a : _b;
}

template <typename _T, typename _Compare>
static inline const _T& min(const _T& _a, const _T& _b, _Compare _compare) {
  return _compare(_a, _b) ? _a : _b;
}
#endif
#endif /* !min */

#ifndef max
#if !defined(__cplusplus)
#define __DEFINE_MAX(name, T)                                                  \
    static inline T name(T a, T b) { return (a > b) ? a : b; }

/**
 * Larger of two _Bool values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The larger of the two.
 *
 * ### Example
 * @code{.c}
 * max_bool(1, 0);
 * @endcode
 */
__DEFINE_MAX(max_bool, _Bool)
/**
 * Larger of two char values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The larger of the two.
 *
 * ### Example
 * @code{.c}
 * max_char('a', 'b');
 * @endcode
 */
__DEFINE_MAX(max_char, char)
/**
 * Larger of two signed char values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The larger of the two.
 *
 * ### Example
 * @code{.c}
 * max_schar((signed char)-1, (signed char)1);
 * @endcode
 */
__DEFINE_MAX(max_schar, signed char)
/**
 * Larger of two unsigned char values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The larger of the two.
 *
 * ### Example
 * @code{.c}
 * max_uchar((unsigned char)10, (unsigned char)20);
 * @endcode
 */
__DEFINE_MAX(max_uchar, unsigned char)
/**
 * Larger of two short values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The larger of the two.
 *
 * ### Example
 * @code{.c}
 * max_short((short)10, (short)20);
 * @endcode
 */
__DEFINE_MAX(max_short, short)
/**
 * Larger of two unsigned short values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The larger of the two.
 *
 * ### Example
 * @code{.c}
 * max_ushort((unsigned short)10, (unsigned short)20);
 * @endcode
 */
__DEFINE_MAX(max_ushort, unsigned short)
/**
 * Larger of two int values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The larger of the two.
 *
 * ### Example
 * @code{.c}
 * max_int(10, 20);
 * @endcode
 */
__DEFINE_MAX(max_int, int)
/**
 * Larger of two unsigned int values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The larger of the two.
 *
 * ### Example
 * @code{.c}
 * max_uint(10u, 20u);
 * @endcode
 */
__DEFINE_MAX(max_uint, unsigned)
/**
 * Larger of two long values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The larger of the two.
 *
 * ### Example
 * @code{.c}
 * max_long(10L, 20L);
 * @endcode
 */
__DEFINE_MAX(max_long, long)
/**
 * Larger of two unsigned long values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The larger of the two.
 *
 * ### Example
 * @code{.c}
 * max_ulong(10UL, 20UL);
 * @endcode
 */
__DEFINE_MAX(max_ulong, unsigned long)
/**
 * Larger of two long long values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The larger of the two.
 *
 * ### Example
 * @code{.c}
 * max_llong(10LL, 20LL);
 * @endcode
 */
__DEFINE_MAX(max_llong, long long)
/**
 * Larger of two unsigned long long values.
 *
 * @param a First value.
 * @param b Second value.
 * @return The larger of the two.
 *
 * ### Example
 * @code{.c}
 * max_ullong(10ULL, 20ULL);
 * @endcode
 */
__DEFINE_MAX(max_ullong, unsigned long long)

#undef __DEFINE_MAX

/** Larger of two values, dispatched to the right typed helper by the expression's type through _Generic. */
#define max(a, b)                                                              \
    _Generic(((a) > (b)) ? (a) : (b),                                          \
             _Bool: max_bool,                                                  \
              char: max_char,                                                  \
       signed char: max_schar,                                                 \
     unsigned char: max_uchar,                                                 \
             short: max_short,                                                 \
    unsigned short: max_ushort,                                                \
               int: max_int,                                                   \
          unsigned: max_uint,                                                  \
              long: max_long,                                                  \
     unsigned long: max_ulong,                                                 \
         long long: max_llong,                                                 \
unsigned long long: max_ullong,                                                \
         default: "bad type for max")(a, b)
#else
template <typename _T>
static inline const _T& max(const _T& _a, const _T& _b) {
  return (_a > _b) ? _a : _b;
}

template <typename _T, typename _Compare>
static inline const _T& max(const _T& _a, const _T& _b, _Compare _compare) {
  return _compare(_a, _b) ? _a : _b;
}
#endif
#endif /* !max */

#ifndef sign
#if !defined(__cplusplus)

#define __DEFINE_SIGN(name, T)                                                 \
    static inline T name(T x) { return (x < 0) ? -1 : 1; }

/**
 * Sign of a char value: -1 when negative, 1 otherwise.
 *
 * @param x The value.
 * @return -1 when x is negative, 1 otherwise.
 *
 * ### Example
 * @code{.c}
 * sign_char((char)-5);
 * @endcode
 */
__DEFINE_SIGN(sign_char, char)
/**
 * Sign of a signed char value: -1 when negative, 1 otherwise.
 *
 * @param x The value.
 * @return -1 when x is negative, 1 otherwise.
 *
 * ### Example
 * @code{.c}
 * sign_schar((signed char)-5);
 * @endcode
 */
__DEFINE_SIGN(sign_schar, signed char)
/**
 * Sign of a short: -1 when negative, 1 otherwise (zero gives 1).
 *
 * @param x The value to test.
 * @return -1 if x is negative, 1 otherwise.
 *
 * ### Example
 * @code{.c}
 * short v = -7;
 * sign_short(v);
 * @endcode
 */
__DEFINE_SIGN(sign_short, short)
/**
 * Sign of an int: -1 when negative, 1 otherwise (zero gives 1).
 *
 * @param x The value to test.
 * @return -1 if x is negative, 1 otherwise.
 *
 * ### Example
 * @code{.c}
 * int v = -7;
 * sign_int(v);
 * @endcode
 */
__DEFINE_SIGN(sign_int, int)
/**
 * Sign of a long: -1 when negative, 1 otherwise (zero gives 1).
 *
 * @param x The value to test.
 * @return -1 if x is negative, 1 otherwise.
 *
 * ### Example
 * @code{.c}
 * long v = -7;
 * sign_long(v);
 * @endcode
 */
__DEFINE_SIGN(sign_long, long)
/**
 * Sign of a long long: -1 when negative, 1 otherwise (zero gives 1).
 *
 * @param x The value to test.
 * @return -1 if x is negative, 1 otherwise.
 *
 * ### Example
 * @code{.c}
 * long long v = 42;
 * sign_llong(v);
 * @endcode
 */
__DEFINE_SIGN(sign_llong, long long)

#undef __DEFINE_SIGN
/**
 * Sign of a value: -1 when negative, 1 otherwise (zero gives 1); in C it is a macro whose type is chosen by _Generic,
 * and in C++ it is overloads for int, short and long instead.
 *
 * @param x The value to test.
 *
 * ### Example
 * @code{.c}
 * int v = -3;
 * sign(v);
 * @endcode
 */
#define sign(x)                                                                \
    _Generic(((x) < 0) ? -1 : 1,                                               \
              char: sign_char,                                                 \
       signed char: sign_schar,                                                \
             short: sign_short,                                                \
               int: sign_int,                                                  \
              long: sign_long,                                                 \
         long long: sign_llong,                                                \
         default: "bad type for sign")(x)
#else
static inline constexpr int sign(signed int _x) { return (_x < 0) ? -1 : 1; }

static inline constexpr int sign(signed short _x) { return (_x < 0) ? -1 : 1; }

static inline constexpr int sign(signed long _x) { return (_x < 0) ? -1 : 1; }
#endif
#endif /* !sign */

#ifndef clamp
#if !defined(__cplusplus)
/**
 * Restricts a value to a range, returning the lower bound when the value is at or below it, the upper bound when it is
 * at or above it, and the value itself otherwise.
 *
 * @param x The value to clamp.
 * @param y The lower bound.
 * @param z The upper bound.
 *
 * ### Example
 * @code{.c}
 * int v = 128;
 * clamp(v, 0, 255);
 * @endcode
 */
#define clamp(x, y, z)                                                         \
    __extension__ ({                                                           \
       __typeof__ (x) _x = (x);                                                \
       __typeof__ (y) _y = (y);                                                \
       __typeof__ (z) _z = (z);                                                \
       (_x <= _y) ? _y : ((_x >= _z) ? _z : _x);                               \
    })
#else
template<typename _T>
constexpr const _T& clamp(const _T& _value, const _T& _min, const _T& _max) {
  return (_value < _min) ? _min : (_max < _value) ? _max : _value;
}

template<typename _T, typename _Comparer>
constexpr const _T&
clamp(const _T& _value, const _T& _min, const _T& _max, _Comparer _compare) {
  return _compare(_value, _min) ? _min : _compare(_max, _value) ? _max : _value;
}
#endif
#endif /* !clamp */

#ifndef abs
#if !defined(__cplusplus)
/* The magnitude, as the C++ overloads below: libyaul returned 0 for every
 * a >= 0 (#187) */
#define __DEFINE_ABS(name, T)                                                  \
    static inline T name(T a) { return (a < 0) ? -a : a; }

/**
 * Absolute value of a char: returns a when non-negative, negated when negative.
 *
 * @param a The value to take the magnitude of.
 * @return The magnitude of a.
 *
 * ### Example
 * @code{.c}
 * char c = -1;
 * abs_char(c);
 * @endcode
 */
__DEFINE_ABS(abs_char, char)
/**
 * Absolute value of a signed char: returns a when non-negative, negated when negative.
 *
 * @param a The value to take the magnitude of.
 * @return The magnitude of a.
 *
 * ### Example
 * @code{.c}
 * signed char c = -42;
 * abs_schar(c);
 * @endcode
 */
__DEFINE_ABS(abs_schar, signed char)
/**
 * Absolute value of a short: returns a when non-negative, negated when negative.
 *
 * @param a The value to take the magnitude of.
 * @return The magnitude of a.
 *
 * ### Example
 * @code{.c}
 * short s = -5;
 * abs_short(s);
 * @endcode
 */
__DEFINE_ABS(abs_short, short)
/**
 * Absolute value of an int: returns a when non-negative, negated when negative.
 *
 * @param a The value to take the magnitude of.
 * @return The magnitude of a.
 *
 * ### Example
 * @code{.c}
 * int i = -42;
 * abs_int(i);
 * @endcode
 */
__DEFINE_ABS(abs_int, int)
/**
 * Absolute value of a long: returns a when non-negative, negated when negative.
 *
 * @param a The value to take the magnitude of.
 * @return The magnitude of a.
 *
 * ### Example
 * @code{.c}
 * long l = -42;
 * abs_long(l);
 * @endcode
 */
__DEFINE_ABS(abs_long, long)
/**
 * Absolute value of a long long: returns a when non-negative, negated when negative.
 *
 * @param a The value to take the magnitude of.
 * @return The magnitude of a.
 *
 * ### Example
 * @code{.c}
 * long long ll = -42;
 * abs_llong(ll);
 * @endcode
 */
__DEFINE_ABS(abs_llong, long long)

#undef __DEFINE_ABS

/**
 * Absolute value of a signed integer: returns a when non-negative, negated when negative; in C it is a macro whose type
 * is chosen by _Generic, and in C++ it is overloads for char, signed char and short, with int, long and long long
 * coming from <stdlib.h> instead.
 *
 * @param a The value to take the magnitude of.
 *
 * ### Example
 * @code{.c}
 * int v = -42;
 * abs(v);
 * @endcode
 */
#define abs(a)                                                                 \
    _Generic(((a) < 0) ? -(a) : (a),                                           \
              char: abs_char,                                                  \
       signed char: abs_schar,                                                 \
             short: abs_short,                                                 \
               int: abs_int,                                                   \
              long: abs_long,                                                  \
         long long: abs_llong,                                                 \
         default: "bad type for abs")(a)
#else
static inline char abs(char _a) { return (_a < 0) ? -_a : _a; }

static inline signed char abs(signed char _a) { return (_a < 0) ? -_a : _a; }

static inline short abs(short _a) { return (_a < 0) ? -_a : _a; }

/* int, long and long long: libstdc++'s, from <stdlib.h> above, the same results (#48) */
#endif
#endif /* !abs */

#endif /* !_JANUS_GAMEMATH_DEFS_H_ */
