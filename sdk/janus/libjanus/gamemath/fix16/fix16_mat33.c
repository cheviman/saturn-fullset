/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Mattias Jansson
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>

#include <scu/map.h>

#include <gamemath/angle.h>
#include <gamemath/fix16/fix16_mat33.h>
#include <gamemath/fix16/fix16_trig.h>
#include <gamemath/math3d.h>

#include "fix16_mat33-internal.h"
#include "fix16_products-internal.h"

void
fix16_mat33_zero(fix16_mat33_t *m0)
{
    fix16_t *arr_ptr;
    arr_ptr = (fix16_t *)m0;

    *arr_ptr++ = FIX16(0.0);
    *arr_ptr++ = FIX16(0.0);
    *arr_ptr++ = FIX16(0.0);
    *arr_ptr++ = FIX16(0.0);
    *arr_ptr++ = FIX16(0.0);
    *arr_ptr++ = FIX16(0.0);
    *arr_ptr++ = FIX16(0.0);
    *arr_ptr++ = FIX16(0.0);
    *arr_ptr   = FIX16(0.0);
}

void
fix16_mat33_identity(fix16_mat33_t *m0)
{
    fix16_t *arr_ptr;
    arr_ptr = (fix16_t *)m0;

    *arr_ptr++ = FIX16(1.0);  /* M[0,0] (0) */
    *arr_ptr++ = FIX16(0.0);
    *arr_ptr++ = FIX16(0.0);
    *arr_ptr++ = FIX16(0.0);
    *arr_ptr++ = FIX16(1.0);  /* M[1,1] (4) */
    *arr_ptr++ = FIX16(0.0);
    *arr_ptr++ = FIX16(0.0);
    *arr_ptr++ = FIX16(0.0);
    *arr_ptr   = FIX16(1.0);  /* M[2,2] (8) */
}

void
fix16_mat33_dup(const fix16_mat33_t *m0, fix16_mat33_t *result)
{
    const fix16_t *arr_ptr;
    arr_ptr = (fix16_t *)m0;

    fix16_t *result_arr_ptr;
    result_arr_ptr = (fix16_t *)result;

    *result_arr_ptr++ = *arr_ptr++;
    *result_arr_ptr++ = *arr_ptr++;
    *result_arr_ptr++ = *arr_ptr++;
    *result_arr_ptr++ = *arr_ptr++;

    *result_arr_ptr++ = *arr_ptr++;
    *result_arr_ptr++ = *arr_ptr++;
    *result_arr_ptr++ = *arr_ptr++;
    *result_arr_ptr++ = *arr_ptr++;

    *result_arr_ptr   = *arr_ptr;
}

void
fix16_mat33_transpose(const fix16_mat33_t * __restrict m0,
    fix16_mat33_t * __restrict result)
{
    assert(m0 != NULL);
    assert(result != NULL);
    assert(m0 != result);

    result->row[0].x = m0->row[0].x;
    result->row[0].y = m0->row[1].x;
    result->row[0].z = m0->row[2].x;

    result->row[1].x = m0->row[0].y;
    result->row[1].y = m0->row[1].y;
    result->row[1].z = m0->row[2].y;

    result->row[2].x = m0->row[0].z;
    result->row[2].y = m0->row[1].z;
    result->row[2].z = m0->row[2].z;
}

void
fix16_mat33_inplace_transpose(fix16_mat33_t *m0)
{
    assert(m0 != NULL);

    const fix16_t m01 = m0->row[0].y;
    const fix16_t m02 = m0->row[0].z;

    m0->row[0].y = m0->row[1].x;
    m0->row[0].z = m0->row[2].x;

    const fix16_t m12 = m0->row[1].z;

    m0->row[1].x = m01;
    m0->row[1].z = m0->row[2].y;

    m0->row[2].x = m02;
    m0->row[2].y = m12;
}

void
fix16_mat33_lookat(const fix16_vec3_t *from, const fix16_vec3_t *to,
  const fix16_vec3_t *up, fix16_mat33_t *result)
{
    const lookat_t lookat = {
        .from          = from,
        .to            = to,
        .up            = up,
        .basis_right   = &result->row[0],
        .basis_up      = &result->row[1],
        .basis_forward = &result->row[2],
    };

    math3d_lookat(&lookat);
}

/* A result that is m1 reads it from a copy: every row of the result needs all of m1. Apart, so the product itself has
 * no frame on the stack. */
static void __noinline
_mat33_copied_mul(const fix16_mat33_t *m0, fix16_mat33_t *result)
{
    const fix16_mat33_t copy = *result;

    fix16_mat33_mul(m0, &copy, result);
}

void
fix16_mat33_mul(const fix16_mat33_t *m0, const fix16_mat33_t *m1,
  fix16_mat33_t *result)
{
    if (result == m1) {
        _mat33_copied_mul(m0, result);
        return;
    }

#if defined(__sh__)
    const fix16_t *row = &m0->row[0].x;
    const fix16_t *column = &m1->row[0].x;
    fix16_t *out = &result->row[0].x;

    __register uint32_t high;
    __register uint32_t x;
    __register uint32_t y;
    __register uint32_t z;
    __register uint32_t rows;

    /* A row a turn (#927), its three elements written once the row is read, so the result may be m0. The loop starts at
     * an odd half, where the macro's first instruction has to be. */
    __declare_asm("\t.align 2\n"
                  "\tmov #3, %[rows]\n"
                  "1:\n"
                  FIX16_MAT33_ASM_COLUMN_MACS
                  FIX16_MAT33_ASM_COLUMN_NEXT
                  FIX16_MAT33_ASM_ROW_AGAIN
                  "\tsts mach, %[high]\n"
                  "\tsts macl, %[x]\n"
                  "\txtrct %[high], %[x]\n"
                  "\tdt %[rows]\n"
                  FIX16_MAT33_ASM_COLUMN_MACS
                  FIX16_MAT33_ASM_COLUMN_NEXT
                  FIX16_MAT33_ASM_ROW_AGAIN
                  "\tsts mach, %[high]\n"
                  "\tsts macl, %[y]\n"
                  "\txtrct %[high], %[y]\n"
                  "\tnop\n"
                  FIX16_MAT33_ASM_COLUMN_MACS
                  "\tadd #-36, %[column]\n"
                  "\tmov.l %[x], @%[out]\n"
                  "\tsts mach, %[high]\n"
                  "\tmov.l %[y], @(4, %[out])\n"
                  "\tsts macl, %[z]\n"
                  "\txtrct %[high], %[z]\n"
                  "\tmov.l %[z], @(8, %[out])\n"
                  "\tbf.s 1b\n"
                  "\tadd #12, %[out]\n"
                  : [row] "+&r" (row),
                    [column] "+&r" (column),
                    [out] "+&r" (out),
                    [high] "=&r" (high),
                    [x] "=&r" (x),
                    [y] "=&r" (y),
                    [z] "=&r" (z),
                    [rows] "=&r" (rows)
                  : /* The three matrices through "memory": an operand each would keep its address in a register. */
                  : "mach", "macl", "t", "memory");
#else
    /* The PC's (#27): a row's three elements are written once the row is read, so the result may be m0 here too. */
    fix16_mat33_t columns;

    fix16_mat33_transpose(m1, &columns);

    for (uint32_t i = 0; i < 3; i++) {
        const fix16_t x = fix16_vec3_inline_dot(&m0->row[i], &columns.row[0]);
        const fix16_t y = fix16_vec3_inline_dot(&m0->row[i], &columns.row[1]);
        const fix16_t z = fix16_vec3_inline_dot(&m0->row[i], &columns.row[2]);

        result->row[i].x = x;
        result->row[i].y = y;
        result->row[i].z = z;
    }
#endif /* __sh__ */
}

void
fix16_mat33_vec3_mul(const fix16_mat33_t *m0, const fix16_vec3_t *v,
  fix16_vec3_t *result)
{
    const fix16_t x = fix16_vec3_inline_dot(&m0->row[0], v);
    const fix16_t y = fix16_vec3_inline_dot(&m0->row[1], v);
    const fix16_t z = fix16_vec3_inline_dot(&m0->row[2], v);

    result->x = x;
    result->y = y;
    result->z = z;
}

void
fix16_vec3_mat33_mul(const fix16_vec3_t *v, const fix16_mat33_t *m0,
  fix16_vec3_t *result)
{
#if defined(__sh__)
    const fix16_t *row = &v->x;
    const fix16_t *column = &m0->row[0].x;

    __register uint32_t high;
    __register uint32_t x;
    __register uint32_t y;
    __register uint32_t z;

    /* fix16_mat33_mul's row, written once v is read. It starts at an odd half, where the macro's first instruction has
     * to be. */
    __declare_asm("\t.align 2\n"
                  "\tnop\n"
                  FIX16_MAT33_ASM_COLUMN_MACS
                  FIX16_MAT33_ASM_COLUMN_NEXT
                  FIX16_MAT33_ASM_ROW_AGAIN
                  "\tsts mach, %[high]\n"
                  "\tsts macl, %[x]\n"
                  "\txtrct %[high], %[x]\n"
                  "\tnop\n"
                  FIX16_MAT33_ASM_COLUMN_MACS
                  FIX16_MAT33_ASM_COLUMN_NEXT
                  FIX16_MAT33_ASM_ROW_AGAIN
                  "\tsts mach, %[high]\n"
                  "\tsts macl, %[y]\n"
                  "\txtrct %[high], %[y]\n"
                  "\tnop\n"
                  FIX16_MAT33_ASM_COLUMN_MACS
                  "\tsts mach, %[high]\n"
                  "\tsts macl, %[z]\n"
                  "\txtrct %[high], %[z]\n"
                  : [row] "+&r" (row),
                    [column] "+&r" (column),
                    [high] "=&r" (high),
                    [x] "=&r" (x),
                    [y] "=&r" (y),
                    [z] "=&r" (z)
                  : "m" (*v), "m" (*m0)
                  : "mach", "macl");

    result->x = x;
    result->y = y;
    result->z = z;
#else
    fix16_mat33_t columns;

    fix16_mat33_transpose(m0, &columns);
    fix16_mat33_vec3_mul(&columns, v, result);
#endif /* __sh__ */
}

void
fix16_mat33_x_rotate(const fix16_mat33_t *m0, angle_t angle,
    fix16_mat33_t *result)
{
    fix16_t sin_value;
    fix16_t cos_value;

    fix16_sincos(angle, &sin_value, &cos_value);
    fix16_mat33_x_sincos_rotate(m0, sin_value, cos_value, result);
}

void
fix16_mat33_x_sincos_rotate(const fix16_mat33_t *m0, fix16_t sin_value,
    fix16_t cos_value, fix16_mat33_t *result)
{
    const fix16_t m01 = m0->row[0].y;
    const fix16_t m02 = m0->row[0].z;
    const fix16_t m11 = m0->row[1].y;
    const fix16_t m12 = m0->row[1].z;
    const fix16_t m21 = m0->row[2].y;
    const fix16_t m22 = m0->row[2].z;

    result->row[0].y =  fix16_mul(m01, cos_value) + fix16_mul(m02, sin_value);
    result->row[0].z = -fix16_mul(m01, sin_value) + fix16_mul(m02, cos_value);

    result->row[1].y =  fix16_mul(m11, cos_value) + fix16_mul(m12, sin_value);
    result->row[1].z = -fix16_mul(m11, sin_value) + fix16_mul(m12, cos_value);

    result->row[2].y =  fix16_mul(m21, cos_value) + fix16_mul(m22, sin_value);
    result->row[2].z = -fix16_mul(m21, sin_value) + fix16_mul(m22, cos_value);

    /* The x column the turn keeps is m0's: written only into another matrix, as in place it already is, which
     * keeps an in-place turn at its six words (#685, on the native: copying it always cost an in-place turn 18 to 31
     * cycles, this test 4). */
    if (result != m0) {
        result->row[0].x = m0->row[0].x;
        result->row[1].x = m0->row[1].x;
        result->row[2].x = m0->row[2].x;
    }
}

void
fix16_mat33_y_rotate(const fix16_mat33_t *m0, angle_t angle,
    fix16_mat33_t *result)
{
    fix16_t sin_value;
    fix16_t cos_value;

    fix16_sincos(angle, &sin_value, &cos_value);
    fix16_mat33_y_sincos_rotate(m0, sin_value, cos_value, result);
}

void
fix16_mat33_y_sincos_rotate(const fix16_mat33_t *m0, fix16_t sin_value,
    fix16_t cos_value, fix16_mat33_t *result)
{
    const fix16_t m00 = m0->row[0].x;
    const fix16_t m02 = m0->row[0].z;
    const fix16_t m10 = m0->row[1].x;
    const fix16_t m12 = m0->row[1].z;
    const fix16_t m20 = m0->row[2].x;
    const fix16_t m22 = m0->row[2].z;

    result->row[0].x = fix16_mul(m00, cos_value) - fix16_mul(m02, sin_value);
    result->row[0].z = fix16_mul(m00, sin_value) + fix16_mul(m02, cos_value);
    result->row[1].x = fix16_mul(m10, cos_value) - fix16_mul(m12, sin_value);
    result->row[1].z = fix16_mul(m10, sin_value) + fix16_mul(m12, cos_value);
    result->row[2].x = fix16_mul(m20, cos_value) - fix16_mul(m22, sin_value);
    result->row[2].z = fix16_mul(m20, sin_value) + fix16_mul(m22, cos_value);

    /* The y column the turn keeps is m0's: written only into another matrix, as in place it already is, which
     * keeps an in-place turn at its six words (#685, on the native: copying it always cost an in-place turn 18 to 31
     * cycles, this test 4). */
    if (result != m0) {
        result->row[0].y = m0->row[0].y;
        result->row[1].y = m0->row[1].y;
        result->row[2].y = m0->row[2].y;
    }
}

void
fix16_mat33_z_rotate(const fix16_mat33_t *m0, angle_t angle,
    fix16_mat33_t *result)
{
    fix16_t sin_value;
    fix16_t cos_value;

    fix16_sincos(angle, &sin_value, &cos_value);
    fix16_mat33_z_sincos_rotate(m0, sin_value, cos_value, result);
}

void
fix16_mat33_z_sincos_rotate(const fix16_mat33_t *m0, fix16_t sin_value,
    fix16_t cos_value, fix16_mat33_t *result)
{
    const fix16_t m00 = m0->row[0].x;
    const fix16_t m01 = m0->row[0].y;
    const fix16_t m10 = m0->row[1].x;
    const fix16_t m11 = m0->row[1].y;
    const fix16_t m20 = m0->row[2].x;
    const fix16_t m21 = m0->row[2].y;

    result->row[0].x =  fix16_mul(m00, cos_value) + fix16_mul(m01, sin_value);
    result->row[0].y = -fix16_mul(m00, sin_value) + fix16_mul(m01, cos_value);
    result->row[1].x =  fix16_mul(m10, cos_value) + fix16_mul(m11, sin_value);
    result->row[1].y = -fix16_mul(m10, sin_value) + fix16_mul(m11, cos_value);
    result->row[2].x =  fix16_mul(m20, cos_value) + fix16_mul(m21, sin_value);
    result->row[2].y = -fix16_mul(m20, sin_value) + fix16_mul(m21, cos_value);

    /* The z column the turn keeps is m0's: written only into another matrix, as in place it already is, which
     * keeps an in-place turn at its six words (#685, on the native: copying it always cost an in-place turn 18 to 31
     * cycles, this test 4). */
    if (result != m0) {
        result->row[0].z = m0->row[0].z;
        result->row[1].z = m0->row[1].z;
        result->row[2].z = m0->row[2].z;
    }
}

void
fix16_mat33_x_rotation_create(angle_t rx, fix16_mat33_t *result)
{
    fix16_t sin_value;
    fix16_t cos_value;

    fix16_sincos(rx, &sin_value, &cos_value);
    fix16_mat33_x_rotation_sincos_create(sin_value, cos_value, result);
}

void
fix16_mat33_x_rotation_sincos_create(fix16_t sin_value, fix16_t cos_value,
    fix16_mat33_t *result)
{
    result->row[0].x =  FIX16(1.0);
    result->row[0].y =  FIX16(0.0);
    result->row[0].z =  FIX16(0.0);

    result->row[1].x =  FIX16(0.0);
    result->row[1].y =  cos_value;
    result->row[1].z =  sin_value;

    result->row[2].x =  FIX16(0.0);
    result->row[2].y = -sin_value;
    result->row[2].z =  cos_value;
}

void
fix16_mat33_y_rotation_create(angle_t ry, fix16_mat33_t *result)
{
    fix16_t sin_value;
    fix16_t cos_value;

    fix16_sincos(ry, &sin_value, &cos_value);
    fix16_mat33_y_rotation_sincos_create(sin_value, cos_value, result);
}

void
fix16_mat33_y_rotation_sincos_create(fix16_t sin_value, fix16_t cos_value,
    fix16_mat33_t *result)
{
    result->row[0].x =  cos_value;
    result->row[0].y =  FIX16(0.0);
    result->row[0].z = -sin_value;

    result->row[1].x =  FIX16(0.0);
    result->row[1].y =  FIX16(1.0);
    result->row[1].z =  FIX16(0.0);

    result->row[2].x =  sin_value;
    result->row[2].y =  FIX16(0.0);
    result->row[2].z =  cos_value;
}

void
fix16_mat33_z_rotation_create(angle_t rz, fix16_mat33_t *result)
{
    fix16_t sin_value;
    fix16_t cos_value;

    fix16_sincos(rz, &sin_value, &cos_value);
    fix16_mat33_z_rotation_sincos_create(sin_value, cos_value, result);
}

void
fix16_mat33_z_rotation_sincos_create(fix16_t sin_value, fix16_t cos_value,
    fix16_mat33_t *result)
{
    result->row[0].x =  cos_value;
    result->row[0].y =  sin_value;
    result->row[0].z =  FIX16(0.0);

    result->row[1].x = -sin_value;
    result->row[1].y =  cos_value;
    result->row[1].z =  FIX16(0.0);

    result->row[2].x =  FIX16(0.0);
    result->row[2].y =  FIX16(0.0);
    result->row[2].z =  FIX16(1.0);
}

void
fix16_mat33_rotation_create(angle_t rx, angle_t ry, angle_t rz,
    fix16_mat33_t *result)
{
    fix16_t sin_x;
    fix16_t cos_x;
    fix16_t sin_y;
    fix16_t cos_y;
    fix16_t sin_z;
    fix16_t cos_z;

    fix16_sincos(rx, &sin_x, &cos_x);
    fix16_sincos(ry, &sin_y, &cos_y);
    fix16_sincos(rz, &sin_z, &cos_z);
    fix16_mat33_rotation_sincos_create(sin_x, cos_x, sin_y, cos_y, sin_z, cos_z,
        result);
}

void
fix16_mat33_rotation_sincos_create(fix16_t sin_x, fix16_t cos_x, fix16_t sin_y,
    fix16_t cos_y, fix16_t sin_z, fix16_t cos_z, fix16_mat33_t *result)
{
    /* The x turn times the y turn times the z turn, each product by a 0 or a 1.0 of theirs left out (#927). What is
     * left is what the two matrix products computed, to the bit: the first one's elements are each one product
     * floored, and the second one's, but for its first row and its last column, the exact sum of two products floored
     * once. The two sines are negated as words, as the x and z turns hold them, so -32768.0 stays itself. */
    const fix16_t sin_x_minus = (fix16_t)(0U - (uint32_t)sin_x);
    const fix16_t sin_z_minus = (fix16_t)(0U - (uint32_t)sin_z);

    const fix16_t x1 = fix16_mul(sin_x, sin_y);
    const fix16_t x2 = fix16_mul(cos_x, sin_y);

    result->row[0].x = fix16_mul(cos_y, cos_z);
    result->row[0].y = fix16_mul(cos_y, sin_z);
    result->row[0].z = -sin_y;

    result->row[1].x = __fix16_products_sum(x1, cos_z, cos_x, sin_z_minus);
    result->row[1].y = __fix16_products_sum(x1, sin_z, cos_x, cos_z);
    result->row[1].z = fix16_mul(sin_x, cos_y);

    result->row[2].x = __fix16_products_sum(x2, cos_z, sin_x_minus, sin_z_minus);
    result->row[2].y = __fix16_products_sum(x2, sin_z, sin_x_minus, cos_z);
    result->row[2].z = fix16_mul(cos_x, cos_y);
}

size_t
fix16_mat33_str(const fix16_mat33_t *m0, char *buffer, int32_t decimals)
{
    char *buffer_ptr;
    buffer_ptr = buffer;

    *buffer_ptr++ = '|';
      buffer_ptr += fix16_vec3_str(&m0->row[0], buffer_ptr, decimals);
    *buffer_ptr++ = '|';
    *buffer_ptr++ = '\n';

    *buffer_ptr++ = '|';
      buffer_ptr += fix16_vec3_str(&m0->row[1], buffer_ptr, decimals);
    *buffer_ptr++ = '|';
    *buffer_ptr++ = '\n';

    *buffer_ptr++ = '|';
      buffer_ptr += fix16_vec3_str(&m0->row[2], buffer_ptr, decimals);
    *buffer_ptr++ = '|';

    *buffer_ptr   = '\0';

    return (buffer_ptr - buffer);
}
