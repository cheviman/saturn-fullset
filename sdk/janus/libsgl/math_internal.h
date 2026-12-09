/**
 *    Name:         math_internal.h
 *    Description:  The math module's state and helpers (#18): SGL's matrix layout, the stack's depth and start level,
 *                  and the 16.16 products of the functions whose arithmetic is SGL's own, from spec/sgl/math.md
 *    Version:      0.2.0
 *    Created:      28-11-2026
 *    Modified:     08-12-2026 (0.2.0: the stack is gamemath's fix16_mat43_stack_t, #569)
 *    Author:       Sebastian Toyos
 *
 *    A matrix is FIXED [4][3] (the records print four rows of three): rows 0 to 2 the rotation and scale, row 3
 *    the translation. A point is a row: p' = p.x * row 0 + p.y * row 1 + p.z * row 2 + row 3. A transform
 *    applied to the current matrix goes before it (T x current): slTranslate on a unit matrix leaves its
 *    arguments in row 3, slRotZ leaves rows (c, s, 0) and (-s, c, 0), and slInversMatrix's record, after
 *    slTranslate(10, -4, 3) and slRotY(30 degrees), gives the translation -(R t) of a translation slRotY left
 *    where it was (math.md).
 *
 *    The stack itself is gamemath's (fix16_mat43_stack.h, #569), whose fix16_mat43_t holds the same transform
 *    transposed: SGL's m[i][j] (i < 3) is its rotation.row[j]'s component i, and row 3 its translation. math.c
 *    turns the layout where a matrix crosses SGL's face; the rest of libsgl reads the current matrix with
 *    slGetMatrix.
 */

#ifndef _JANUS_SGL_MATH_INTERNAL_H_
#define _JANUS_SGL_MATH_INTERNAL_H_

#include <stdbool.h>
#include <stdint.h>

#include "include/sl_def.h"

/* The matrix's shape: three rows of rotation and scale and one of translation, three columns. */
#define SGL_MATRIX_ROWS		4
#define SGL_MATRIX_COLS		3
#define SGL_MATRIX_ROW_T	3

/* 1.0 in 16.16 fixed point (FIXED, interface.json). */
#define SGL_FIXED_ONE		0x00010000
#define SGL_FIXED_SHIFT		16

/* //? The stack's depth is not in spec/ (#255): three pushes in a row returned 1 (math.md), so it holds at least
 * four levels above the one slPopMatrix comes back to. */
#define SGL_MATRIX_STACK_DEPTH	20

/* //? After slInitSystem slPopMatrix returned 1 once and then 0 (math.md): one level is below the current one
 * when a program starts. Why, and whether every frame puts it back, is not in spec/ (#255). */
#define SGL_MATRIX_START_LEVEL	1

typedef FIXED sgl_matrix_t[SGL_MATRIX_ROWS][SGL_MATRIX_COLS];

/* The stack as a program starts with it: SGL_MATRIX_START_LEVEL unit matrices above a unit one at level 0.
 * slInitSystem puts it back (system.md, "The matrix stack"). */
void _sgl_matrix_reset(void);

/* SGL's MATRIX into gamemath's layout and back (math.c): scroll.c's slScrMatSet and slScrMatConv hand the current
 * matrix to gamemath (#615). */
struct fix16_mat43;
void _sgl_matrix_from(struct fix16_mat43 *out, FIXED (*m)[SGL_MATRIX_COLS]);
void _sgl_matrix_to(FIXED (*m)[SGL_MATRIX_COLS], const struct fix16_mat43 *in);

/* A sum of products is one 64-bit sum shifted right by 16, rounding towards minus infinity: math.md's
 * slMultiMatrix and slCalcPoint (#256), and gamemath's fix16_mat43_stack.h rounding, through which the stack's
 * functions go (#569). A lone product is taken the same way. These two are for the arithmetic that stays SGL's
 * (slRotAX, slInversMatrix, slLookAt) and polygon.c's points. //? Whether slInversMatrix's and slLookAt's products
 * are made the same way is not in spec/ (#256). */
static inline FIXED
_sgl_mul(FIXED a, FIXED b)
{
	return (FIXED)(((int64_t)a * (int64_t)b) >> SGL_FIXED_SHIFT);
}

static inline FIXED
_sgl_dot3(FIXED a0, FIXED b0, FIXED a1, FIXED b1, FIXED a2, FIXED b2)
{
	const int64_t sum = (int64_t)a0 * b0 + (int64_t)a1 * b1 + (int64_t)a2 * b2;

	return (FIXED)(sum >> SGL_FIXED_SHIFT);
}

/* The sine and cosine SGL's rotations use, from math.md's table of 32768 steps (#256): math.c. */
void _sgl_sincos(ANGLE angle, FIXED *sine, FIXED *cosine);

/* The table's quarter wave, step 0 to 8191 of 32768: the sine rounded down, 16.16 (math.md, the first quarter has
 * none of its two exceptions). slDispSpriteHV's own sine is built on it (sprite.c, #401). */
uint32_t _sgl_sine_quarter_get(uint32_t step);

#endif /* _JANUS_SGL_MATH_INTERNAL_H_ */
