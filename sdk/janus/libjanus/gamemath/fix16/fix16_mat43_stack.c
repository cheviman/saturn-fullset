/**
 *    Name:         fix16_mat43_stack.c
 *    Description:  A stack of fix16_mat43_t and the transforms that change a matrix in place (#569): the rounding
 *                  is fix16_mat43_stack.h's
 *    Version:      0.3.0
 *    Created:      08-12-2026
 *    Modified:     21-12-2026 (0.3.0: the products straight into the matrix and a turn's sums without the product by
 *                  0, #927); 09-12-2026 (0.2.0: the stack started at a level, fix16_mat43_stack_level_init, #585)
 *    Author:       Sebastian Toyos
 *
 *    The products are gamemath's own: the multiplication and the move are fix16_mat43_mul and fix16_mat43_pos3_mul,
 *    which write over their left operand; a turn's two sums are the exact ones of the row and a column of the turn,
 *    whose third product is by 0 and adds nothing (fix16_products-internal.h). Plain C: the PC's checks of libsgl build
 *    it as it is.
 */

#include <gamemath/fix16/fix16_mat43_stack.h>

#include "fix16_products-internal.h"

void
fix16_mat43_stack_init(fix16_mat43_stack_t *stack, fix16_mat43_t *matrices, uint32_t depth)
{
	stack->matrices = matrices;
	stack->depth = depth;
	stack->level = 0;

	fix16_mat43_identity(&matrices[0]);
}

bool
fix16_mat43_stack_level_init(fix16_mat43_stack_t *stack, fix16_mat43_t *matrices, uint32_t depth, uint32_t level)
{
	fix16_mat43_stack_init(stack, matrices, depth);

	if (level >= depth) {
		return false;
	}

	for (uint32_t i = 0; i < level; i++) {
		(void)fix16_mat43_stack_identity_push(stack);
	}

	return true;
}

bool
fix16_mat43_stack_push(fix16_mat43_stack_t *stack)
{
	if ((stack->level + 1) >= stack->depth) {
		return false;
	}

	stack->matrices[stack->level + 1] = stack->matrices[stack->level];
	stack->level++;

	return true;
}

bool
fix16_mat43_stack_identity_push(fix16_mat43_stack_t *stack)
{
	if ((stack->level + 1) >= stack->depth) {
		return false;
	}

	fix16_mat43_identity(&stack->matrices[stack->level + 1]);
	stack->level++;

	return true;
}

bool
fix16_mat43_stack_pop(fix16_mat43_stack_t *stack)
{
	if (stack->level == 0) {
		return false;
	}

	stack->level--;

	return true;
}

void
fix16_mat43_inplace_mul(fix16_mat43_t *m0, const fix16_mat43_t *m1)
{
	/* The product writes over its left operand but not over its right one. */
	if (m1 == m0) {
		const fix16_mat43_t copy = *m1;

		fix16_mat43_mul(m0, &copy, m0);

		return;
	}

	fix16_mat43_mul(m0, m1, m0);
}

void
fix16_mat43_inplace_translate(fix16_mat43_t *m0, const fix16_vec3_t *v)
{
	fix16_mat43_pos3_mul(m0, v, &m0->translation);
}

void
fix16_mat43_inplace_scale(fix16_mat43_t *m0, const fix16_vec3_t *v)
{
	const fix16_vec3_t scale = *v;

	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		fix16_vec3_t * const row = &m0->rotation.row[j];

		row->x = fix16_mul(row->x, scale.x);
		row->y = fix16_mul(row->y, scale.y);
		row->z = fix16_mul(row->z, scale.z);
	}
}

/* The sine negated as a 32-bit word, -32768.0 staying itself (fix16_mat43_stack.h): C's negation of INT32_MIN is
 * undefined, the word's isn't. */
static inline fix16_t
_word_negate(fix16_t value)
{
	return (fix16_t)(0U - (uint32_t)value);
}

void
fix16_mat43_inplace_x_sincos_rotate(fix16_mat43_t *m0, fix16_t sin_value, fix16_t cos_value)
{
	const fix16_t sin_minus = _word_negate(sin_value);

	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		fix16_vec3_t * const row = &m0->rotation.row[j];
		const fix16_t y = row->y;
		const fix16_t z = row->z;

		row->y = __fix16_products_sum(y, cos_value, z, sin_value);
		row->z = __fix16_products_sum(y, sin_minus, z, cos_value);
	}
}

void
fix16_mat43_inplace_y_sincos_rotate(fix16_mat43_t *m0, fix16_t sin_value, fix16_t cos_value)
{
	const fix16_t sin_minus = _word_negate(sin_value);

	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		fix16_vec3_t * const row = &m0->rotation.row[j];
		const fix16_t x = row->x;
		const fix16_t z = row->z;

		row->x = __fix16_products_sum(x, cos_value, z, sin_minus);
		row->z = __fix16_products_sum(x, sin_value, z, cos_value);
	}
}

void
fix16_mat43_inplace_z_sincos_rotate(fix16_mat43_t *m0, fix16_t sin_value, fix16_t cos_value)
{
	const fix16_t sin_minus = _word_negate(sin_value);

	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		fix16_vec3_t * const row = &m0->rotation.row[j];
		const fix16_t x = row->x;
		const fix16_t y = row->y;

		row->x = __fix16_products_sum(x, cos_value, y, sin_value);
		row->y = __fix16_products_sum(x, sin_minus, y, cos_value);
	}
}
