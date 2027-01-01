/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_FIX16_QUAT_H_
#define _JANUS_GAMEMATH_FIX16_QUAT_H_

/**
 * @file
 * @brief Declares fixed-point quaternion types, Euler and axis-angle conversions, conjugation, multiplication, and
 * string output.
 */

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>

#include <gamemath/fix16.h>
#include <gamemath/fix16/fix16_vec3.h>
#include <gamemath/angle.h>

/// @addtogroup MATH_FIX16_VECTOR
/// @defgroup MATH_FIX16_QUAT quaternions
/// @ingroup MATH_FIX16_VECTOR
/// @{

#if !defined(__cplusplus)
/// @brief Macro for defininge @p fix16_quat_t constant values.
///
/// @note The argument is evaluated multiple times, and also otherwise you
/// should only use this for constant values. For runtime-conversions, use the
/// inlined functions below.
///
/// @param w The constant value.
/// @param x The constant value.
/// @param y The constant value.
/// @param z The constant value.
#define FIX16_QUAT_INITIALIZER(x, y, z, w)                                     \
{                                                                              \
    {                                                                          \
        FIX16(x),                                                              \
        FIX16(y),                                                              \
        FIX16(z)                                                               \
    },                                                                         \
    FIX16(w)                                                                   \
}
#endif /* !__cplusplus */

#if !defined(__cplusplus)
/// @brief Fixed point Q16.16.
typedef struct {
    /** The quaternion's vector part (x, y, z), in fixed point Q16.16. */
    fix16_vec3_t comp;
    /// @brief The quaternion's scalar part, in fixed point Q16.16.
    fix16_t w;
} fix16_quat_t;
#else
/// @brief Fixed point Q16.16.
struct fix16_quat_t {
    /// @brief The quaternion's vector part (x, y, z), in fixed point Q16.16. C++ form of the same type.
    fix16_vec3_t comp;
    /// @brief The quaternion's scalar part, in fixed point Q16.16. C++ form of the same type.
    fix16_t w;

    fix16_quat_t()                    = default;
    fix16_quat_t(fix16_quat_t&&)      = default;
    fix16_quat_t(const fix16_quat_t&) = default;

    constexpr inline fix16_quat_t(fix16_t x_, fix16_t y_, fix16_t z_, fix16_t w_);
    constexpr inline fix16_quat_t(const fix16_vec3_t& comp_, fix16_t w_);

    ~fix16_quat_t() = default;

    fix16_quat_t& operator=(const fix16_quat_t& other) = default;
    fix16_quat_t& operator=(fix16_quat_t&& other)      = default;

    inline const fix16_quat_t operator*(const fix16_quat_t& other) const;

    inline size_t to_string(char* buffer, int32_t decimals = 7) const;

    ///
    static inline fix16_quat_t from_euler(const euler_t& angles);

    ///
    static inline fix16_quat_t from_axis_angle(const fix16_vec3_t& axis, angle_t angle);

    ///
    static inline constexpr fix16_quat_t from_double(double x, double y, double z, double w);

    ///
    static inline fix16_quat_t conjugate(const fix16_quat_t& q);
};

static_assert(sizeof(fix16_quat_t) == 16);
#endif /* !__cplusplus */

__BEGIN_DECLS

/// @brief Convert Euler angles to a quaternion: fix16_quat_euler_sincos with fix16_sincos's sine and cosine of
/// each half angle, angle_int32_to(r) >> 1 (-32768 taken as 32768, the shift rounding down), gamemath's table of
/// 1024 steps a turn read at the half's top 10 bits; for a slow turn take fix16_sincos_lerp (#1268) or
/// fix16_sincos_trunc (#576) of each half angle and call the entry with the pairs (#590).
///
/// @param      rx     The angle about X, 65536 a turn.
/// @param      ry     The angle about Y.
/// @param      rz     The angle about Z.
/// @param[out] result The quaternion.
///
/// ### Example
/// @code{.c}
/// fix16_quat_t q;
/// fix16_quat_euler(DEG2ANGLE(90), DEG2ANGLE(45), 0, &q);
/// @endcode
extern void fix16_quat_euler(angle_t rx, angle_t ry, angle_t rz,
  fix16_quat_t *result);

/// @brief The quaternion of Euler turns from the caller's sines and cosines of the half angles (#590).
///
/// @details The order is YZX, Y heading, Z attitude and X bank: with (s1, c1) Y's pair, (s2, c2) Z's and (s3, c3)
/// X's, s1s2 = fix16_mul(s1, s2), s1c2 = fix16_mul(s1, c2), c1c2 = fix16_mul(c1, c2) and c1s2 = fix16_mul(c1, s2);
/// then w = fix16_mul(c1c2, c3) - fix16_mul(s1s2, s3), x = fix16_mul(s1s2, c3) + fix16_mul(c1c2, s3),
/// y = fix16_mul(s1c2, c3) + fix16_mul(c1s2, s3) and z = fix16_mul(c1s2, c3) - fix16_mul(s1c2, s3).
/// fix16_mul is dmuls.l's exact 64-bit product of which bits 16 to 47 are kept: the product over 65536 rounded
/// down, its low 32 bits. A sum or difference of two is kept modulo 2^32.
/// Any two words are taken as the sine and cosine: a pair whose squares don't sum to 1.0 scales as it turns.
///
/// @param      sin_x  The sine of half the angle about X, 16.16.
/// @param      cos_x  Its cosine.
/// @param      sin_y  The sine of half the angle about Y.
/// @param      cos_y  Its cosine.
/// @param      sin_z  The sine of half the angle about Z.
/// @param      cos_z  Its cosine.
/// @param[out] result The quaternion, all four words.
///
/// ### Example
/// @code{.c}
/// fix16_t sx, cx, sy, cy, sz, cz; // of half of each angle
/// fix16_sincos(DEG2ANGLE(45 / 2.0), &sx, &cx);
/// fix16_sincos(DEG2ANGLE(90 / 2.0), &sy, &cy);
/// fix16_sincos(DEG2ANGLE(0.0), &sz, &cz);
/// fix16_quat_t q;
/// fix16_quat_euler_sincos(sx, cx, sy, cy, sz, cz, &q);
/// @endcode
extern void fix16_quat_euler_sincos(fix16_t sin_x, fix16_t cos_x, fix16_t sin_y,
  fix16_t cos_y, fix16_t sin_z, fix16_t cos_z, fix16_quat_t *result);

/// @brief Convert an axis-angle representation to a quaternion: fix16_quat_axis_sincos with fix16_sincos's sine
/// and cosine of half the angle, taken as fix16_quat_euler takes it (#590).
///
/// @param      axis   The axis.
/// @param      angle  The angle, 65536 a turn.
/// @param[out] result The quaternion.
///
/// ### Example
/// @code{.c}
/// const fix16_vec3_t axis = FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0);
/// fix16_quat_t q;
/// fix16_quat_axis_angle(&axis, DEG2ANGLE(90), &q); // a quarter turn about +y
/// @endcode
extern void fix16_quat_axis_angle(const fix16_vec3_t *axis, angle_t angle,
  fix16_quat_t *result);

/// @brief The quaternion of a turn about an axis from the caller's sine and cosine of the half angle (#590).
///
/// @details w is the cosine as it is; x, y and z are the axis scaled by the sine, fix16_vec3_scaled: each
/// fix16_mul(sin_value, the axis's word).
/// fix16_mul is dmuls.l's exact 64-bit product of which bits 16 to 47 are kept: the product over 65536 rounded
/// down, its low 32 bits. A sum or difference of two is kept modulo 2^32.
///
/// @param      axis      The axis, as it is: a unit axis gives a unit quaternion.
/// @param      sin_value The sine of half the angle, 16.16.
/// @param      cos_value Its cosine.
/// @param[out] result    The quaternion, all four words.
///
/// ### Example
/// @code{.c}
/// const fix16_vec3_t axis = FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0);
/// fix16_t sin_half, cos_half;
/// fix16_sincos(DEG2ANGLE(90 / 2.0), &sin_half, &cos_half); // of half the turn
/// fix16_quat_t q;
/// fix16_quat_axis_sincos(&axis, sin_half, cos_half, &q); // a quarter turn about +y
/// @endcode
extern void fix16_quat_axis_sincos(const fix16_vec3_t *axis, fix16_t sin_value,
  fix16_t cos_value, fix16_quat_t *result);

/// @brief Negates the vector part and keeps the scalar part, giving the conjugate quaternion.
///
/// @param q0 The quaternion to conjugate.
/// @param[out] result The conjugate.
///
/// ### Example
/// @code{.c}
/// fix16_quat_t q = FIX16_QUAT_INITIALIZER(0.0, 0.0, 0.0, 1.0);
/// fix16_quat_t qc;
/// fix16_quat_conjugate(&q, &qc);
/// @endcode
extern void fix16_quat_conjugate(const fix16_quat_t *q0, fix16_quat_t *result);

/// @brief The quaternion product q0 q1 (Hamilton's), into result.
///
/// @param q0 The first quaternion.
/// @param q1 The second quaternion.
/// @param[out] result The product.
///
/// ### Example
/// @code{.c}
/// fix16_quat_t a = FIX16_QUAT_INITIALIZER(0.0, 0.0, 0.0, 1.0);
/// fix16_quat_t b = FIX16_QUAT_INITIALIZER(0.0, 0.0, 0.0, 1.0);
/// fix16_quat_t c;
/// fix16_quat_mul(&a, &b, &c);
/// @endcode
extern void fix16_quat_mul(const fix16_quat_t *q0, const fix16_quat_t *q1,
  fix16_quat_t *result);

/// @brief Rotates a vector by a quaternion (q0 * v0 * q0_conjugate), into result.
///
/// @param q0 The rotation quaternion.
/// @param v0 The vector to rotate.
/// @param[out] result The rotated vector.
///
/// ### Example
/// @code{.c}
/// fix16_quat_t q = FIX16_QUAT_INITIALIZER(0.0, 0.0, 0.0, 1.0);
/// fix16_vec3_t v = FIX16_VEC3(1.0, 2.0, 3.0), vr;
/// fix16_quat_vec3_mul(&q, &v, &vr);
/// @endcode
extern void fix16_quat_vec3_mul(const fix16_quat_t *q0,
  const fix16_vec3_t *v0, fix16_vec3_t *result);

/// @brief Formats a quaternion as "<x,y,z,w>" into buffer.
///
/// @param q0 The quaternion.
/// @param buffer The output buffer.
/// @param decimals The number of decimal places for each component.
///
/// @return The string length, not counting the NUL character.
///
/// ### Example
/// @code{.c}
/// fix16_quat_t q = FIX16_QUAT_INITIALIZER(0.0, 0.0, 0.0, 1.0);
/// char buf[64];
/// fix16_quat_str(&q, buf, 7);
/// @endcode
extern size_t fix16_quat_str(const fix16_quat_t *q0, char *buffer,
  int32_t decimals);

__END_DECLS

#if defined(__cplusplus)
constexpr inline fix16_quat_t::fix16_quat_t(fix16_t x_, fix16_t y_, fix16_t z_, fix16_t w_) : comp({x_, y_, z_}), w(w_) { }

constexpr inline fix16_quat_t::fix16_quat_t(const fix16_vec3_t& comp_, fix16_t w_) : comp(comp_), w(w_) { }

inline const fix16_quat_t fix16_quat_t::operator*(const fix16_quat_t& other) const {
    fix16_quat_t result;
    fix16_quat_mul(this, &other, &result);

    return result;
}

inline size_t fix16_quat_t::to_string(char* buffer, int32_t decimals) const { return fix16_quat_str(this, buffer, decimals); }

inline fix16_quat_t fix16_quat_t::from_euler(const euler_t& angles) {
    fix16_quat_t result;
    fix16_quat_euler(angles.pitch, angles.yaw, angles.roll, &result);

    return result;
}

inline fix16_quat_t fix16_quat_t::from_axis_angle(const fix16_vec3_t& axis, angle_t angle) {
    fix16_quat_t result;
    fix16_quat_axis_angle(&axis, angle, &result);

    return result;
}

constexpr inline fix16_quat_t fix16_quat_t::from_double(double x, double y, double z, double w) {
    return fix16_quat_t{{fix16_t::from_double(x), fix16_t::from_double(y), fix16_t::from_double(z)}, fix16_t::from_double(w)};
}

inline fix16_quat_t fix16_quat_t::conjugate(const fix16_quat_t& q) {
    fix16_quat_t result;
    fix16_quat_conjugate(&q, &result);

    return result;
}
#endif /* __cplusplus */

/// @}

#endif /* !_JANUS_GAMEMATH_FIX16_QUAT_H_ */
