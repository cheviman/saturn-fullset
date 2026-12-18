/**
 *    Name:         fix16_mat43_stack.h
 *    Description:  A stack of fix16_mat43_t and the transforms that change a matrix in place: multiplied, moved,
 *                  scaled and turned about x, y or z by a given sine and cosine (#569)
 *    Version:      0.2.2
 *    Created:      08-12-2026
 *    Modified:     18-12-2026 (0.2.2: an example for every function, #44);
 *                  13-12-2026 (0.2.1: a doc comment for every public name, #44);
 *                  09-12-2026 (0.2.0: the stack started at a level, fix16_mat43_stack_level_init, #585)
 *    Author:       Sebastian Toyos
 *
 *    A fix16_mat43_t takes a point p to rotation p + translation, p a column (fix16_mat43_mul's convention). Every
 *    transform here goes before the matrix: m becomes m x T, so T acts on a point first and m's own transform
 *    after it, as fix16_mat43_mul(m, T, m) would give if it could write over its operand.
 *
 *    The rounding, the same for every element a transform here makes:
 *
 *    - A sum of products (a row of the rotation times a column or a vector) is one sum of the exact 64-bit
 *      products, floored by 2^16 (rounded towards minus infinity), and the result is its low 32 bits. That is
 *      mac.l's sum (SH7604 Hardware Manual, Table 2.13 p.36: 32 x 32 + 64 -> 64 bits) with SR's S bit clear,
 *      which Table 2.1 (p.17) leaves undefined after a reset and Janus's start clears (janus-crt0.sx writes F0H to
 *      SR); and fix16_vec3_inline_dot takes its bits 16 to 47 (xtrct).
 *    - Two overflows are named, and neither saturates. The 64-bit sum itself can pass 2^63: three products of
 *      -32768.0 by -32768.0 are 3 x 2^62. It wraps, and the bits kept, 16 to 47, are still the exact sum's. The
 *      floored sum can pass fix16's range (32767.99998): it wraps modulo 2^32, as does a translation added to it.
 *    - A lone product (fix16_mat43_inplace_scale) is the exact 64-bit product floored by 2^16, its low 32 bits
 *      (dmuls.l and xtrct, fix16_mul).
 *    - A rotation's negated sine is the sine negated as a 32-bit word: -32768.0 (80000000H) stays -32768.0.
 *
 *    How the stack does what a renderer asks of one:
 *
 *    | to                              | call                                                        |
 *    |---------------------------------|-------------------------------------------------------------|
 *    | push a copy, or the unit matrix | fix16_mat43_stack_push, fix16_mat43_stack_identity_push     |
 *    | pop                             | fix16_mat43_stack_pop                                       |
 *    | the current matrix              | fix16_mat43_stack_top; read or loaded with fix16_mat43_dup  |
 *    | made unit, whole or by part     | fix16_mat43_identity; fix16_mat33_identity on its rotation; |
 *    |                                 | fix16_vec3_zero on its translation                          |
 *    | multiplied, moved, scaled       | fix16_mat43_inplace_mul, _translate, _scale                 |
 *    | turned about x, y or z          | fix16_mat43_inplace_x_sincos_rotate, _y_, _z_               |
 *    | its rotation transposed         | fix16_mat33_inplace_transpose on its rotation               |
 *    | a point, a vector through it    | fix16_mat43_pos3_mul, fix16_mat43_vec3_mul                  |
 */

/**
 * @file
 * @brief A stack of fix16_mat43_t and the transforms that change a matrix in place: multiplied, moved, scaled and
 * turned about x, y or z by a given sine and cosine (#569).
 */

#ifndef _JANUS_GAMEMATH_FIX16_MAT43_STACK_H_
#define _JANUS_GAMEMATH_FIX16_MAT43_STACK_H_

#include <stdbool.h>
#include <stdint.h>

#include <gamemath/fix16/fix16_mat43.h>

__BEGIN_DECLS

/// @brief A stack of matrices in storage its owner gives: level 0 at the bottom, the current matrix at @p level.
typedef struct fix16_mat43_stack {
	/// @brief The levels, @p depth of them.
	fix16_mat43_t *matrices;
	/// @brief How many levels @p matrices holds.
	uint32_t depth;
	/// @brief The current matrix's level.
	uint32_t level;
} fix16_mat43_stack_t;

/// @brief The stack starts at level 0 with the unit matrix.
///
/// @param stack    The stack.
/// @param matrices Its levels: @p depth matrices, at least one.
/// @param depth    How many.
///
/// ### Example
/// @code{.c}
/// static fix16_mat43_t matrices[4];
/// fix16_mat43_stack_t stack;
/// fix16_mat43_stack_init(&stack, matrices, 4);
/// @endcode
extern void fix16_mat43_stack_init(fix16_mat43_stack_t *stack, fix16_mat43_t *matrices, uint32_t depth);

/// @brief The stack starts at level @p level, every level from 0 to it the unit matrix: @p level pops go back
/// to level 0 before one fails.
///
/// @param stack    The stack.
/// @param matrices Its levels: @p depth matrices.
/// @param depth    How many, more than @p level.
/// @param level    The level it starts at.
///
/// @returns false, and the stack at level 0 as fix16_mat43_stack_init leaves it, when @p level isn't under
/// @p depth.
///
/// ### Example
/// @code{.c}
/// static fix16_mat43_t matrices[4];
/// fix16_mat43_stack_t stack;
/// if (fix16_mat43_stack_level_init(&stack, matrices, 4, 2)) {
/// 	// at level 2: two pops go back to level 0
/// }
/// @endcode
extern bool fix16_mat43_stack_level_init(fix16_mat43_stack_t *stack, fix16_mat43_t *matrices, uint32_t depth,
    uint32_t level);

/// @brief The current matrix.
///
/// @param stack The stack whose current matrix is wanted.
/// @return The current matrix at the stack's level.
///
/// ### Example
/// @code{.c}
/// static fix16_mat43_t matrices[4];
/// fix16_mat43_stack_t stack;
/// fix16_mat43_stack_init(&stack, matrices, 4);
/// fix16_mat43_t *m = fix16_mat43_stack_top(&stack);
/// @endcode
static inline fix16_mat43_t *
fix16_mat43_stack_top(fix16_mat43_stack_t *stack)
{
	return &stack->matrices[stack->level];
}

/// @brief A copy of the current matrix becomes the current matrix, one level up.
///
/// @returns false, and the stack unchanged, when its last level is the current one.
///
/// @param stack The stack; a copy of its current matrix becomes the current one, one level up.
///
/// ### Example
/// @code{.c}
/// static fix16_mat43_t matrices[4];
/// fix16_mat43_stack_t stack;
/// fix16_mat43_stack_init(&stack, matrices, 4);
/// if (fix16_mat43_stack_push(&stack)) {
/// 	fix16_mat43_t *top = fix16_mat43_stack_top(&stack); // a copy of the level below
/// }
/// @endcode
extern bool fix16_mat43_stack_push(fix16_mat43_stack_t *stack);

/// @brief The unit matrix becomes the current matrix, one level up.
///
/// @returns false, and the stack unchanged, when its last level is the current one.
///
/// @param stack The stack; the unit matrix becomes its current matrix, one level up.
///
/// ### Example
/// @code{.c}
/// static fix16_mat43_t matrices[4];
/// fix16_mat43_stack_t stack;
/// fix16_mat43_stack_init(&stack, matrices, 4);
/// if (fix16_mat43_stack_identity_push(&stack)) {
/// 	fix16_mat43_t *top = fix16_mat43_stack_top(&stack); // the unit matrix
/// }
/// @endcode
extern bool fix16_mat43_stack_identity_push(fix16_mat43_stack_t *stack);

/// @brief The matrix one level down becomes the current one again.
///
/// @returns false, and the stack unchanged, at level 0.
///
/// @param stack The stack; the matrix one level down becomes the current one again.
///
/// ### Example
/// @code{.c}
/// static fix16_mat43_t matrices[4];
/// fix16_mat43_stack_t stack;
/// fix16_mat43_stack_init(&stack, matrices, 4);
/// fix16_mat43_stack_push(&stack);
/// fix16_mat43_stack_pop(&stack); // back at level 0; one more pop returns false
/// @endcode
extern bool fix16_mat43_stack_pop(fix16_mat43_stack_t *stack);

/// @brief @p m0 becomes @p m0 x @p m1 (fix16_mat43_mul's product): @p m1 may be @p m0.
///
/// @param m0 Becomes @p m0 x @p m1.
/// @param m1 The right factor; may be @p m0.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m0, m1;
/// fix16_mat43_identity(&m0);
/// fix16_mat43_identity(&m1);
/// fix16_mat43_inplace_mul(&m0, &m1);
/// @endcode
extern void fix16_mat43_inplace_mul(fix16_mat43_t *m0, const fix16_mat43_t *m1);

/// @brief @p m0 becomes @p m0 x (move by @p v): its translation becomes rotation @p v + translation, one floored
/// sum per component plus the old translation (fix16_mat43_pos3_mul); its rotation stays.
///
/// @param m0 Becomes @p m0 x (move by @p v); its translation becomes the rotated @p v plus the old translation.
/// @param v The move applied to the rotation before the old translation is added.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m0;
/// fix16_mat43_identity(&m0);
/// const fix16_vec3_t move = FIX16_VEC3_INITIALIZER(1.5, 2.0, 3.0);
/// fix16_mat43_inplace_translate(&m0, &move);
/// @endcode
extern void fix16_mat43_inplace_translate(fix16_mat43_t *m0, const fix16_vec3_t *v);

/// @brief @p m0 becomes @p m0 x (scale by @p v): column x of its rotation times v.x, y times v.y, z times v.z,
/// each element one floored product; its translation stays.
///
/// @param m0 Becomes @p m0 x (scale by @p v); each rotation column x times v.x, y times v.y, z times v.z.
/// @param v The scale per component.
///
/// ### Example
/// @code{.c}
/// const fix16_vec3_t scale = FIX16_VEC3_INITIALIZER(2.0, 3.0, 4.0);
/// fix16_mat43_t m;
/// fix16_mat43_identity(&m);
/// fix16_mat43_inplace_scale(&m, &scale);
/// @endcode
extern void fix16_mat43_inplace_scale(fix16_mat43_t *m0, const fix16_vec3_t *v);

/// @brief @p m0 becomes @p m0 x (the turn about x whose sine and cosine are @p sin_value and @p cos_value): in
/// each row, y becomes y cos + z sin and z becomes -y sin + z cos, each one floored sum; x and the translation
/// stay. It turns as fix16_mat43_x_rotate does, whose two products are floored apart.
///
/// @param m0 Becomes @p m0 x (the turn about x); in each row y becomes y cos + z sin and z becomes -y sin + z cos.
/// @param sin_value The sine of the turn.
/// @param cos_value The cosine of the turn.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m;
/// fix16_t sin_value, cos_value;
/// fix16_mat43_identity(&m);
/// fix16_sincos(DEG2ANGLE(45), &sin_value, &cos_value);
/// fix16_mat43_inplace_x_sincos_rotate(&m, sin_value, cos_value);
/// @endcode
extern void fix16_mat43_inplace_x_sincos_rotate(fix16_mat43_t *m0, fix16_t sin_value, fix16_t cos_value);

/// @brief The turn about y: in each row, x becomes x cos - z sin and z becomes x sin + z cos; y and the
/// translation stay (fix16_mat43_y_rotate's turn).
///
/// @param m0 Becomes @p m0 x (the turn about y); in each row x becomes x cos - z sin and z becomes x sin + z cos.
/// @param sin_value The sine of the turn.
/// @param cos_value The cosine of the turn.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m;
/// fix16_t sin_value, cos_value;
/// fix16_mat43_identity(&m);
/// fix16_sincos(DEG2ANGLE(45), &sin_value, &cos_value);
/// fix16_mat43_inplace_y_sincos_rotate(&m, sin_value, cos_value);
/// @endcode
extern void fix16_mat43_inplace_y_sincos_rotate(fix16_mat43_t *m0, fix16_t sin_value, fix16_t cos_value);

/// @brief The turn about z: in each row, x becomes x cos + y sin and y becomes -x sin + y cos; z and the
/// translation stay (fix16_mat43_z_rotate's turn).
///
/// @param m0 Becomes @p m0 x (the turn about z); in each row x becomes x cos + y sin and y becomes -x sin + y cos.
/// @param sin_value The sine of the turn.
/// @param cos_value The cosine of the turn.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t m;
/// fix16_t sin_value, cos_value;
/// fix16_mat43_identity(&m);
/// fix16_sincos(DEG2ANGLE(45), &sin_value, &cos_value);
/// fix16_mat43_inplace_z_sincos_rotate(&m, sin_value, cos_value);
/// @endcode
extern void fix16_mat43_inplace_z_sincos_rotate(fix16_mat43_t *m0, fix16_t sin_value, fix16_t cos_value);

__END_DECLS

#endif /* !_JANUS_GAMEMATH_FIX16_MAT43_STACK_H_ */
