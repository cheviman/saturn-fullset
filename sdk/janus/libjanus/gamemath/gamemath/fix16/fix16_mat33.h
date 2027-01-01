/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes <abra185@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_FIX16_MAT33_H_
#define _JANUS_GAMEMATH_FIX16_MAT33_H_

/**
 * @file
 * @brief Fixed-point 3x3 matrix operations: row-major type, zero, identity, transpose, look-at, multiplication, axis
 * rotations and Euler rotation creation.
 */

#include <sys/cdefs.h>

#include <gamemath/angle.h>
#include <gamemath/fix16/fix16_vec3.h>

/// @addtogroup MATH_FIX16_MATRIX
/// @defgroup MATH_FIX16_MATRIX3X3 3x3
/// @ingroup MATH_FIX16_MATRIX
/// @{

/// @brief The number of columns in a 3x3 matrix.
#define FIX16_MAT33_COLUMNS (3)

/// @brief The number of rows in a 3x3 matrix.
#define FIX16_MAT33_ROWS    (3)

/// @brief The total number of fix16_t elements in a 3x3 matrix.
#define FIX16_MAT33_ARR_COUNT (FIX16_MAT33_COLUMNS * FIX16_MAT33_ROWS)

#if !defined(__cplusplus)
/// @brief A 3x3 matrix stored in row-major order.
typedef struct fix16_mat33 {
    /// @brief The matrix rows, indexed 0 to FIX16_MAT33_ROWS - 1.
    fix16_vec3_t row[FIX16_MAT33_ROWS];
} fix16_mat33_t;
#else
struct fix16_mat33_t {
    fix16_vec3_t row[FIX16_MAT33_ROWS];

    fix16_mat33_t()                     = default;
    fix16_mat33_t(fix16_mat33_t&&)      = default;
    fix16_mat33_t(const fix16_mat33_t&) = default;

    constexpr fix16_mat33_t(
        // Row 0
        fix16_t m00, fix16_t m01, fix16_t m02,
        // Row 1
        fix16_t m10, fix16_t m11, fix16_t m12,
        // Row 2
        fix16_t m20, fix16_t m21, fix16_t m22);

    constexpr fix16_mat33_t(const fix16_vec3_t& row0, const fix16_vec3_t& row1, const fix16_vec3_t& row2);

    fix16_mat33_t& operator=(const fix16_mat33_t& other) = default;
    fix16_mat33_t& operator=(fix16_mat33_t&& other)      = default;

    inline fix16_mat33_t operator*(const fix16_mat33_t& other) const;

    static inline constexpr fix16_mat33_t from_double(
        // Row 0
        double m00, double m01, double m02,
        // Row 1
        double m10, double m11, double m12,
        // Row 2
        double m20, double m21, double m22);

    inline void identity();

    inline void zero();

    inline void transpose();

    inline void invert();

    inline size_t to_string(char* buffer, int32_t decimals = 7) const;

    static inline void create_rotx(const fix16_mat33_t& m0, angle_t x, fix16_mat33_t& result);

    static inline void create_roty(const fix16_mat33_t& m0, angle_t y, fix16_mat33_t& result);

    static inline void create_rotz(const fix16_mat33_t& m0, angle_t z, fix16_mat33_t& result);

    static inline void create_rot(const euler_t& angles, fix16_mat33_t& result);

    static inline fix16_vec3_t transform_vector(const fix16_mat33_t& m0, const fix16_vec3_t& v);
};

static_assert(sizeof(fix16_mat33_t) == (sizeof(fix16_t) * FIX16_MAT33_ARR_COUNT));
#endif /* !__cplusplus */

__BEGIN_DECLS

/// @brief Sets every element of the matrix to zero.
///
/// @param m0 The matrix to zero.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t mat;
/// fix16_mat33_zero(&mat);
/// @endcode
extern void fix16_mat33_zero(fix16_mat33_t *m0);

/// @brief Sets the matrix to the identity matrix.
///
/// @param m0 The matrix to set.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t mat;
/// fix16_mat33_identity(&mat);
/// @endcode
extern void fix16_mat33_identity(fix16_mat33_t *m0);

/// @brief Copies all nine elements of m0 into result.
///
/// @param m0 The source matrix.
/// @param[out] result The destination matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t src, dst;
/// fix16_mat33_identity(&src);
/// fix16_mat33_dup(&src, &dst);
/// @endcode
extern void fix16_mat33_dup(const fix16_mat33_t *m0, fix16_mat33_t *result);

/// @brief Writes the transpose of m0 into result; result must not be m0.
///
/// @param m0 The source matrix.
/// @param[out] result The destination matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t src, dst;
/// fix16_mat33_identity(&src);
/// fix16_mat33_transpose(&src, &dst);
/// @endcode
extern void fix16_mat33_transpose(const fix16_mat33_t * __restrict m0,
  fix16_mat33_t * __restrict result);

/// @brief Transposes the matrix in place.
///
/// @param m0 The matrix to transpose.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t mat;
/// fix16_mat33_identity(&mat);
/// fix16_mat33_inplace_transpose(&mat);
/// @endcode
extern void fix16_mat33_inplace_transpose(fix16_mat33_t *m0);

/// @brief Builds a view matrix that looks from one position toward another with a given up direction.
///
/// @param from The eye position.
/// @param to The target position.
/// @param up The up direction.
/// @param[out] result The resulting view matrix.
///
/// ### Example
/// @code{.c}
/// fix16_vec3_t eye = FIX16_VEC3(1.0, 2.0, 3.0), target = FIX16_VEC3(0.0, 0.0, 0.0);
/// fix16_vec3_t up = FIX16_VEC3(0.0, 1.0, 0.0);
/// fix16_mat33_t view;
/// fix16_mat33_lookat(&eye, &target, &up, &view);
/// @endcode
extern void fix16_mat33_lookat(const fix16_vec3_t *from, const fix16_vec3_t *to,
  const fix16_vec3_t *up, fix16_mat33_t *result);

/// @brief Multiplies m0 by m1 and writes the product into result.
///
/// @param m0 The left operand.
/// @param m1 The right operand.
/// @param[out] result The product matrix. It may be m0 or m1 (#927); as m1 it costs a copy of it.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t a, b, c;
/// fix16_mat33_identity(&a);
/// fix16_mat33_identity(&b);
/// fix16_mat33_mul(&a, &b, &c);
/// @endcode
extern void fix16_mat33_mul(const fix16_mat33_t *m0, const fix16_mat33_t *m1,
  fix16_mat33_t *result);

/// @brief Transforms vector v by matrix m0.
///
/// @param m0 The matrix.
/// @param v The vector to transform.
/// @param[out] result The transformed vector. It may be v (#927).
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t mat;
/// fix16_mat33_identity(&mat);
/// fix16_vec3_t v = FIX16_VEC3(1.0, 2.0, 3.0), out;
/// fix16_mat33_vec3_mul(&mat, &v, &out);
/// @endcode
extern void fix16_mat33_vec3_mul(const fix16_mat33_t *m0, const fix16_vec3_t *v,
  fix16_vec3_t *result);

/// @brief The vector v, as a row, times matrix m0: one row of fix16_mat33_mul's product, to the bit, in a third of its
/// time (#698). A direction v turned back by a rotation m0, so it can be compared with what m0 has yet to turn.
///
/// @param v The row.
/// @param m0 The matrix.
/// @param[out] result The row of the product. It may be v.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t mat;
/// fix16_mat33_identity(&mat);
/// fix16_vec3_t v = FIX16_VEC3(1.0, 2.0, 3.0), out;
/// fix16_vec3_mat33_mul(&v, &mat, &out);
/// @endcode
extern void fix16_vec3_mat33_mul(const fix16_vec3_t *v, const fix16_mat33_t *m0,
  fix16_vec3_t *result);

/// @brief m0 turned about X by an angle: fix16_mat33_x_sincos_rotate with fix16_sincos's sine and cosine of the angle
/// (gamemath's table of 1024 steps a turn, the angle's top 10 bits); for a slow turn take fix16_sincos_fine (#1272)
/// or fix16_sincos_trunc (#576); a program with another sine, or its own, calls the entry with it (#590).
///
/// @param      m0     The matrix.
/// @param      angle  The angle, 65536 a turn.
/// @param[out] result As fix16_mat33_x_sincos_rotate writes it.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t m0, result;
/// fix16_mat33_identity(&m0);
/// fix16_mat33_x_rotate(&m0, DEG2ANGLE(90.0), &result);
/// @endcode
extern void fix16_mat33_x_rotate(const fix16_mat33_t *m0, angle_t angle,
  fix16_mat33_t *result);

/// @brief m0 turned about X by the caller's sine and cosine (#590): m0 times the matrix whose rows are
/// (1, 0, 0), (0, c, -s) and (0, s, c).
///
/// @details For each row of m0, with s and c the sine and cosine:
/// y' = fix16_mul(y, c) + fix16_mul(z, s) and z' = fix16_mul(z, c) - fix16_mul(y, s).
/// fix16_mul is dmuls.l's exact 64-bit product of which bits 16 to 47 are kept: the product over 65536 rounded
/// down, its low 32 bits. A sum or difference of two is kept modulo 2^32.
/// Any two words are taken as the sine and cosine: a pair whose squares don't sum to 1.0 scales as it turns.
///
/// All nine words of result are written: the y and z columns turned, the x column m0's own, which the turn keeps
/// (#685). result is m0 times the rotation whether it is m0 itself or another matrix.
///
/// @param      m0        The matrix.
/// @param      sin_value The sine, 16.16.
/// @param      cos_value The cosine, 16.16.
/// @param[out] result    The matrix turned. It may be m0: the six words the turn changes are read before any is
///                       written, and the kept column is copied from m0 only when result is another matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t m0, result;
/// fix16_t sin_value, cos_value;
/// fix16_mat33_identity(&m0);
/// fix16_sincos(DEG2ANGLE(30.0), &sin_value, &cos_value); // or the program's own table
/// fix16_mat33_x_sincos_rotate(&m0, sin_value, cos_value, &result);
/// @endcode
extern void fix16_mat33_x_sincos_rotate(const fix16_mat33_t *m0,
  fix16_t sin_value, fix16_t cos_value, fix16_mat33_t *result);

/// @brief m0 turned about Y by an angle: fix16_mat33_y_sincos_rotate with fix16_sincos's sine and cosine of the angle
/// (gamemath's table of 1024 steps a turn, the angle's top 10 bits); for a slow turn take fix16_sincos_fine (#1272)
/// or fix16_sincos_trunc (#576); a program with another sine, or its own, calls the entry with it (#590).
///
/// @param      m0     The matrix.
/// @param      angle  The angle, 65536 a turn.
/// @param[out] result As fix16_mat33_y_sincos_rotate writes it.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t m0, result;
/// fix16_mat33_identity(&m0);
/// fix16_mat33_y_rotate(&m0, DEG2ANGLE(90.0), &result);
/// @endcode
extern void fix16_mat33_y_rotate(const fix16_mat33_t *m0, angle_t angle,
  fix16_mat33_t *result);

/// @brief m0 turned about Y by the caller's sine and cosine (#590): m0 times the matrix whose rows are
/// (c, 0, s), (0, 1, 0) and (-s, 0, c).
///
/// @details For each row of m0, with s and c the sine and cosine:
/// x' = fix16_mul(x, c) - fix16_mul(z, s) and z' = fix16_mul(x, s) + fix16_mul(z, c).
/// fix16_mul is dmuls.l's exact 64-bit product of which bits 16 to 47 are kept: the product over 65536 rounded
/// down, its low 32 bits. A sum or difference of two is kept modulo 2^32.
/// Any two words are taken as the sine and cosine: a pair whose squares don't sum to 1.0 scales as it turns.
///
/// All nine words of result are written: the x and z columns turned, the y column m0's own, which the turn keeps
/// (#685). result is m0 times the rotation whether it is m0 itself or another matrix.
///
/// @param      m0        The matrix.
/// @param      sin_value The sine, 16.16.
/// @param      cos_value The cosine, 16.16.
/// @param[out] result    The matrix turned. It may be m0: the six words the turn changes are read before any is
///                       written, and the kept column is copied from m0 only when result is another matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t m0, result;
/// fix16_t sin_value, cos_value;
/// fix16_mat33_identity(&m0);
/// fix16_sincos(DEG2ANGLE(45.0), &sin_value, &cos_value);
/// fix16_mat33_y_sincos_rotate(&m0, sin_value, cos_value, &result);
/// @endcode
extern void fix16_mat33_y_sincos_rotate(const fix16_mat33_t *m0,
  fix16_t sin_value, fix16_t cos_value, fix16_mat33_t *result);

/// @brief m0 turned about Z by an angle: fix16_mat33_z_sincos_rotate with fix16_sincos's sine and cosine of the angle
/// (gamemath's table of 1024 steps a turn, the angle's top 10 bits); for a slow turn take fix16_sincos_fine (#1272)
/// or fix16_sincos_trunc (#576); a program with another sine, or its own, calls the entry with it (#590).
///
/// @param      m0     The matrix.
/// @param      angle  The angle, 65536 a turn.
/// @param[out] result As fix16_mat33_z_sincos_rotate writes it.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t m0, result;
/// fix16_mat33_identity(&m0);
/// fix16_mat33_z_rotate(&m0, DEG2ANGLE(90.0), &result);
/// @endcode
extern void fix16_mat33_z_rotate(const fix16_mat33_t *m0, angle_t angle,
  fix16_mat33_t *result);

/// @brief m0 turned about Z by the caller's sine and cosine (#590): m0 times the matrix whose rows are
/// (c, -s, 0), (s, c, 0) and (0, 0, 1).
///
/// @details For each row of m0, with s and c the sine and cosine:
/// x' = fix16_mul(x, c) + fix16_mul(y, s) and y' = fix16_mul(y, c) - fix16_mul(x, s).
/// fix16_mul is dmuls.l's exact 64-bit product of which bits 16 to 47 are kept: the product over 65536 rounded
/// down, its low 32 bits. A sum or difference of two is kept modulo 2^32.
/// Any two words are taken as the sine and cosine: a pair whose squares don't sum to 1.0 scales as it turns.
///
/// All nine words of result are written: the x and y columns turned, the z column m0's own, which the turn keeps
/// (#685). result is m0 times the rotation whether it is m0 itself or another matrix.
///
/// @param      m0        The matrix.
/// @param      sin_value The sine, 16.16.
/// @param      cos_value The cosine, 16.16.
/// @param[out] result    The matrix turned. It may be m0: the six words the turn changes are read before any is
///                       written, and the kept column is copied from m0 only when result is another matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t m0, result;
/// fix16_t sin_value, cos_value;
/// fix16_mat33_identity(&m0);
/// fix16_sincos(DEG2ANGLE(45.0), &sin_value, &cos_value);
/// fix16_mat33_z_sincos_rotate(&m0, sin_value, cos_value, &result);
/// @endcode
extern void fix16_mat33_z_sincos_rotate(const fix16_mat33_t *m0,
  fix16_t sin_value, fix16_t cos_value, fix16_mat33_t *result);

/// @brief The matrix of a turn about X by an angle: fix16_mat33_x_rotation_sincos_create with fix16_sincos's sine and
/// cosine of the angle (gamemath's table of 1024 steps a turn, the angle's top 10 bits); for a slow turn take
/// fix16_sincos_fine (#1272) or fix16_sincos_trunc (#576); a sine of the program's own goes to the entry (#590).
///
/// @param      rx     The angle, 65536 a turn.
/// @param[out] result The matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t rotation;
/// fix16_mat33_x_rotation_create(DEG2ANGLE(90.0), &rotation);
/// @endcode
extern void fix16_mat33_x_rotation_create(angle_t rx, fix16_mat33_t *result);

/// @brief The matrix of a turn about X by the caller's sine and cosine (#590): its rows are
/// (1, 0, 0), (0, c, s) and (0, -s, c), s and c the sine and cosine as they are, -s their negative modulo 2^32.
///
/// @param      sin_value The sine, 16.16.
/// @param      cos_value The cosine, 16.16.
/// @param[out] result    The matrix, all nine words.
///
/// ### Example
/// @code{.c}
/// fix16_t sin_value, cos_value;
/// fix16_sincos(DEG2ANGLE(45), &sin_value, &cos_value); // one sine and cosine for many matrices
/// fix16_mat33_t turn;
/// fix16_mat33_x_rotation_sincos_create(sin_value, cos_value, &turn);
/// @endcode
extern void fix16_mat33_x_rotation_sincos_create(fix16_t sin_value,
  fix16_t cos_value, fix16_mat33_t *result);

/// @brief The matrix of a turn about Y by an angle: fix16_mat33_y_rotation_sincos_create with fix16_sincos's sine and
/// cosine of the angle (gamemath's table of 1024 steps a turn, the angle's top 10 bits); for a slow turn take
/// fix16_sincos_fine (#1272) or fix16_sincos_trunc (#576); a sine of the program's own goes to the entry (#590).
///
/// @param      ry     The angle, 65536 a turn.
/// @param[out] result The matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t rotation;
/// fix16_mat33_y_rotation_create(DEG2ANGLE(90.0), &rotation);
/// @endcode
extern void fix16_mat33_y_rotation_create(angle_t ry, fix16_mat33_t *result);

/// @brief The matrix of a turn about Y by the caller's sine and cosine (#590): its rows are
/// (c, 0, -s), (0, 1, 0) and (s, 0, c), s and c the sine and cosine as they are, -s their negative modulo 2^32.
///
/// @param      sin_value The sine, 16.16.
/// @param      cos_value The cosine, 16.16.
/// @param[out] result    The matrix, all nine words.
///
/// ### Example
/// @code{.c}
/// fix16_t sin_value, cos_value;
/// fix16_sincos(DEG2ANGLE(90.0), &sin_value, &cos_value);
/// fix16_mat33_t rotation;
/// fix16_mat33_y_rotation_sincos_create(sin_value, cos_value, &rotation);
/// @endcode
extern void fix16_mat33_y_rotation_sincos_create(fix16_t sin_value,
  fix16_t cos_value, fix16_mat33_t *result);

/// @brief The matrix of a turn about Z by an angle: fix16_mat33_z_rotation_sincos_create with fix16_sincos's sine and
/// cosine of the angle (gamemath's table of 1024 steps a turn, the angle's top 10 bits); for a slow turn take
/// fix16_sincos_fine (#1272) or fix16_sincos_trunc (#576); a sine of the program's own goes to the entry (#590).
///
/// @param      rz     The angle, 65536 a turn.
/// @param[out] result The matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t rotation;
/// fix16_mat33_z_rotation_create(DEG2ANGLE(180.0), &rotation);
/// @endcode
extern void fix16_mat33_z_rotation_create(angle_t rz, fix16_mat33_t *result);

/// @brief The matrix of a turn about Z by the caller's sine and cosine (#590): its rows are
/// (c, s, 0), (-s, c, 0) and (0, 0, 1), s and c the sine and cosine as they are, -s their negative modulo 2^32.
///
/// @param      sin_value The sine, 16.16.
/// @param      cos_value The cosine, 16.16.
/// @param[out] result    The matrix, all nine words.
///
/// ### Example
/// @code{.c}
/// fix16_t sin_value, cos_value;
/// fix16_sincos(DEG2ANGLE(45), &sin_value, &cos_value); // one sine and cosine for many matrices
/// fix16_mat33_t turn;
/// fix16_mat33_z_rotation_sincos_create(sin_value, cos_value, &turn);
/// @endcode
extern void fix16_mat33_z_rotation_sincos_create(fix16_t sin_value,
  fix16_t cos_value, fix16_mat33_t *result);

/// @brief The matrix of turns about X, Y and Z by three angles: fix16_mat33_rotation_sincos_create with
/// fix16_sincos's sine and cosine of the angle (gamemath's
/// table of 1024 steps a turn, the angle's top 10 bits); for a slow turn take fix16_sincos_fine (#1272) or
/// fix16_sincos_trunc (#576); a program with another sine, or its own, calls the entry with it (#590).
///
/// @param      rx     The angle about X, 65536 a turn.
/// @param      ry     The angle about Y.
/// @param      rz     The angle about Z.
/// @param[out] result The matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t rotation;
/// fix16_mat33_rotation_create(DEG2ANGLE(90.0), DEG2ANGLE(180.0), DEG2ANGLE(270.0), &rotation);
/// @endcode
extern void fix16_mat33_rotation_create(angle_t rx, angle_t ry, angle_t rz,
  fix16_mat33_t *result);

/// @brief The matrix of turns about X, Y and Z by the caller's sines and cosines (#590): (X Y) Z.
///
/// @details X, Y and Z are fix16_mat33_x/_y/_z_rotation_sincos_create's matrices of each pair, and each product
/// is fix16_mat33_mul's: every word the dot of a row and a column, three mac.l, the exact products summed modulo
/// 2^64 (SR's S bit clear, no saturation) of which bits 16 to 47 are kept, the sum over 65536 rounded down.
/// Any two words are taken as the sine and cosine: a pair whose squares don't sum to 1.0 scales as it turns.
///
/// @param      sin_x  The sine about X, 16.16.
/// @param      cos_x  The cosine about X.
/// @param      sin_y  The sine about Y.
/// @param      cos_y  The cosine about Y.
/// @param      sin_z  The sine about Z.
/// @param      cos_z  The cosine about Z.
/// @param[out] result The matrix, all nine words.
///
/// ### Example
/// @code{.c}
/// fix16_t sx, cx, sy, cy, sz, cz;
/// fix16_sincos(DEG2ANGLE(30.0), &sx, &cx);
/// fix16_sincos(DEG2ANGLE(45.0), &sy, &cy);
/// fix16_sincos(DEG2ANGLE(60.0), &sz, &cz);
/// fix16_mat33_t rotation;
/// fix16_mat33_rotation_sincos_create(sx, cx, sy, cy, sz, cz, &rotation);
/// @endcode
extern void fix16_mat33_rotation_sincos_create(fix16_t sin_x, fix16_t cos_x,
  fix16_t sin_y, fix16_t cos_y, fix16_t sin_z, fix16_t cos_z,
  fix16_mat33_t *result);

/// @brief Writes a 3x3 matrix as three rows of text, each row enclosed in vertical bars and separated by a newline.
///
/// @param m0 The matrix to format.
/// @param[out] buffer The character buffer to write the string into; must hold at least the returned length plus one
/// for the NUL terminator.
/// @param decimals The number of fractional digits to show in each fixed-point component.
///
/// @return The string length, not counting the `NUL` character.
///
/// ### Example
/// @code{.c}
/// fix16_mat33_t mat;
/// fix16_mat33_identity(&mat);
/// char buf[128];
/// fix16_mat33_str(&mat, buf, 4);
/// @endcode
extern size_t fix16_mat33_str(const fix16_mat33_t *m0, char *buffer,
  int32_t decimals);

__END_DECLS

#ifdef __cplusplus
constexpr fix16_mat33_t::fix16_mat33_t(
    // Row 0
    fix16_t m00, fix16_t m01, fix16_t m02,
    // Row 1
    fix16_t m10, fix16_t m11, fix16_t m12,
    // Row 2
    fix16_t m20, fix16_t m21, fix16_t m22)
    // #339: braces, not row({...}). An array member initialized from a parenthesized braced list is ill-formed in
    // C++17 (GCC took it, warning "list-initializer for non-class type must not be parenthesized"), and C++20's
    // aggregate initialization from parentheses (P0960) reads it as one element: the whole list went to row[0]
    // and the build stopped ("could not convert ... to 'fix16_vec3_t'").
    : row{// Row 0
          {m00, m01, m02},
          // Row 1
          {m10, m11, m12},
          // Row 2
          {m20, m21, m22}} {}

// #354: declared since libyaul and defined nowhere, so a program that called it compiled and then failed to link.
// Each row is copied into its place, row0 to row[0], as the nine-value constructor puts its rows.
constexpr fix16_mat33_t::fix16_mat33_t(const fix16_vec3_t& row0, const fix16_vec3_t& row1, const fix16_vec3_t& row2)
    : row{row0, row1, row2} {}

inline fix16_mat33_t fix16_mat33_t::operator*(const fix16_mat33_t& other) const {
    fix16_mat33_t result;
    fix16_mat33_mul(this, &other, &result);

    return result;
}

inline constexpr fix16_mat33_t fix16_mat33_t::from_double(
    // Row 0
    double m00, double m01, double m02,
    // Row 1
    double m10, double m11, double m12,
    // Row 2
    double m20, double m21, double m22) {
    return fix16_mat33_t{
        // Row 0
        fix16_t::from_double(m00), fix16_t::from_double(m01), fix16_t::from_double(m02),
        // Row 1
        fix16_t::from_double(m10), fix16_t::from_double(m11), fix16_t::from_double(m12),
        // Row 2
        fix16_t::from_double(m20), fix16_t::from_double(m21), fix16_t::from_double(m22)};
}

inline void fix16_mat33_t::identity() { fix16_mat33_identity(this); }

inline void fix16_mat33_t::zero() { fix16_mat33_zero(this); }

inline void fix16_mat33_t::transpose() { fix16_mat33_inplace_transpose(this); }

inline void fix16_mat33_t::invert() { transpose(); }

inline size_t fix16_mat33_t::to_string(char* buffer, int32_t decimals) const {
    return fix16_mat33_str(this, buffer, decimals);
}

inline void fix16_mat33_t::create_rotx(const fix16_mat33_t& m0, angle_t x, fix16_mat33_t& result) {
    fix16_mat33_x_rotate(&m0, x, &result);
}

inline void fix16_mat33_t::create_roty(const fix16_mat33_t& m0, angle_t y, fix16_mat33_t& result) {
    fix16_mat33_y_rotate(&m0, y, &result);
}

inline void fix16_mat33_t::create_rotz(const fix16_mat33_t& m0, angle_t z, fix16_mat33_t& result) {
    fix16_mat33_z_rotate(&m0, z, &result);
}

inline void fix16_mat33_t::create_rot(const euler_t& angles, fix16_mat33_t& result) {
    fix16_mat33_rotation_create(angles.pitch, angles.yaw, angles.roll, &result);
}

inline fix16_vec3_t fix16_mat33_t::transform_vector(const fix16_mat33_t& m0, const fix16_vec3_t& v) {
    fix16_vec3_t result;

    fix16_mat33_vec3_mul(&m0, &v, &result);

    return result;
}
#endif /* __cplusplus */

/// @}

#endif /* !_JANUS_GAMEMATH_FIX16_MAT33_H_ */
