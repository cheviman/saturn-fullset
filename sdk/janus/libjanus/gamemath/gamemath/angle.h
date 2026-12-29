/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_ANGLE_H_
#define _JANUS_GAMEMATH_ANGLE_H_

/**
 * @file
 * @brief Declares the angle_t and euler_t types with conversion macros and functions between radians, degrees, and
 * fixed-point angle representations for 3D rotation math.
 */

#include <sys/cdefs.h>

#include <limits.h>
#include <stdint.h>

#include <gamemath/defs.h>
#include <gamemath/fix16.h>
#include <gamemath/float.h>

/// @addtogroup MATH
/// @defgroup MATH_ANGLE Angle
/// @ingroup MATH
/// @{

/* angle_t is 65536 a turn, so a constant takes the turn's 16 bits: 270.0 degrees is -90.0. C leaves the cast of a
 * double past int16_t's range undefined, and GCC gives 32767 for such a constant (#1159), while C++ doesn't take it as
 * a constant at all (#1151). So the value goes to int32_t first, and C keeps its low 16 bits, with their sign, by a
 * product by 0x10000 and a shift back: after a plain cast to int16_t, -pedantic still warns "overflow in constant
 * expression" in a static initializer. From -180 to under 180 degrees these steps change nothing. In C++ angle_t is a
 * class of one int16_t */

/// @brief Converts a radian value to an angle_t.
///
/// @param d The angle in radians; a half turn or more wraps.
#if !defined(__cplusplus)
#define RAD2ANGLE(d) ((angle_t)((int32_t)((uint32_t)(int32_t)((65536.0 * (d)) / (2.0 * M_PI)) * 0x10000U) >> 16))
#else
#define RAD2ANGLE(d) (angle_t(static_cast<int16_t>(static_cast<int32_t>((65536.0 * (d)) / (2.0 * M_PI)))))
#endif /* !__cplusplus */

/// @brief Converts a degree value to an angle_t.
///
/// @param d The angle in degrees; 180.0 or more wraps: 270.0 is -90.0.
#if !defined(__cplusplus)
#define DEG2ANGLE(d) ((angle_t)((int32_t)((uint32_t)(int32_t)((65536.0 * (d)) / 360.0) * 0x10000U) >> 16))
#else
#define DEG2ANGLE(d) (angle_t(static_cast<int16_t>(static_cast<int32_t>((65536.0 * (d)) / 360.0))))
#endif /* !__cplusplus */

#if !defined(__cplusplus)
/// @brief An angle in units where 65536 equals a full turn.
typedef int16_t angle_t;

/// @brief An Euler angle triplet: pitch, yaw and roll.
typedef struct euler {
    /// @brief The pitch component.
    angle_t pitch;
    /// @brief The yaw component.
    angle_t yaw;
    /// @brief The roll component.
    angle_t roll;
} euler_t;
#else
/// @brief An angle in units where 65536 equals a full turn, as a C++ class wrapping a 16-bit value.
struct angle_t {
    /// @brief The raw 16-bit angle value.
    int16_t value;

    angle_t() = default;

    explicit constexpr angle_t(int32_t v);

    inline angle_t operator+(angle_t other) const;
    inline angle_t operator-(angle_t other) const;
    constexpr inline angle_t operator-() const;
    inline angle_t operator>>(int32_t other) const;
    inline angle_t operator<<(int32_t other) const;

    inline angle_t& operator+=(angle_t rhs);
    inline angle_t& operator-=(angle_t rhs);

    inline bool operator<(angle_t other) const;
    inline bool operator<(int32_t other) const;
    inline bool operator>(angle_t other) const;
    inline bool operator>(int32_t other) const;
    inline bool operator<=(angle_t other) const;
    inline bool operator<=(int32_t other) const;
    inline bool operator>=(angle_t other) const;
    inline bool operator>=(int32_t other) const;
    inline bool operator==(angle_t other) const;
    inline bool operator==(int32_t other) const;

    static constexpr inline angle_t from_rad_double(double rad);

    static constexpr inline angle_t from_deg_double(double value);

    inline angle_t from_deg(fix16_t degree);

    inline angle_t from_rad(fix16_t rad);

    inline size_t to_string(char* buffer, int32_t decimals = 7) const;
};

static_assert(sizeof(angle_t) == 2, "angle_t is passed to C as its int16_t");

/// @brief An Euler angle triplet: pitch, yaw and roll, as the C++ version.
struct euler_t {
    /// @brief The pitch component.
    angle_t pitch;
    /// @brief The yaw component.
    angle_t yaw;
    /// @brief The roll component.
    angle_t roll;
};
#endif /* !__cplusplus */

#if !defined(__cplusplus)
/// @brief Converts an angle_t to degrees in fixed point (16.16).
///
/// @param angle The angle to convert.
///
/// @return The angle in degrees as a fix16_t.
///
/// ### Example
/// @code{.c}
/// angle_t a = DEG2ANGLE(45.0);
/// fix16_t d = angle_deg_to(a);
/// @endcode
static inline fix16_t __always_inline
angle_deg_to(angle_t angle)
{
    return (angle * 360);
}

/// @brief Converts an angle_t to radians in fixed point (16.16).
///
/// @param angle The angle to convert.
///
/// @return The angle in radians as a fix16_t.
///
/// ### Example
/// @code{.c}
/// angle_t a = DEG2ANGLE(45.0);
/// fix16_t r = angle_rad_to(a);
/// @endcode
static inline fix16_t __always_inline
angle_rad_to(angle_t angle)
{
    return fix16_mul(angle, FIX16(2.0 * M_PI));
}

/**
 * Converts an angle to a plain 32-bit integer.
 *
 * @param angle The angle to convert.
 * @return The angle as an int32_t; values at or below SHRT_MIN are cast through uint16_t before being returned.
 *
 * ### Example
 * @code{.c}
 * angle_t a = DEG2ANGLE(45.0);
 * int32_t deg = angle_int32_to(a);
 * @endcode
 */
static inline int32_t
angle_int32_to(angle_t angle)
{
    return (angle <= SHRT_MIN) ? (uint16_t)angle : angle;
}
#else
constexpr angle_t operator"" _deg(long double v) { return angle_t::from_deg_double(v); }

constexpr angle_t operator"" _rad(long double v) { return angle_t::from_rad_double(v); }

constexpr angle_t::angle_t(int32_t v) : value(v) {}

inline angle_t angle_t::operator+(angle_t other) const { return angle_t{value + other.value}; }
inline angle_t angle_t::operator-(angle_t other) const { return angle_t{value - other.value}; }

constexpr inline angle_t angle_t::operator-() const {
    return angle_t{-value};
}

inline angle_t angle_t::operator>>(int32_t other) const {
    return angle_t{(value <= SHRT_MIN) ? (static_cast<uint16_t>(value) >> other) : (value >> other)};
}

inline angle_t angle_t::operator<<(int32_t other) const {
    return angle_t{(value <= SHRT_MIN) ? (static_cast<int32_t>(value & 0xFFFF) << other) : (value << other)};
}

inline angle_t& angle_t::operator+=(angle_t rhs) {
    *this += rhs;
    return *this;
}

inline angle_t& angle_t::operator-=(angle_t rhs) {
    *this -= rhs;
    return *this;
}

inline bool angle_t::operator<(angle_t other) const { return value < other.value; }
inline bool angle_t::operator<(int32_t other) const { return value < other; }
inline bool angle_t::operator>(angle_t other) const { return value > other.value; }
inline bool angle_t::operator>(int32_t other) const { return value > other; }
inline bool angle_t::operator<=(angle_t other) const { return value <= other.value; }
inline bool angle_t::operator<=(int32_t other) const { return value <= other; }
inline bool angle_t::operator>=(angle_t other) const { return value >= other.value; }
inline bool angle_t::operator>=(int32_t other) const { return value >= other; }
inline bool angle_t::operator==(angle_t other) const { return value == other.value; }
inline bool angle_t::operator==(int32_t other) const { return value == other; }

inline angle_t angle_t::from_deg(fix16_t degree) {
    constexpr fix16_t scale{fix16_t::from_double(1.0 / 360.0)};

    // Drop the fractional part of the fixed value
    return angle_t{fix16_low_mul(scale, degree)};
}

inline angle_t angle_t::from_rad(fix16_t rad) {
    constexpr fix16_t scale{fix16_t::from_double(1.0 / M_PI)};

    // Drop the fractional part of the fixed value
    return angle_t{fix16_low_mul(scale, rad)};
}

constexpr inline angle_t angle_t::from_rad_double(double rad) {
    constexpr double _2pi = 2.0 * M_PI;

    return angle_t{fix16_t::from_double(__gamemath_fmod(rad + _2pi, _2pi) / _2pi).fractional()};
}

constexpr inline angle_t angle_t::from_deg_double(double value) {
    return angle_t{fix16_t::from_double(__gamemath_fmod(value + 360.0, 360.0) / 360.0).fractional()};
}

inline size_t angle_t::to_string(char* buffer, int32_t decimals) const { return fix16_t{(uint32_t)value}.to_string(buffer, decimals); }
#endif /* !__cplusplus */

/// @}

#endif /* !_JANUS_GAMEMATH_ANGLE_H_ */
