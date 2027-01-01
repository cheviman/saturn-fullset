/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes <abra185@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_FIX16_MAT43_H_
#define _JANUS_GAMEMATH_FIX16_MAT43_H_

/**
 * @file
 * @brief Declares a fixed-point 4x3 affine transformation matrix type and functions for rotation, inversion, vector
 * transformation, and matrix composition.
 */

#include <gamemath/angle.h>
#include <gamemath/fix16/fix16_vec3.h>
#include <gamemath/fix16/fix16_mat33.h>

/// @addtogroup MATH_FIX16_MATRIX
/// @defgroup MATH_FIX16_MATRIX4X3 4x3
/// @ingroup MATH_FIX16_MATRIX
/// @{

/// @brief The number of rows in a 4x3 affine matrix, 4.
#define FIX16_MAT43_ROWS    (4)
/// @brief The number of columns in a 4x3 affine matrix, 3.
#define FIX16_MAT43_COLUMNS (3)

/// @brief The total number of fixed-point values in a 4x3 matrix, FIX16_MAT43_ROWS times FIX16_MAT43_COLUMNS.
#define FIX16_MAT43_ARR_COUNT (FIX16_MAT43_COLUMNS * FIX16_MAT43_ROWS)

#if !defined(__cplusplus)
/// @cond
// TODO: Remove this
struct fix16_vec3;
// TODO: Remove this
struct fix16_mat33;

// TODO: Remove this
typedef struct fix16_mat33 fix16_mat33_t;
/// @endcond

/// @brief A 4x3 affine transformation matrix in row-major order, holding a 3x3 rotation matrix and a translation
/// vector.
typedef struct fix16_mat43 {
    /// @brief The 3x3 rotation sub-matrix.
    fix16_mat33_t rotation;
    /// @brief The translation vector.
    fix16_vec3_t translation;
} fix16_mat43_t;
#else
struct fix16_vec3_t;
struct fix16_mat33_t;

struct fix16_mat43_t {
    /// @brief The 3x3 rotation sub-matrix.
    fix16_mat33_t rotation;
    /// @brief The translation vector.
    fix16_vec3_t translation;

    fix16_mat43_t()                     = default;
    fix16_mat43_t(fix16_mat43_t&&)      = default;
    fix16_mat43_t(const fix16_mat43_t&) = default;

    constexpr fix16_mat43_t(
        // Row 0
        fix16_t m00, fix16_t m01, fix16_t m02,
        // Row 1
        fix16_t m10, fix16_t m11, fix16_t m12,
        // Row 2
        fix16_t m20, fix16_t m21, fix16_t m22,
        // Row 3
        fix16_t m30, fix16_t m31, fix16_t m32);

    fix16_mat43_t(const fix16_vec3_t& row0, const fix16_vec3_t& row1, const fix16_vec3_t& row2, const fix16_vec3_t& row3);

    fix16_mat43_t& operator=(const fix16_mat43_t& other) = default;
    fix16_mat43_t& operator=(fix16_mat43_t&& other)      = default;

    inline fix16_mat43_t operator*(const fix16_mat43_t& other) const;

    static inline constexpr fix16_mat43_t identity();

    static inline constexpr fix16_mat43_t zero();

    static inline constexpr fix16_mat43_t from_double(
        // Row 0
        double m00, double m01, double m02,
        // Row 1
        double m10, double m11, double m12,
        // Row 2
        double m20, double m21, double m22,
        // Row 3
        double m30, double m31, double m32);

    inline void set_identity();

    inline void set_zero();

    inline void invert();

    inline void rotate_x(angle_t pitch);

    inline void rotate_y(angle_t yaw);

    inline void rotate_z(angle_t roll);

    inline size_t to_string(char* buffer, int32_t decimals = 7) const;

    static inline void create_rotx(angle_t pitch, fix16_mat43_t& result);

    static inline void create_roty(angle_t yaw, fix16_mat43_t& result);

    static inline void create_rotz(angle_t roll, fix16_mat43_t& result);

    static inline void create_rot(const euler_t& angles, fix16_mat43_t& result);

    static inline fix16_vec3_t transform_vector(const fix16_mat43_t& m0, const fix16_vec3_t& v);

    static inline fix16_vec3_t transform_position(const fix16_mat43_t& m0, const fix16_vec3_t& v);
};

static_assert(sizeof(fix16_mat43_t) == (sizeof(fix16_t) * FIX16_MAT43_ARR_COUNT));
#endif /* !__cplusplus */

__BEGIN_DECLS

/// @brief Sets every element of the matrix to zero.
///
/// @param m0 The matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m;
/// fix16_mat43_zero(&m);
/// @endcode
extern void fix16_mat43_zero(fix16_mat43_t *m0);

/// @brief Sets the matrix to the identity: rotation becomes the identity matrix and translation becomes zero.
///
/// @param m0 The matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m;
/// fix16_mat43_identity(&m);
/// @endcode
extern void fix16_mat43_identity(fix16_mat43_t *m0);

/// @brief Copies the rotation and translation of m0 into result.
///
/// @param m0 The source matrix.
/// @param[out] result The destination matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t src, dst;
/// fix16_mat43_identity(&src);
/// fix16_mat43_dup(&src, &dst);
/// @endcode
extern void fix16_mat43_dup(const fix16_mat43_t *m0, fix16_mat43_t *result);

/// @brief Inverts the matrix, assuming the rotation part is orthogonal: transposes the 3x3 rotation and negates the
/// translation accordingly.
///
/// @param m0 The source matrix.
/// @param[out] result The inverted matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m, inv;
/// fix16_mat43_identity(&m);
/// fix16_mat43_invert(&m, &inv);
/// @endcode
extern void fix16_mat43_invert(const fix16_mat43_t *m0, fix16_mat43_t *result);

/// @brief Inverts the matrix in place, assuming the rotation part is orthogonal: transposes the 3x3 rotation and
/// negates the translation accordingly.
///
/// @param m0 The matrix, overwritten with its inverse.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m;
/// fix16_mat43_identity(&m);
/// fix16_mat43_inplace_invert(&m);
/// @endcode
extern void fix16_mat43_inplace_invert(fix16_mat43_t *m0);

/// @brief Builds the axes of a view from one position toward another with a given up direction, and leaves the position
/// itself in the translation.
/// @details So it isn't the whole view matrix: that one's translation is less each row of the rotation by from
/// (libmic3d's camera_lookat() puts it).
///
/// @param from The eye position.
/// @param to The target position.
/// @param up The up direction.
/// @param[out] result The view's rotation, with from as its translation.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t eye = FIX16_VEC3(1.0, 2.0, 3.0), target = FIX16_VEC3(0.0, 0.0, 0.0);
/// fix16_vec3_t up = FIX16_VEC3(0.0, 1.0, 0.0);
/// fix16_mat43_t view;
/// fix16_mat43_lookat(&eye, &target, &up, &view);
/// @endcode
extern void fix16_mat43_lookat(const fix16_vec3_t *from, const fix16_vec3_t *to,
  const fix16_vec3_t *up, fix16_mat43_t *result);

/// @brief Multiplies two 4x3 matrices: multiplies the rotations and transforms m1's translation by m0.
///
/// @param m0 The left matrix.
/// @param m1 The right matrix.
/// @param[out] result The product matrix. It may be m0 or m1 (#927); as m1 it costs a copy of it.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t a, b, c;
/// fix16_mat43_identity(&a);
/// fix16_mat43_identity(&b);
/// fix16_mat43_mul(&a, &b, &c);
/// @endcode
extern void fix16_mat43_mul(const fix16_mat43_t *m0, const fix16_mat43_t *m1,
  fix16_mat43_t *result);

/// @brief Transforms a position vector by the matrix: multiplies by the rotation then adds the translation.
///
/// @param m0 The matrix.
/// @param v The position vector.
/// @param[out] result The transformed position. It may be v or m0's translation (#927).
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m;
/// fix16_mat43_identity(&m);
/// fix16_vec3_t pos = FIX16_VEC3(1.0, 2.0, 3.0), out;
/// fix16_mat43_pos3_mul(&m, &pos, &out);
/// @endcode
extern void fix16_mat43_pos3_mul(const fix16_mat43_t *m0, const fix16_vec3_t *v,
  fix16_vec3_t *result);

/// @brief Multiplies m0 by v, applying only the 3x3 rotation to the vector.
///
/// @param m0 The matrix.
/// @param v The vector.
/// @param[out] result The rotated vector. It may be v (#927).
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m;
/// fix16_mat43_identity(&m);
/// fix16_vec3_t v = FIX16_VEC3(1.0, 2.0, 3.0), out;
/// fix16_mat43_vec3_mul(&m, &v, &out);
/// @endcode
extern void fix16_mat43_vec3_mul(const fix16_mat43_t *m0, const fix16_vec3_t *v,
  fix16_vec3_t *result);

/// @brief m0 turned about X by an angle: fix16_mat43_x_sincos_rotate with fix16_sincos's sine and cosine of the angle
/// (gamemath's table of 1024 steps a turn, the angle's top 10 bits); for a slow turn take fix16_sincos_fine (#1272)
/// or fix16_sincos_trunc (#576); a program with another sine, or its own, calls the entry with it (#590).
///
/// @param      m0     The matrix.
/// @param      angle  The angle, 65536 a turn.
/// @param[out] result As fix16_mat43_x_sincos_rotate writes it.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m, result;
/// fix16_mat43_identity(&m);
/// fix16_mat43_x_rotate(&m, DEG2ANGLE(45.0), &result);
/// @endcode
extern void fix16_mat43_x_rotate(const fix16_mat43_t *m0, angle_t angle,
  fix16_mat43_t *result);

/// @brief m0 turned about X by the caller's sine and cosine (#590): m0 times the rotation, its translation
/// unchanged (#686).
///
/// @details result's rotation is fix16_mat33_x_sincos_rotate's of m0's, all nine words as that function writes
/// them; result's translation is m0's. A 4x3 matrix turned is m0 times the rotation, the meaning of
/// fix16_mat33_x_sincos_rotate and of fix16_mat43_inplace_x_sincos_rotate: the rotation turns the matrix's own
/// axes and leaves where it stands alone (Sebas's choice, #686).
///
/// @param      m0        The matrix.
/// @param      sin_value The sine, 16.16.
/// @param      cos_value The cosine, 16.16.
/// @param[out] result    The matrix turned. It may be m0: the translation is copied from m0 only when result is
///                       another matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m, result;
/// fix16_t sin_value, cos_value;
/// fix16_mat43_identity(&m);
/// fix16_sincos(DEG2ANGLE(45.0), &sin_value, &cos_value);
/// fix16_mat43_x_sincos_rotate(&m, sin_value, cos_value, &result);
/// @endcode
extern void fix16_mat43_x_sincos_rotate(const fix16_mat43_t *m0,
  fix16_t sin_value, fix16_t cos_value, fix16_mat43_t *result);

/// @brief m0 turned about Y by an angle: fix16_mat43_y_sincos_rotate with fix16_sincos's sine and cosine of the angle
/// (gamemath's table of 1024 steps a turn, the angle's top 10 bits); for a slow turn take fix16_sincos_fine (#1272)
/// or fix16_sincos_trunc (#576); a program with another sine, or its own, calls the entry with it (#590).
///
/// @param      m0     The matrix.
/// @param      angle  The angle, 65536 a turn.
/// @param[out] result As fix16_mat43_y_sincos_rotate writes it.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m, result;
/// fix16_mat43_identity(&m);
/// fix16_mat43_y_rotate(&m, DEG2ANGLE(90.0), &result);
/// @endcode
extern void fix16_mat43_y_rotate(const fix16_mat43_t *m0, angle_t angle,
  fix16_mat43_t *result);

/// @brief m0 turned about Y by the caller's sine and cosine (#590): m0 times the rotation, its translation
/// unchanged (#686).
///
/// @details result's rotation is fix16_mat33_y_sincos_rotate's of m0's, all nine words as that function writes
/// them; result's translation is m0's. A 4x3 matrix turned is m0 times the rotation, the meaning of
/// fix16_mat33_y_sincos_rotate and of fix16_mat43_inplace_y_sincos_rotate: the rotation turns the matrix's own
/// axes and leaves where it stands alone (Sebas's choice, #686).
///
/// @param      m0        The matrix.
/// @param      sin_value The sine, 16.16.
/// @param      cos_value The cosine, 16.16.
/// @param[out] result    The matrix turned. It may be m0: the translation is copied from m0 only when result is
///                       another matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m, result;
/// fix16_t sin_value, cos_value;
/// fix16_mat43_identity(&m);
/// fix16_sincos(DEG2ANGLE(45.0), &sin_value, &cos_value);
/// fix16_mat43_y_sincos_rotate(&m, sin_value, cos_value, &result);
/// @endcode
extern void fix16_mat43_y_sincos_rotate(const fix16_mat43_t *m0,
  fix16_t sin_value, fix16_t cos_value, fix16_mat43_t *result);

/// @brief m0 turned about Z by an angle: fix16_mat43_z_sincos_rotate with fix16_sincos's sine and cosine of the angle
/// (gamemath's table of 1024 steps a turn, the angle's top 10 bits); for a slow turn take fix16_sincos_fine (#1272)
/// or fix16_sincos_trunc (#576); a program with another sine, or its own, calls the entry with it (#590).
///
/// @param      m0     The matrix.
/// @param      angle  The angle, 65536 a turn.
/// @param[out] result As fix16_mat43_z_sincos_rotate writes it.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m, result;
/// fix16_mat43_identity(&m);
/// fix16_mat43_z_rotate(&m, DEG2ANGLE(30.0), &result);
/// @endcode
extern void fix16_mat43_z_rotate(const fix16_mat43_t *m0, angle_t angle,
  fix16_mat43_t *result);

/// @brief m0 turned about Z by the caller's sine and cosine (#590): m0 times the rotation, its translation
/// unchanged (#686).
///
/// @details result's rotation is fix16_mat33_z_sincos_rotate's of m0's, all nine words as that function writes
/// them; result's translation is m0's. A 4x3 matrix turned is m0 times the rotation, the meaning of
/// fix16_mat33_z_sincos_rotate and of fix16_mat43_inplace_z_sincos_rotate: the rotation turns the matrix's own
/// axes and leaves where it stands alone (Sebas's choice, #686).
///
/// @param      m0        The matrix.
/// @param      sin_value The sine, 16.16.
/// @param      cos_value The cosine, 16.16.
/// @param[out] result    The matrix turned. It may be m0: the translation is copied from m0 only when result is
///                       another matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m, turned;
/// fix16_t sin_value, cos_value;
/// fix16_mat43_identity(&m);
/// fix16_sincos(DEG2ANGLE(30), &sin_value, &cos_value); // one sine and cosine for many turns
/// fix16_mat43_z_sincos_rotate(&m, sin_value, cos_value, &turned);
/// @endcode
extern void fix16_mat43_z_sincos_rotate(const fix16_mat43_t *m0,
  fix16_t sin_value, fix16_t cos_value, fix16_mat43_t *result);

/// @brief Sets result to a rotation about X by rx, with no translation.
///
/// @param rx The angle, 65536 a turn.
/// @param[out] result The rotation matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t rot;
/// fix16_mat43_x_rotation_set(DEG2ANGLE(90.0), &rot);
/// @endcode
extern void fix16_mat43_x_rotation_set(angle_t rx, fix16_mat43_t *result);

/// @brief Sets result to a rotation about Y by ry, with no translation.
///
/// @param ry The angle, 65536 a turn.
/// @param[out] result The rotation matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t rot;
/// fix16_mat43_y_rotation_set(DEG2ANGLE(90.0), &rot);
/// @endcode
extern void fix16_mat43_y_rotation_set(angle_t ry, fix16_mat43_t *result);

/// @brief Sets result to a rotation about Z by rz, with no translation.
///
/// @param rz The angle, 65536 a turn.
/// @param[out] result The rotation matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t rot;
/// fix16_mat43_z_rotation_set(DEG2ANGLE(90.0), &rot);
/// @endcode
extern void fix16_mat43_z_rotation_set(angle_t rz, fix16_mat43_t *result);

/// @brief Sets result to a rotation by rx, ry and rz, with no translation.
///
/// @param rx The angle about X, 65536 a turn.
/// @param ry The angle about Y, 65536 a turn.
/// @param rz The angle about Z, 65536 a turn.
/// @param[out] result The rotation matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t rot;
/// fix16_mat43_rotation_set(DEG2ANGLE(45.0), DEG2ANGLE(90.0), DEG2ANGLE(0.0), &rot);
/// @endcode
extern void fix16_mat43_rotation_set(angle_t rx, angle_t ry, angle_t rz,
  fix16_mat43_t *result);

/// @brief Writes m0 to buffer as text: the 3x3 rotation, a newline, then the translation between pipes.
///
/// @param m0 The matrix.
/// @param buffer Where to write the string.
/// @param decimals How many fraction digits to show.
///
/// @return The string length, not counting the NUL character.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m;
/// fix16_mat43_identity(&m);
/// char buf[160];
/// size_t len;
/// len = fix16_mat43_str(&m, buf, 4);
/// @endcode
extern size_t fix16_mat43_str(const fix16_mat43_t *m0, char *buffer,
  int32_t decimals);

__END_DECLS

#ifdef __cplusplus
constexpr fix16_mat43_t::fix16_mat43_t(
    // Row 0
    fix16_t m00, fix16_t m01, fix16_t m02,
    // Row 1
    fix16_t m10, fix16_t m11, fix16_t m12,
    // Row 2
    fix16_t m20, fix16_t m21, fix16_t m22,
    // Row 3
    fix16_t m30, fix16_t m31, fix16_t m32)
    : rotation(// Row 0
               m00, m01, m02,
               // Row 1
               m10, m11, m12,
               // Row 2
               m20, m21, m22),
      translation(m30, m31, m32) {}

inline fix16_mat43_t fix16_mat43_t::operator*(const fix16_mat43_t& other) const {
    fix16_mat43_t result;

    fix16_mat43_mul(this, &other, &result);

    return result;
}

inline constexpr fix16_mat43_t fix16_mat43_t::identity() {
    return fix16_mat43_t{// Row 0
                         1.0_fp, 0.0_fp, 0.0_fp,
                         // Row 1
                         0.0_fp, 1.0_fp, 0.0_fp,
                         // Row 2
                         0.0_fp, 0.0_fp, 1.0_fp,
                         // Row 3
                         0.0_fp, 0.0_fp, 0.0_fp};
}

inline constexpr fix16_mat43_t fix16_mat43_t::zero() {
    return fix16_mat43_t{// Row 0
                         0.0_fp, 0.0_fp, 0.0_fp,
                         // Row 1
                         0.0_fp, 0.0_fp, 0.0_fp,
                         // Row 2
                         0.0_fp, 0.0_fp, 0.0_fp,
                         // Row 3
                         0.0_fp, 0.0_fp, 0.0_fp};
}

inline constexpr fix16_mat43_t fix16_mat43_t::from_double(
    // Row 0
    double m00, double m01, double m02,
    // Row 1
    double m10, double m11, double m12,
    // Row 2
    double m20, double m21, double m22,
    // Row 3
    double m30, double m31, double m32) {
    return fix16_mat43_t{
        // Row 0
        fix16_t::from_double(m00), fix16_t::from_double(m01), fix16_t::from_double(m02),
        // Row 1
        fix16_t::from_double(m10), fix16_t::from_double(m11), fix16_t::from_double(m12),
        // Row 2
        fix16_t::from_double(m20), fix16_t::from_double(m21), fix16_t::from_double(m22),
        // Row 3
        fix16_t::from_double(m30), fix16_t::from_double(m31), fix16_t::from_double(m32)};
}

inline void fix16_mat43_t::set_identity() { fix16_mat43_identity(this); }

inline void fix16_mat43_t::set_zero() { fix16_mat43_zero(this); }

inline void fix16_mat43_t::invert() { fix16_mat43_inplace_invert(this); }

inline void fix16_mat43_t::rotate_x(angle_t pitch) { fix16_mat43_x_rotate(this, pitch, this); }

inline void fix16_mat43_t::rotate_y(angle_t yaw) { fix16_mat43_y_rotate(this, yaw, this); }

inline void fix16_mat43_t::rotate_z(angle_t roll) { fix16_mat43_z_rotate(this, roll, this); }

inline size_t fix16_mat43_t::to_string(char* buffer, int32_t decimals) const {
    return fix16_mat43_str(this, buffer, decimals);
}

inline void fix16_mat43_t::create_rotx(angle_t pitch, fix16_mat43_t& result) {
    fix16_mat43_x_rotation_set(pitch, &result);
}

inline void fix16_mat43_t::create_roty(angle_t yaw, fix16_mat43_t& result) {
    fix16_mat43_y_rotation_set(yaw, &result);
}

inline void fix16_mat43_t::create_rotz(angle_t roll, fix16_mat43_t& result) {
    fix16_mat43_z_rotation_set(roll, &result);
}

inline void fix16_mat43_t::create_rot(const euler_t& angles, fix16_mat43_t& result) {
    fix16_mat43_rotation_set(angles.pitch, angles.yaw, angles.roll, &result);
}

inline fix16_vec3_t fix16_mat43_t::transform_vector(const fix16_mat43_t& m0, const fix16_vec3_t& v) {
    fix16_vec3_t result;

    fix16_mat43_vec3_mul(&m0, &v, &result);

    return result;
}

inline fix16_vec3_t fix16_mat43_t::transform_position(const fix16_mat43_t& m0, const fix16_vec3_t& v) {
    fix16_vec3_t result;

    fix16_mat43_pos3_mul(&m0, &v, &result);

    return result;
}
#endif /* __cplusplus */

/// @}

#endif /* !_JANUS_GAMEMATH_FIX16_MAT43_H_ */
