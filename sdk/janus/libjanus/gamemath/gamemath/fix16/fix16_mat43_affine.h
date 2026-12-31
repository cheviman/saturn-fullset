/**
 *    Name:         fix16_mat43_affine.h
 *    Description:  A fix16_mat43_t's words by rows or by columns, a turn about any axis by a sine and cosine, the
 *                  inverse of any matrix by its cofactors or by elimination, and a look-at from a point to a point
 *                  turned about the view (#585, #1254)
 *    Version:      0.2.0
 *    Created:      09-12-2026
 *    Modified:     31-12-2026 (0.2.0: fix16_mat43_elimination_invert, #1254);
 *                  18-12-2026 (0.1.2: an example for every function, #44);
 *                  13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A fix16_mat43_t takes a point p to rotation p + translation, p a column (fix16_mat43_stack.h). The in-place
 *    transforms here go before the matrix, as fix16_mat43_stack.h's do: m becomes m x T.
 *
 *    The rounding, step by step (each function says which steps it takes):
 *
 *    - A sum of products is one sum of the exact 64-bit products, floored by 2^16, its low 32 bits kept
 *      (fix16_mat43_stack.h's rule: mac.l's sum, SH7604 Hardware Manual Table 2.13 p.36). A difference is the same
 *      sum with the second product subtracted. FIX16_MAT43_SUM_PRODUCTS_16_16 instead floors each product by 2^16
 *      on its own (fix16_mul: dmuls.l and xtrct) and adds or subtracts the 32-bit words: up to one step less than
 *      the exact sum's floor for each product after the first. It is the arithmetic of a program written with
 *      fix16_mul alone.
 *    - A lone product is the exact 64-bit product floored by 2^16 (fix16_mul).
 *    - A quotient a / b is fix16_div: (a << 16) / b by the division unit, signed (Section 10.3.1, p.292), the
 *      quotient truncated toward zero, so its remainder has the dividend's sign, as 10.3.3 (p.293) has it for two
 *      negatives. A quotient outside signed 32 bits overflows to H'7FFFFFFF when positive and H'80000000 when
 *      negative (10.3.3, p.293, with DVCR's OVFIE at 0, as Janus leaves it). //? The console's quotients of negative
 *      operands are sdk/tests/sh2_divu's (#519, on #439's list); the native truncates (emu sh2.cpp, divide64).
 *    - fix16_mat43_elimination_invert's quotients q(n, d) are the division unit's of a 64-bit n (10.3.2, p.292):
 *      truncated toward zero, and overflowing as above, a divisor of 0 among the overflows.
 *    - A root is uint64_sqrt: floor(sqrt) of the exact 64-bit sum of the squares.
 *    - A value negated is negated as a 32-bit word: -32768.0 (H'80000000) stays itself. A word sum wraps modulo
 *      2^32. Neither saturates.
 */

/**
 * @file
 * @brief A fix16_mat43_t's words by rows or by columns, a turn about any axis by a sine and cosine, the inverse of any
 * matrix by its cofactors or by elimination, and a look-at from a point to a point turned about the view (#585, #1254).
 */

#ifndef _JANUS_GAMEMATH_FIX16_MAT43_AFFINE_H_
#define _JANUS_GAMEMATH_FIX16_MAT43_AFFINE_H_

#include <stdbool.h>
#include <stdint.h>

#include <gamemath/fix16/fix16_mat43.h>

__BEGIN_DECLS

/// @brief How many words a matrix's layout holds: nine of the rotation, then three of the translation.
#define FIX16_MAT43_LAYOUT_WORDS	(12)
/// @brief The translation's x word in a layout; y and z follow it.
#define FIX16_MAT43_LAYOUT_T_WORD	(9)

/// @brief Where a matrix's nine rotation words are, in an array of @ref FIX16_MAT43_LAYOUT_WORDS (words 9 to 11 are
/// the translation's x, y and z in both).
typedef enum fix16_mat43_layout {
	/// @brief Word 3i + j is the rotation's row i, component j: fix16_mat43_t's own order. A point is a column:
	/// p' = R p + t.
	FIX16_MAT43_LAYOUT_ROWS = 0,
	/// @brief Word 3i + j is the rotation's row j, component i: each group of three words is a column of the
	/// rotation, so the nine words are the transpose. It is the same transform for a point taken as a row:
	/// p' = p W + t, W the nine words as three rows.
	FIX16_MAT43_LAYOUT_COLUMNS = 1
} fix16_mat43_layout_t;

/// @brief How the sums of products of fix16_mat43_inplace_axis_sincos_rotate and fix16_mat43_cofactor_invert are
/// rounded (the header's first rule).
typedef enum fix16_mat43_sum_rule {
	/// @brief One exact 64-bit sum, floored by 2^16 once: the default.
	FIX16_MAT43_SUM_EXACT = 0,
	/// @brief Each product floored by 2^16 on its own (fix16_mul), the words then added or subtracted.
	FIX16_MAT43_SUM_PRODUCTS_16_16 = 1
} fix16_mat43_sum_rule_t;

/// @brief @p result becomes the matrix whose @ref FIX16_MAT43_LAYOUT_WORDS words are @p words in @p layout. The
/// words are copied, none changed.
///
/// @param result The matrix to load; its words are set from @p words, none changed.
/// @param words The words to copy from, in @p layout.
/// @param layout The layout of @p words.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t model;
/// fix16_t words[FIX16_MAT43_LAYOUT_WORDS] = {
/// 	FIX16(1.0), FIX16(0.0), FIX16(0.0),
/// 	FIX16(0.0), FIX16(1.0), FIX16(0.0),
/// 	FIX16(0.0), FIX16(0.0), FIX16(1.0),
/// 	FIX16(0.0), FIX16(2.0), FIX16(0.0)
/// };
/// fix16_mat43_words_load(&model, words, FIX16_MAT43_LAYOUT_ROWS);
/// @endcode
extern void fix16_mat43_words_load(fix16_mat43_t *result, const fix16_t *words, fix16_mat43_layout_t layout);

/// @brief @p words becomes @p m0's @ref FIX16_MAT43_LAYOUT_WORDS words in @p layout, copied.
///
/// @param m0 The matrix to store.
/// @param words The words to copy into, in @p layout.
/// @param layout The layout of @p words.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t model;
/// fix16_mat43_identity(&model);
/// fix16_t words[FIX16_MAT43_LAYOUT_WORDS];
/// fix16_mat43_words_store(&model, words, FIX16_MAT43_LAYOUT_COLUMNS);
/// @endcode
extern void fix16_mat43_words_store(const fix16_mat43_t *m0, fix16_t *words, fix16_mat43_layout_t layout);

/// @brief @p m0 becomes @p m0 x T, T the turn about @p axis whose sine and cosine are @p sin_value and
/// @p cos_value (Rodrigues' rotation, the axis taken as it is given): T = c I + t (a a^T) + s [a]x, t = 1.0 - c.
///
/// @details Its elements, with a = (x, y, z):
///
///     c + t xx      t xy - s z    t xz + s y
///     t xy + s z    c + t yy      t yz - s x
///     t xz - s y    t yz + s x    c + t zz
///
/// The axis's products xx, yy, zz, xy, xz and yz are each one lone product (fix16_mul), rounded before they enter
/// the element; t is 1.0 - c as a word. On the diagonal t times the product is a lone product, and c is added as a
/// word. Off the diagonal the two products are one sum under @p rule. T's translation is 0, and m0 x T is
/// fix16_mat43_inplace_mul's. A unit axis gives a rotation; a longer one scales it by the length squared along the
/// axis, which is the formula's, not corrected. Every word wraps, as the header says: a component past 181.0 squares
/// past fix16 (181.02^2 is 32768).
///
/// @param m0        The matrix.
/// @param axis      The axis.
/// @param sin_value The turn's sine.
/// @param cos_value The turn's cosine.
/// @param rule      How the off-diagonal sums are rounded.
///
/// ### Example
/// @code{.c}
/// const fix16_vec3_t axis = FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0); // +y, a unit vector
/// fix16_t sin_value, cos_value;
/// fix16_sincos(DEG2ANGLE(90), &sin_value, &cos_value);
/// fix16_mat43_t model;
/// fix16_mat43_identity(&model);
/// fix16_mat43_inplace_axis_sincos_rotate(&model, &axis, sin_value, cos_value, FIX16_MAT43_SUM_EXACT);
/// @endcode
extern void fix16_mat43_inplace_axis_sincos_rotate(fix16_mat43_t *m0, const fix16_vec3_t *axis, fix16_t sin_value,
    fix16_t cos_value, fix16_mat43_sum_rule_t rule);

/// @brief @p result becomes the inverse of @p m0 as a transform: its rotation the inverse of m0's, by the
/// cofactors over the determinant, its translation -(that inverse x m0's translation). Unlike fix16_mat43_invert,
/// which transposes, it takes any rotation part whose determinant isn't 0: a scale, a shear.
///
/// @details With g the rotation's elements (g[i][j] row i, component j):
///
/// - each minor M[i][j], the 2 x 2 determinant left without row i and column j, is its two products' difference
///   under @p rule, the product of the elements on its main diagonal first;
/// - the determinant is g[0][0] M[0][0] - g[1][0] M[1][0] + g[2][0] M[2][0] (along the first column) under
///   @p rule: one exact sum floored, or each of the three products floored and the words added;
/// - each cofactor C[i][j] is M[i][j], negated as a word where i + j is odd;
/// - the inverse's element [i][j] is the quotient C[j][i] / determinant (fix16_div: truncated toward zero, a
///   quotient outside signed 32 bits overflowing as the division unit does);
/// - the translation's component j is the sum of row j of the inverse times -t under @p rule, t m0's translation:
///   with FIX16_MAT43_SUM_EXACT the exact 64-bit sum with t, negated, then floored, so floor(-S / 2^16) for that
///   sum S; with FIX16_MAT43_SUM_PRODUCTS_16_16 each product of the row and -t (t negated as a word) floored and
///   the words added.
///
/// @param m0     The matrix.
/// @param result The inverse; it may be @p m0.
/// @param rule   How the sums are rounded.
///
/// @returns false, and @p result unchanged, when the determinant is 0.
///
/// ### Example
/// @code{.c}
/// extern const fix16_mat43_t model; // the program's matrix
/// fix16_mat43_t inverse;
/// if (fix16_mat43_cofactor_invert(&model, &inverse, FIX16_MAT43_SUM_EXACT)) {
/// 	// inverse is model's inverse
/// }
/// @endcode
extern bool fix16_mat43_cofactor_invert(const fix16_mat43_t *m0, fix16_mat43_t *result,
    fix16_mat43_sum_rule_t rule);

/// @brief What fix16_mat43_elimination_invert's steps were: for a caller that carries another vector through them.
typedef struct fix16_mat43_elimination {
	/// @brief The component (0 x, 1 y, 2 z) step k took as its pivot's.
	uint32_t axis[3];
	/// @brief The rotation's column k as step k found it; its pivot is its component axis[k].
	fix16_vec3_t column[3];
} fix16_mat43_elimination_t;

/// @brief @p result becomes the inverse of @p m0 as a transform, by Gauss-Jordan elimination with the pivot chosen:
/// a second way beside fix16_mat43_cofactor_invert that works out no determinant, so it takes the matrices whose
/// determinant doesn't fit fix16.
///
/// @details Which to take, by their error against exact arithmetic (#1254, errors in steps of 2^-16): for turns
/// without a scale the cofactors are as good or half a step better and cost fewer divisions (9 against 36). For a
/// scale under 1/8 the determinant has few bits or none (all of 2995 scales from 1/256 to 1/64 refused), and for one
/// past 32 it doesn't fit (a median error of 11149 steps on general matrices of elements up to 64, where elimination's
/// is 1.2): there this one is the one that answers.
///
/// With q(n, d) the division unit's quotient of a 64-bit n by d (truncated toward zero; past signed 32 bits, and for
/// d = 0, H'7FFFFFFF when the signs agree, 0 counting as positive, else H'80000000: SH7604 Hardware Manual 10.3.3),
/// the matrix is taken as four rows of three words a, a[k] = the rotation's column k (k = 0, 1, 2) and a[3] = the
/// translation. Step k (0, 1, 2) takes row k and one component c:
///
/// - c is, of the components no earlier step took, the one where a[k][c] has the largest magnitude; of equals, the
///   first in the order they stand in, which starts as 0, 1, 2, and the one taken changes places with the one in
///   place k;
/// - with p = a[k][c] and every right side the values before the step, for each row i other than k (the translation
///   among them) and each component j other than c: a[k][c] = q(2^32, p); a[k][j] = q(a[k][j] 2^16, p);
///   a[i][c] = -q(a[i][c] 2^16, p); a[i][j] = a[i][j] - q(a[i][c] a[k][j], p), the product whole in 64 bits.
///
/// Then, c0, c1 and c2 being the components the steps took, the inverse's rotation column ck has a[k][cm] as its
/// component m, and its translation's component m is a[3][cm]. Sums, differences and negations are words (modulo
/// 2^32). The pivot keeps every row's quotient at most 1.0 in size.
///
/// It divides 36 times on the calling CPU's division unit, which is the program's, not an interrupt handler's
/// (cpu/divu.h, #765).
///
/// @param m0          The matrix.
/// @param result      The inverse; it may be @p m0.
/// @param elimination The steps, or NULL.
///
/// @returns false when a step's pivot is 0: @p m0 has no inverse to this arithmetic. @p result and @p elimination are
/// written all the same, with what the divisions by 0 leave, and @p result is then no inverse (unlike
/// fix16_mat43_cofactor_invert, which leaves it unchanged).
///
/// ### Example
/// @code{.c}
/// extern const fix16_mat43_t model; // the program's matrix, scaled by 64
/// fix16_mat43_t inverse;
/// if (fix16_mat43_elimination_invert(&model, &inverse, NULL)) {
/// 	// inverse is model's inverse
/// }
/// @endcode
extern bool fix16_mat43_elimination_invert(const fix16_mat43_t *m0, fix16_mat43_t *result,
    fix16_mat43_elimination_t *elimination);

/// @brief @p m0 becomes @p m0 x V x (move by -@p from): V the view from @p from towards @p to, turned about its
/// direction by the turn whose sine and cosine are @p sin_value and @p cos_value.
///
/// @details With d = to - from (each component a word difference), H = uint64_sqrt(dx dx + dz dz) and
/// L = uint64_sqrt(dx dx + dy dy + dz dz), the roots of the exact 64-bit sums of the squares, and the quotients
/// cy = dz / H, sy = dx / H, cp = H / L and sp = dy / L (fix16_div, truncated toward zero), V's rows are its axes:
///
///     x: (cy, 0, -sy)
///     y: (-sy sp, cp, -cy sp)
///     z: (sy cp, sp, cy cp)
///
/// each product a lone one (fix16_mul), -sy and -cy negated as words before it. z is the direction, y is up as far
/// as the direction leaves it, x is y x z. The turn then takes x to x c - y s and y to x s + y c, each component one
/// exact sum floored (a difference for the first); z stays. V's translation is 0. m0 x V is
/// fix16_mat43_inplace_mul's and the move fix16_mat43_inplace_translate's, by -from negated as words.
///
/// @param m0        The matrix.
/// @param from      Where the view is from.
/// @param to        What it looks at.
/// @param sin_value The turn's sine.
/// @param cos_value The turn's cosine.
///
/// @returns false, and @p m0 unchanged, when the direction has no x or z part (H = 0: straight up or down, or @p to
/// at @p from, where a view has no yaw), or when L is 32768.0 or more (2^31 and up), which the division unit can't
/// take as a signed divisor.
///
/// ### Example
/// @code{.c}
/// const fix16_vec3_t from = FIX16_VEC3_INITIALIZER(0.0, 0.0, -10.0);
/// const fix16_vec3_t to = FIX16_VEC3_INITIALIZER(0.0, 0.0, 0.0);
/// fix16_mat43_t view;
/// fix16_t sin_value, cos_value;
/// fix16_sincos(DEG2ANGLE(30), &sin_value, &cos_value); // the camera's roll
/// if (!fix16_mat43_inplace_lookat_sincos(&view, &from, &to, sin_value, cos_value)) {
/// 	// from and to are the same point: view is as it was
/// }
/// @endcode
extern bool fix16_mat43_inplace_lookat_sincos(fix16_mat43_t *m0, const fix16_vec3_t *from, const fix16_vec3_t *to,
    fix16_t sin_value, fix16_t cos_value);

__END_DECLS

#endif /* !_JANUS_GAMEMATH_FIX16_MAT43_AFFINE_H_ */
