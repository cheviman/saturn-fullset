/**
 *    Name:         fix16_mat44.h
 *    Description:  gamemath's 4x4 matrix (#96): a projection, or any transform whose last row isn't 0 0 0 1. For the rest,
 *                  fix16_mat43_t holds the same in 12 numbers and multiplies in fewer cycles.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_GAMEMATH_FIX16_MAT44_H_
#define _JANUS_GAMEMATH_FIX16_MAT44_H_

/**
 * @file
 * @brief Declares the fixed-point 4x4 matrix: its products with a matrix, a vector and a point, and its transpose.
 */

#include <gamemath/fix16.h>
#include <gamemath/fix16/fix16_mat43.h>
#include <gamemath/fix16/fix16_vec3.h>
#include <gamemath/fix16/fix16_vec4.h>

/// @addtogroup MATH_FIX16_MATRIX
/// @defgroup MATH_FIX16_MAT44 4x4 matrix
/// @ingroup MATH_FIX16_MATRIX
/// @{

/// @brief A 4x4 matrix by rows, the same in C and in C++. It multiplies a column vector on its right: each component
/// of the result is a row's dot product with the vector, and the translation is the last column, each row's w.
typedef struct fix16_mat44 {
	/// @brief The four rows.
	fix16_vec4_t row[4];
} fix16_mat44_t;

__BEGIN_DECLS

/// @brief Sets a matrix to the identity.
///
/// @param[out] m0 The matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat44_t m;
/// fix16_mat44_identity(&m);
/// @endcode
extern void fix16_mat44_identity(fix16_mat44_t *m0);

/// @brief A rotation and translation as a 4x4 matrix: m0's rows, and 0 0 0 1 below them.
///
/// @param      m0     The 4x3 matrix.
/// @param[out] result The 4x4 matrix.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t view;
/// fix16_mat44_t m;
/// fix16_mat43_identity(&view);
/// fix16_mat44_mat43_from(&view, &m);
/// @endcode
extern void fix16_mat44_mat43_from(const fix16_mat43_t *m0, fix16_mat44_t *result);

/// @brief Turns a matrix's rows into its columns.
///
/// @param      m0     The matrix.
/// @param[out] result Its transpose; it may be m0.
///
/// ### Example
/// @code{.c}
/// fix16_mat44_t m;
/// fix16_mat44_identity(&m);
/// fix16_mat44_transpose(&m, &m);
/// @endcode
extern void fix16_mat44_transpose(const fix16_mat44_t *m0, fix16_mat44_t *result);

/// @brief Multiplies two matrices, m0 on the left: the result applied to a vector is m0 applied to what m1 gives.
///
/// @details Each element is the exact 64-bit sum of its four products, rounded down once. It wraps past fix16.
///
/// @param      m0     The left matrix.
/// @param      m1     The right matrix.
/// @param[out] result The product; it may be either.
///
/// ### Example
/// @code{.c}
/// fix16_mat44_t projection, view, both;
/// fix16_mat44_identity(&projection);
/// fix16_mat44_identity(&view);
/// fix16_mat44_mul(&projection, &view, &both);
/// @endcode
extern void fix16_mat44_mul(const fix16_mat44_t *m0, const fix16_mat44_t *m1, fix16_mat44_t *result);

/// @brief Multiplies a matrix by a 4-vector, each component an exact sum rounded down once.
///
/// @param      m0     The matrix.
/// @param      v      The vector.
/// @param[out] result The product; it may be v.
///
/// ### Example
/// @code{.c}
/// fix16_mat44_t m;
/// fix16_vec4_t v = FIX16_VEC4(1.0, 2.0, 3.0, 1.0);
/// fix16_mat44_identity(&m);
/// fix16_mat44_vec4_mul(&m, &v, &v);
/// @endcode
extern void fix16_mat44_vec4_mul(const fix16_mat44_t *m0, const fix16_vec4_t *v, fix16_vec4_t *result);

/// @brief Multiplies a matrix by a point: v with a w of 1.0. The result keeps its w, which a projection's division
/// takes.
///
/// @param      m0     The matrix.
/// @param      v      The point.
/// @param[out] result The product.
///
/// ### Example
/// @code{.c}
/// fix16_mat44_t m;
/// fix16_vec3_t point = FIX16_VEC3(1.0, 2.0, 3.0);
/// fix16_vec4_t out;
/// fix16_mat44_identity(&m);
/// fix16_mat44_pos3_mul(&m, &point, &out);
/// @endcode
extern void fix16_mat44_pos3_mul(const fix16_mat44_t *m0, const fix16_vec3_t *v, fix16_vec4_t *result);

__END_DECLS

/// @}

#endif /* !_JANUS_GAMEMATH_FIX16_MAT44_H_ */
