/**
 *    Name:         gamemath_host.c
 *    Description:  gamemath's functions that libsgl's math.c and fix16_mat43_stack.c call, for building them on the
 *                  PC (#569): the same arithmetic as fix16_mat43.c, fix16_mat33.c and fix16_vec3.c, over this
 *                  folder's fix16_mat43.h; fix16_div as the division unit gives it
 *    Version:      0.6.0
 *    Created:      08-12-2026
 *    Modified:     22-12-2026 (0.6.0: fix16_mat33_transpose, for model_draw.c's rotation given transposed, #670);
 *                  21-12-2026 (0.5.0: the divider on its own, cpu/divu.h, for model_draw.c, #928);
 *                  21-12-2026 (0.4.0: a product's result may be its left matrix, and the 3x3 one's its right one too,
 *                  as gamemath's, #927);
 *                  09-12-2026 (0.2.0: fix16_div, for fix16_mat43_affine.c, #585; 0.3.0: math3d_view_point_project,
 *                  the SH-2's divider as C's, for libmic3d's model_draw.c, #586)
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include <gamemath/fix16/fix16_mat43.h>
#include <gamemath/math3d.h>

/* The division unit's overflows (SH7604 Hardware Manual 10.3.3, p.293, OVFIE at 0): a positive quotient past
 * signed 32 bits gives H'7FFFFFFF, a negative one H'80000000. */
#define HOST_DIVU_PLUS_SIDE	((int64_t)0x7FFFFFFF)
#define HOST_DIVU_MINUS_SIDE	(-HOST_DIVU_PLUS_SIDE - 1)
/* fix16's fraction: the dividend is shifted left by 16. */
#define HOST_FIX16_ONE		((int64_t)0x00010000)

/* fix16.h's fix16_div: (dividend << 16) / divisor, signed, the quotient truncated toward zero (C's division), past
 * signed 32 bits the side's value. //? A divisor of 0 overflows (#519) to a side the manual doesn't give: the
 * dividend's here, as the native's divide64 takes it from DVDNTH's sign. */
fix16_t
fix16_div(fix16_t dividend, fix16_t divisor)
{
	const int64_t shifted = (int64_t)dividend * HOST_FIX16_ONE;

	if (divisor == 0) {
		return (fix16_t)((dividend < 0) ? HOST_DIVU_MINUS_SIDE : HOST_DIVU_PLUS_SIDE);
	}

	const int64_t quotient = shifted / divisor;

	if (quotient > HOST_DIVU_PLUS_SIDE) {
		return (fix16_t)HOST_DIVU_PLUS_SIDE;
	}
	if (quotient < HOST_DIVU_MINUS_SIDE) {
		return (fix16_t)HOST_DIVU_MINUS_SIDE;
	}

	return (fix16_t)quotient;
}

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
fix16_mat33_transpose(const fix16_mat33_t *m0, fix16_mat33_t *result)
{
	int i;
	int j;

	for (i = 0; i < FIX16_MAT33_ROWS; i++) {
		for (j = 0; j < FIX16_MAT33_ROWS; j++) {
			vec3_set(&result->row[i], j, vec3_get(&m0->row[j], i));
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
	fix16_mat33_t product;
	fix16_vec3_t column;
	int i;
	int j;

	for (i = 0; i < FIX16_MAT33_ROWS; i++) {
		for (j = 0; j < FIX16_MAT33_ROWS; j++) {
			column.x = vec3_get(&m1->row[0], j);
			column.y = vec3_get(&m1->row[1], j);
			column.z = vec3_get(&m1->row[2], j);
			vec3_set(&product.row[i], j, fix16_vec3_inline_dot(&m0->row[i], &column));
		}
	}

	*result = product;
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
	fix16_vec3_t turned;

	fix16_mat43_vec3_mul(m0, v, &turned);

	/* The SH-2's add wraps; C's int32_t overflow is undefined. */
	result->x = (fix16_t)((uint32_t)turned.x + (uint32_t)m0->translation.x);
	result->y = (fix16_t)((uint32_t)turned.y + (uint32_t)m0->translation.y);
	result->z = (fix16_t)((uint32_t)turned.z + (uint32_t)m0->translation.z);
}

void
fix16_mat43_mul(const fix16_mat43_t *m0, const fix16_mat43_t *m1, fix16_mat43_t *result)
{
	fix16_mat43_t product;

	fix16_mat33_mul(&m0->rotation, &m1->rotation, &product.rotation);
	fix16_mat43_pos3_mul(m0, &m1->translation, &product.translation);
	*result = product;
}

/* The SH-2's divider (cpu/divu.h): (dividend << 16) / divisor cut towards zero, as C's. //? Its overflow, a divisor of
 * 0 or a quotient past 32 bits, isn't measured on the console (#519): here it is held at the end the quotient's sign
 * gives, as libsgl's polygon.c held it on the PC before #586. */
static int32_t _quotient;

void
cpu_divu_fix16_set(int32_t dividend, int32_t divisor)
{
	const int64_t whole = (int64_t)dividend * 65536;
	const int64_t scale = (divisor == 0) ? ((whole < 0) ? INT32_MIN : INT32_MAX) : (whole / divisor);

	_quotient = (int32_t)((scale > INT32_MAX) ? INT32_MAX : ((scale < INT32_MIN) ? INT32_MIN : scale));
}

uint32_t
cpu_divu_quotient_get(void)
{
	return (uint32_t)_quotient;
}

/* math3d_view_point_project (math3d.c, #507): the scale the distance times 65536 over z, and each coordinate times
 * the scale, its high 32 bits, of which the screen point keeps the low 16 (dmuls.l's MACH). */
void
math3d_view_point_project(fix16_t view_distance, const fix16_vec3_t *view_point, xform_t *result)
{
	cpu_divu_fix16_set(view_distance, view_point->z);

	const fix16_t scale = (fix16_t)cpu_divu_quotient_get();

	result->depth_value = scale;
	result->screen_point.x = (int16_t)fix16_high_mul(view_point->x, scale);
	result->screen_point.y = (int16_t)fix16_high_mul(view_point->y, scale);
}
