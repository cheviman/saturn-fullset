/**
 *    Name:         fix16_mat43_stack.c
 *    Description:  A stack of fix16_mat43_t and the transforms that change a matrix in place (#569): the rounding
 *                  is fix16_mat43_stack.h's
 *    Version:      0.2.0
 *    Created:      08-12-2026
 *    Modified:     09-12-2026 (0.2.0: the stack started at a level, fix16_mat43_stack_level_init, #585)
 *    Author:       Sebastian Toyos
 *
 *    The products are gamemath's own: the multiplication and the move are fix16_mat43_mul and fix16_mat43_pos3_mul
 *    into a copy, since neither can write over its operand; a turn's two sums are fix16_vec3_inline_dot of the row
 *    and a column of the turn, whose third product is by 0 and adds nothing to the exact sum.
 */

#include <gamemath/fix16/fix16_mat43_stack.h>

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
	fix16_mat43_t result;

	fix16_mat43_mul(m0, m1, &result);
	*m0 = result;
}

void
fix16_mat43_inplace_translate(fix16_mat43_t *m0, const fix16_vec3_t *v)
{
	fix16_vec3_t translation;

	fix16_mat43_pos3_mul(m0, v, &translation);
	m0->translation = translation;
}

void
fix16_mat43_inplace_scale(fix16_mat43_t *m0, const fix16_vec3_t *v)
{
	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		fix16_vec3_t * const row = &m0->rotation.row[j];

		row->x = fix16_mul(row->x, v->x);
		row->y = fix16_mul(row->y, v->y);
		row->z = fix16_mul(row->z, v->z);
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
	const fix16_vec3_t y_column = { 0, cos_value, sin_value };
	const fix16_vec3_t z_column = { 0, _word_negate(sin_value), cos_value };

	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		fix16_vec3_t * const row = &m0->rotation.row[j];
		const fix16_t y = fix16_vec3_inline_dot(row, &y_column);
		const fix16_t z = fix16_vec3_inline_dot(row, &z_column);

		row->y = y;
		row->z = z;
	}
}

void
fix16_mat43_inplace_y_sincos_rotate(fix16_mat43_t *m0, fix16_t sin_value, fix16_t cos_value)
{
	const fix16_vec3_t x_column = { cos_value, 0, _word_negate(sin_value) };
	const fix16_vec3_t z_column = { sin_value, 0, cos_value };

	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		fix16_vec3_t * const row = &m0->rotation.row[j];
		const fix16_t x = fix16_vec3_inline_dot(row, &x_column);
		const fix16_t z = fix16_vec3_inline_dot(row, &z_column);

		row->x = x;
		row->z = z;
	}
}

void
fix16_mat43_inplace_z_sincos_rotate(fix16_mat43_t *m0, fix16_t sin_value, fix16_t cos_value)
{
	const fix16_vec3_t x_column = { cos_value, sin_value, 0 };
	const fix16_vec3_t y_column = { _word_negate(sin_value), cos_value, 0 };

	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		fix16_vec3_t * const row = &m0->rotation.row[j];
		const fix16_t x = fix16_vec3_inline_dot(row, &x_column);
		const fix16_t y = fix16_vec3_inline_dot(row, &y_column);

		row->x = x;
		row->y = y;
	}
}
