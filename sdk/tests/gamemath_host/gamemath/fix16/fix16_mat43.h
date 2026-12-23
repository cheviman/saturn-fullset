/**
 *    Name:         fix16_mat43.h
 *    Description:  What libsgl's math.c and gamemath's fix16_mat43_stack.c take from gamemath, for building them on
 *                  the PC (sgl_list.py, sgl_registers.py and sgl_math_records.py with --cc, #569)
 *    Version:      0.3.0
 *    Created:      08-12-2026
 *    Modified:     21-12-2026 (0.3.0: fix16_high_mul, for libmic3d's model_draw.c, #928);
 *                  09-12-2026 (0.2.0: fix16_div, the division unit's quotient, for fix16_mat43_affine.c, #585)
 *    Author:       Sebastian Toyos
 *
 *    gamemath's headers are written for GCC on the SH-2: fix16_mul and fix16_vec3_inline_dot are dmuls.l and mac.l
 *    in inline assembly, and fix16_vec3.h takes the DIVU's registers. This folder stands first on the PC's include
 *    path, so <gamemath/fix16/fix16_mat43.h> is this file there: the same types, laid out as gamemath lays them
 *    out, and the two instructions' arithmetic as fix16_mat43_stack.h states it, each 64-bit sum kept modulo 2^64
 *    and its bits 16 to 47 taken. gamemath_host.c has the functions of fix16_mat43.c, fix16_mat33.c and
 *    fix16_vec3.c that the two files call. The SH-2's own code is what the native runs measure
 *    (fix16_mat43_stack.py, sgl_math.py, sgl_list.py on a build).
 */

#ifndef GAMEMATH_HOST_FIX16_MAT43_H
#define GAMEMATH_HOST_FIX16_MAT43_H

#include <stdbool.h>
#include <stdint.h>

#ifndef __BEGIN_DECLS
#define __BEGIN_DECLS
#define __END_DECLS
#endif

typedef int32_t fix16_t;

typedef struct fix16_vec3 {
	fix16_t x;
	fix16_t y;
	fix16_t z;
} fix16_vec3_t;

#define FIX16_MAT33_ROWS	(3)

typedef struct fix16_mat33 {
	fix16_vec3_t row[FIX16_MAT33_ROWS];
} fix16_mat33_t;

typedef struct fix16_mat43 {
	fix16_mat33_t rotation;
	fix16_vec3_t translation;
} fix16_mat43_t;

/* A 64-bit word's bits 16 to 47 as a fix16 (xtrct of MACH and MACL). */
static inline fix16_t
_gamemath_host_middle(uint64_t word)
{
	return (fix16_t)(uint32_t)(word >> 16);
}

/* dmuls.l: the exact 64-bit product. */
static inline fix16_t
fix16_mul(fix16_t a, fix16_t b)
{
	return _gamemath_host_middle((uint64_t)((int64_t)a * (int64_t)b));
}

/* dmuls.l's MACH: the exact 64-bit product's high 32 bits. */
static inline int32_t
fix16_high_mul(fix16_t a, fix16_t b)
{
	return (int32_t)(uint32_t)((uint64_t)((int64_t)a * (int64_t)b) >> 32);
}

/* clrmac and three mac.l: the products summed modulo 2^64 (SR's S bit clear). */
static inline fix16_t
fix16_vec3_inline_dot(const fix16_vec3_t *a, const fix16_vec3_t *b)
{
	const uint64_t sum = (uint64_t)((int64_t)a->x * (int64_t)b->x) + (uint64_t)((int64_t)a->y * (int64_t)b->y)
	    + (uint64_t)((int64_t)a->z * (int64_t)b->z);

	return _gamemath_host_middle(sum);
}

/* The division unit's (dividend << 16) / divisor, gamemath's fix16.h: in gamemath_host.c. */
fix16_t fix16_div(fix16_t dividend, fix16_t divisor);
void fix16_vec3_zero(fix16_vec3_t *result);
fix16_t fix16_vec3_dot(const fix16_vec3_t *v0, const fix16_vec3_t *v1);
void fix16_mat33_identity(fix16_mat33_t *m0);
void fix16_mat33_inplace_transpose(fix16_mat33_t *m0);
void fix16_mat33_transpose(const fix16_mat33_t *m0, fix16_mat33_t *result);
void fix16_mat33_mul(const fix16_mat33_t *m0, const fix16_mat33_t *m1, fix16_mat33_t *result);
void fix16_mat33_vec3_mul(const fix16_mat33_t *m0, const fix16_vec3_t *v, fix16_vec3_t *result);
void fix16_mat43_identity(fix16_mat43_t *m0);
void fix16_mat43_dup(const fix16_mat43_t *m0, fix16_mat43_t *result);
void fix16_mat43_mul(const fix16_mat43_t *m0, const fix16_mat43_t *m1, fix16_mat43_t *result);
void fix16_mat43_pos3_mul(const fix16_mat43_t *m0, const fix16_vec3_t *v, fix16_vec3_t *result);
void fix16_mat43_vec3_mul(const fix16_mat43_t *m0, const fix16_vec3_t *v, fix16_vec3_t *result);

#endif /* !GAMEMATH_HOST_FIX16_MAT43_H */
