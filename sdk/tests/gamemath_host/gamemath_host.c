/**
 *    Name:         gamemath_host.c
 *    Description:  gamemath's functions that libsgl's math.c and fix16_mat43_stack.c call, for building them on the
 *                  PC (#569): the same arithmetic as fix16_mat43.c, fix16_mat33.c and fix16_vec3.c, over this
 *                  folder's fix16_mat43.h
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include <gamemath/fix16/fix16_mat43.h>

/* A vector's component j, 0 to 2. */
static fix16_t
vec3_get(const fix16_vec3_t *v, int j)
{
	switch (j) {
	case 0:	return v->x;
	case 1:	return v->y;
		default: return v->z;
	}
}

/* A vector's component j set. */
static void
vec3_set(fix16_vec3_t *v, int j, fix16_t value)
{
	switch (j) {
	case 0:	v->x = value; break;
	case 1:	v->y = value; break;
		default: v->z = value; break;
	}
}

void
fix16_vec3_zero(fix16_vec3_t *result)
{
	result->x = 0;
	result->y = 0;
	result->z = 0;
}

fix16_t
fix16_vec3_dot(const fix16_vec3_t *v0, const fix16_vec3_t *v1)
{
	return fix16_vec3_inline_dot(v0, v1);
}

void
fix16_mat33_identity(fix16_mat33_t *m0)
{
	int i;
	int j;

	for (i = 0; i < FIX16_MAT33_ROWS; i++) {
		for (j = 0; j < FIX16_MAT33_ROWS; j++) {
			vec3_set(&m0->row[i], j, i == j ? 0x00010000 : 0);
		}
	}
}

void
fix16_mat33_inplace_transpose(fix16_mat33_t *m0)
{
	/* The three pairs off the diagonal. */
	fix16_t t;

	t = vec3_get(&m0->row[0], 1);
	vec3_set(&m0->row[0], 1, vec3_get(&m0->row[1], 0));
	vec3_set(&m0->row[1], 0, t);

	t = vec3_get(&m0->row[0], 2);
	vec3_set(&m0->row[0], 2, vec3_get(&m0->row[2], 0));
	vec3_set(&m0->row[2], 0, t);

	t = vec3_get(&m0->row[1], 2);
	vec3_set(&m0->row[1], 2, vec3_get(&m0->row[2], 1));
	vec3_set(&m0->row[2], 1, t);
}

void
fix16_mat33_mul(const fix16_mat33_t *m0, const fix16_mat33_t *m1, fix16_mat33_t *result)
{
	fix16_vec3_t column;
	int i;
	int j;

	for (i = 0; i < FIX16_MAT33_ROWS; i++) {
		for (j = 0; j < FIX16_MAT33_ROWS; j++) {
			column.x = vec3_get(&m1->row[0], j);
			column.y = vec3_get(&m1->row[1], j);
			column.z = vec3_get(&m1->row[2], j);
			vec3_set(&result->row[i], j, fix16_vec3_inline_dot(&m0->row[i], &column));
		}
	}
}

void
fix16_mat33_vec3_mul(const fix16_mat33_t *m0, const fix16_vec3_t *v, fix16_vec3_t *result)
{
	result->x = fix16_vec3_inline_dot(&m0->row[0], v);
	result->y = fix16_vec3_inline_dot(&m0->row[1], v);
	result->z = fix16_vec3_inline_dot(&m0->row[2], v);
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
	*result = *m0;
}

void
fix16_mat43_vec3_mul(const fix16_mat43_t *m0, const fix16_vec3_t *v, fix16_vec3_t *result)
{
	fix16_mat33_vec3_mul(&m0->rotation, v, result);
}

void
fix16_mat43_pos3_mul(const fix16_mat43_t *m0, const fix16_vec3_t *v, fix16_vec3_t *result)
{
	fix16_mat43_vec3_mul(m0, v, result);

	/* The SH-2's add wraps; C's int32_t overflow is undefined. */
	result->x = (fix16_t)((uint32_t)result->x + (uint32_t)m0->translation.x);
	result->y = (fix16_t)((uint32_t)result->y + (uint32_t)m0->translation.y);
	result->z = (fix16_t)((uint32_t)result->z + (uint32_t)m0->translation.z);
}

void
fix16_mat43_mul(const fix16_mat43_t *m0, const fix16_mat43_t *m1, fix16_mat43_t *result)
{
	fix16_mat33_mul(&m0->rotation, &m1->rotation, &result->rotation);
	fix16_mat43_pos3_mul(m0, &m1->translation, &result->translation);
}
