/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes <abra185@gmail.com>
 */

#include <string.h>

#include <gamemath/fix16/fix16_mat33.h>
#include <gamemath/fix16/fix16_mat43.h>
#include <gamemath/fix16/fix16_trig.h>
#include <gamemath/math3d.h>
#include "gamemath/fix16/fix16_vec3.h"

#include "fix16_mat33-internal.h"

void
fix16_mat43_zero(fix16_mat43_t *m0)
{
    fix16_mat33_zero(&m0->rotation);
    fix16_vec3_zero(&m0->translation);
}

void
fix16_mat43_identity(fix16_mat43_t *m0)
{
    fix16_mat33_identity(&m0->rotation);
    fix16_vec3_zero(&m0->translation);
}

void
fix16_mat43_dup(const fix16_mat43_t *m0, fix16_mat43_t *result)
{
    fix16_mat33_dup(&m0->rotation, &result->rotation);
    fix16_vec3_dup(&m0->translation, &result->translation);
}

void
fix16_mat43_invert(const fix16_mat43_t *m0, fix16_mat43_t *result)
{
    const fix16_vec3_t * const m00 = &m0->rotation.row[0];
    const fix16_vec3_t * const m01 = &m0->rotation.row[1];
    const fix16_vec3_t * const m02 = &m0->rotation.row[2];

    fix16_mat33_transpose(&m0->rotation, &result->rotation);

    result->translation.x = -fix16_vec3_inline_dot(m00, &m0->translation);
    result->translation.y = -fix16_vec3_inline_dot(m01, &m0->translation);
    result->translation.z = -fix16_vec3_inline_dot(m02, &m0->translation);
}

void
fix16_mat43_inplace_invert(fix16_mat43_t *m0)
{
    const fix16_vec3_t * const m00 = &m0->rotation.row[0];
    const fix16_vec3_t * const m01 = &m0->rotation.row[1];
    const fix16_vec3_t * const m02 = &m0->rotation.row[2];

    /* The three from the translation as it came and before the transpose: libyaul's wrote x and worked y and z out from
     * the new one (#941). */
    const fix16_t x = -fix16_vec3_inline_dot(m00, &m0->translation);
    const fix16_t y = -fix16_vec3_inline_dot(m01, &m0->translation);
    const fix16_t z = -fix16_vec3_inline_dot(m02, &m0->translation);

    m0->translation.x = x;
    m0->translation.y = y;
    m0->translation.z = z;

    fix16_mat33_inplace_transpose(&m0->rotation);
}

void
fix16_mat43_lookat(const fix16_vec3_t *from, const fix16_vec3_t *to,
    const fix16_vec3_t *up, fix16_mat43_t *result)
{
    fix16_mat33_lookat(from, to, up, &result->rotation);
    fix16_vec3_dup(from, &result->translation);
}

/* The product written over its right operand, which every row reads whole: from a copy of it, as fix16_mat33_mul's.
 * Apart, so the product itself saves no stack for the copy. */
static void __noinline
_mat43_copied_mul(const fix16_mat43_t *m0, fix16_mat43_t *result)
{
    const fix16_mat43_t copy = *result;

    fix16_mat43_mul(m0, &copy, result);
}

void
fix16_mat43_mul(const fix16_mat43_t *m0, const fix16_mat43_t *m1, fix16_mat43_t *result)
{
    if (result == m1) {
        _mat43_copied_mul(m0, result);
        return;
    }

#if defined(__sh__)
    const fix16_t *row = &m0->rotation.row[0].x;
    const fix16_t *column = &m1->translation.x;
    const fix16_t *moved = &m0->translation.x;
    fix16_t *out = &result->rotation.row[0].x;

    /* From an element of m0's translation, once mov.l has stepped past it, to the result's. */
    const int32_t to_result = (int32_t)((uint32_t)&result->translation.x - (uint32_t)&m0->translation.x) -
        (int32_t)sizeof(fix16_t);

    __register uint32_t high;
    __register uint32_t x;
    __register uint32_t y;
    __register uint32_t z;
    __register uint32_t rows;

    /* A row a turn (#927): its product by m1's translation, plus m0's own, then by m1's three columns, the last of
     * which ends where the translation starts. Each is written once nothing left to do reads what it lies over when the
     * result is m0, so the result may be m0. The loop starts at an odd half, as fix16_mat33-internal.h's macro
     * needs. */
    __declare_asm("\t.align 2\n"
                  "\tmov #3, %[rows]\n"
                  "1:\n"
                  "\tclrmac\n"
                  "\tmac.l @%[column]+, @%[row]+\n"
                  "\tmac.l @%[column]+, @%[row]+\n"
                  "\tmac.l @%[column]+, @%[row]+\n"
                  "\tadd #-48, %[column]\n"
                  FIX16_MAT33_ASM_ROW_AGAIN
                  "\tsts mach, %[high]\n"
                  "\tmov.l @%[moved]+, %[x]\n"
                  "\tsts macl, %[z]\n"
                  "\txtrct %[high], %[z]\n"
                  "\tadd %[x], %[z]\n"
                  "\tdt %[rows]\n"
                  FIX16_MAT33_ASM_COLUMN_MACS
                  FIX16_MAT33_ASM_COLUMN_NEXT
                  "\tmov.l %[z], @(%[to_result], %[moved])\n"
                  FIX16_MAT33_ASM_ROW_AGAIN
                  "\tsts mach, %[high]\n"
                  "\tsts macl, %[x]\n"
                  "\txtrct %[high], %[x]\n"
                  FIX16_MAT33_ASM_COLUMN_MACS
                  FIX16_MAT33_ASM_COLUMN_NEXT
                  FIX16_MAT33_ASM_ROW_AGAIN
                  "\tsts mach, %[high]\n"
                  "\tsts macl, %[y]\n"
                  "\txtrct %[high], %[y]\n"
                  "\tnop\n"
                  FIX16_MAT33_ASM_COLUMN_MACS
                  "\tsts mach, %[high]\n"
                  "\tmov.l %[x], @%[out]\n"
                  "\tsts macl, %[z]\n"
                  "\tmov.l %[y], @(4, %[out])\n"
                  "\txtrct %[high], %[z]\n"
                  "\tmov.l %[z], @(8, %[out])\n"
                  "\tbf.s 1b\n"
                  "\tadd #12, %[out]\n"
                  : [row] "+&r" (row),
                    [column] "+&r" (column),
                    [moved] "+&r" (moved),
                    [out] "+&r" (out),
                    [high] "=&r" (high),
                    [x] "=&r" (x),
                    [y] "=&r" (y),
                    [z] "=&r" (z),
                    [rows] "=&r" (rows)
                  /* The three matrices through "memory": an operand each would keep its address in a register. */
                  : [to_result] "z" (to_result)
                  : "mach", "macl", "t", "memory");
#else
    /* The PC's (#27): the translation first, while m0's rows are whole, so the result may be m0 here too. */
    fix16_vec3_t translation;

    fix16_mat43_pos3_mul(m0, &m1->translation, &translation);
    fix16_mat33_mul(&m0->rotation, &m1->rotation, &result->rotation);
    result->translation = translation;
#endif /* __sh__ */
}

void
fix16_mat43_pos3_mul(const fix16_mat43_t *m0, const fix16_vec3_t *v, fix16_vec3_t *result)
{
    const fix16_t x = fix16_vec3_inline_dot(&m0->rotation.row[0], v) + m0->translation.x;
    const fix16_t y = fix16_vec3_inline_dot(&m0->rotation.row[1], v) + m0->translation.y;
    const fix16_t z = fix16_vec3_inline_dot(&m0->rotation.row[2], v) + m0->translation.z;

    result->x = x;
    result->y = y;
    result->z = z;
}

void
fix16_mat43_vec3_mul(const fix16_mat43_t *m0, const fix16_vec3_t *v, fix16_vec3_t *result)
{
    fix16_mat33_vec3_mul(&m0->rotation, v, result);
}

void
fix16_mat43_x_rotate(const fix16_mat43_t *m0, angle_t angle,
    fix16_mat43_t *result)
{
    fix16_t sin_value;
    fix16_t cos_value;

    fix16_sincos(angle, &sin_value, &cos_value);
    fix16_mat43_x_sincos_rotate(m0, sin_value, cos_value, result);
}

void
fix16_mat43_x_sincos_rotate(const fix16_mat43_t *m0, fix16_t sin_value,
    fix16_t cos_value, fix16_mat43_t *result)
{
    fix16_mat33_x_sincos_rotate(&m0->rotation, sin_value, cos_value,
        &result->rotation);

    /* m0 times the rotation keeps m0's translation (#686): copied only into another matrix, as in place it already
     * is m0's. */
    if (result != m0) {
        result->translation = m0->translation;
    }
}

void
fix16_mat43_y_rotate(const fix16_mat43_t *m0, angle_t angle,
    fix16_mat43_t *result)
{
    fix16_t sin_value;
    fix16_t cos_value;

    fix16_sincos(angle, &sin_value, &cos_value);
    fix16_mat43_y_sincos_rotate(m0, sin_value, cos_value, result);
}

void
fix16_mat43_y_sincos_rotate(const fix16_mat43_t *m0, fix16_t sin_value,
    fix16_t cos_value, fix16_mat43_t *result)
{
    fix16_mat33_y_sincos_rotate(&m0->rotation, sin_value, cos_value,
        &result->rotation);

    /* m0 times the rotation keeps m0's translation (#686): copied only into another matrix, as in place it already
     * is m0's. */
    if (result != m0) {
        result->translation = m0->translation;
    }
}

void
fix16_mat43_z_rotate(const fix16_mat43_t *m0, angle_t angle,
    fix16_mat43_t *result)
{
    fix16_t sin_value;
    fix16_t cos_value;

    fix16_sincos(angle, &sin_value, &cos_value);
    fix16_mat43_z_sincos_rotate(m0, sin_value, cos_value, result);
}

void
fix16_mat43_z_sincos_rotate(const fix16_mat43_t *m0, fix16_t sin_value,
    fix16_t cos_value, fix16_mat43_t *result)
{
    fix16_mat33_z_sincos_rotate(&m0->rotation, sin_value, cos_value,
        &result->rotation);

    /* m0 times the rotation keeps m0's translation (#686): copied only into another matrix, as in place it already
     * is m0's. */
    if (result != m0) {
        result->translation = m0->translation;
    }
}

void
fix16_mat43_x_rotation_set(angle_t rx, fix16_mat43_t *result)
{
    fix16_mat33_x_rotation_create(rx, &result->rotation);
}

void
fix16_mat43_y_rotation_set(angle_t ry, fix16_mat43_t *result)
{
    fix16_mat33_y_rotation_create(ry, &result->rotation);
}

void
fix16_mat43_z_rotation_set(angle_t rz, fix16_mat43_t *result)
{
    fix16_mat33_z_rotation_create(rz, &result->rotation);
}

void
fix16_mat43_rotation_set(angle_t rx, angle_t ry, angle_t rz,
    fix16_mat43_t *result)
{
    fix16_mat33_rotation_create(rx, ry, rz, &result->rotation);
}

size_t
fix16_mat43_str(const fix16_mat43_t *m0, char *buffer, int32_t decimals)
{
    char *buffer_ptr;
    buffer_ptr = buffer;

    buffer_ptr += fix16_mat33_str(&m0->rotation, buffer_ptr, decimals);

    *buffer_ptr++ = '\n';
    *buffer_ptr++ = '|';
    buffer_ptr += fix16_vec3_str(&m0->translation, buffer_ptr, decimals);
    *buffer_ptr++ = '|';

    *buffer_ptr = '\0';

    return (buffer_ptr - buffer);
}
