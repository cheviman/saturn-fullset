/**
 *    Name:         main.c
 *    Description:  gamemath's matrix stack and in-place transforms on the SH-2 (#569): each case of cases.h, which
 *                  fix16_mat43_stack.py writes with the exact results, goes through gamemath's function and through
 *                  the control, the same sums rounded to the nearest step, and the program compares both with the
 *                  exact words and prints what it found over the master's SCI
 *    Version:      0.3.0
 *    Created:      08-12-2026
 *    Modified:     21-12-2026 (0.3.0: the matrix products with the result over an operand, #927);
 *                  21-12-2026 (0.2.0: the inverse in place, #941)
 *    Author:       Sebastian Toyos
 *
 *    A matrix is 12 words: the rotation's rows (x, y, z each) and then the translation, fix16_mat43_t's order. A
 *    transform's line is "op <name> <cases> <gamemath's misses> <the control's misses> <the control's misses on
 *    whole steps> <sum>", the sum FNV-1a over the bytes of every word gamemath's function gave, high byte first;
 *    the first misses of gamemath's function are "miss <op> <case> <word> <got> <exact>". The stack's line is "stack
 *    <returns> <tops>": what each call of TEST_STACK_STEPS returned, and 1 when every current matrix was the one the
 *    sequence leaves.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16/fix16_mat43_stack.h>

#define TEST_WORDS		12
#define TEST_ROT_WORDS		9
#define TEST_MISSES_SHOWN	4

/* The control's rounding: half a step, 2^15 units of 2^-32, added before the floor. */
#define TEST_HALF_STEP		((uint64_t)0x8000)

/* FNV-1a's 32-bit offset basis and prime. */
#define TEST_FNV_BASIS		0x811C9DC5UL
#define TEST_FNV_PRIME		0x01000193UL

/* The stack's levels in the sequence: three, so two pushes fill it. */
#define TEST_STACK_DEPTH	3
#define TEST_STACK_STEPS	8

typedef struct {
	const char *name;
	uint8_t whole;
	uint32_t m[TEST_WORDS];
	uint32_t arg[TEST_WORDS];
	uint32_t want[TEST_WORDS];
} test_case_t;

#include "cases.h"

typedef void (*test_op_t)(fix16_mat43_t *m, const uint32_t *arg);

static void
_load(fix16_mat43_t *m, const uint32_t *w)
{
	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		m->rotation.row[j].x = (fix16_t)w[(j * 3) + 0];
		m->rotation.row[j].y = (fix16_t)w[(j * 3) + 1];
		m->rotation.row[j].z = (fix16_t)w[(j * 3) + 2];
	}
	m->translation.x = (fix16_t)w[TEST_ROT_WORDS + 0];
	m->translation.y = (fix16_t)w[TEST_ROT_WORDS + 1];
	m->translation.z = (fix16_t)w[TEST_ROT_WORDS + 2];
}

static void
_store(uint32_t *w, const fix16_mat43_t *m)
{
	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		w[(j * 3) + 0] = (uint32_t)m->rotation.row[j].x;
		w[(j * 3) + 1] = (uint32_t)m->rotation.row[j].y;
		w[(j * 3) + 2] = (uint32_t)m->rotation.row[j].z;
	}
	w[TEST_ROT_WORDS + 0] = (uint32_t)m->translation.x;
	w[TEST_ROT_WORDS + 1] = (uint32_t)m->translation.y;
	w[TEST_ROT_WORDS + 2] = (uint32_t)m->translation.z;
}

static fix16_vec3_t
_vec3(const uint32_t *w)
{
	const fix16_vec3_t v = { (fix16_t)w[0], (fix16_t)w[1], (fix16_t)w[2] };

	return v;
}

/* gamemath's functions. */
static void
_sdk_mul(fix16_mat43_t *m, const uint32_t *arg)
{
	fix16_mat43_t m1;

	_load(&m1, arg);
	fix16_mat43_inplace_mul(m, &m1);
}

static void
_sdk_translate(fix16_mat43_t *m, const uint32_t *arg)
{
	const fix16_vec3_t v = _vec3(arg);

	fix16_mat43_inplace_translate(m, &v);
}

static void
_sdk_scale(fix16_mat43_t *m, const uint32_t *arg)
{
	const fix16_vec3_t v = _vec3(arg);

	fix16_mat43_inplace_scale(m, &v);
}

static void
_sdk_x_rotate(fix16_mat43_t *m, const uint32_t *arg)
{
	fix16_mat43_inplace_x_sincos_rotate(m, (fix16_t)arg[0], (fix16_t)arg[1]);
}

static void
_sdk_y_rotate(fix16_mat43_t *m, const uint32_t *arg)
{
	fix16_mat43_inplace_y_sincos_rotate(m, (fix16_t)arg[0], (fix16_t)arg[1]);
}

static void
_sdk_z_rotate(fix16_mat43_t *m, const uint32_t *arg)
{
	fix16_mat43_inplace_z_sincos_rotate(m, (fix16_t)arg[0], (fix16_t)arg[1]);
}

static void
_sdk_invert(fix16_mat43_t *m, const uint32_t *arg __unused)
{
	fix16_mat43_inplace_invert(m);
}

/* The matrix products with the result over an operand (#927): the left matrix, the right one, or the vector. */
static void
_sdk_mat43_mul_over_m0(fix16_mat43_t *m, const uint32_t *arg)
{
	fix16_mat43_t m1;

	_load(&m1, arg);
	fix16_mat43_mul(m, &m1, m);
}

static void
_sdk_mat43_mul_over_m1(fix16_mat43_t *m, const uint32_t *arg)
{
	const fix16_mat43_t m0 = *m;

	_load(m, arg);
	fix16_mat43_mul(&m0, m, m);
}

static void
_sdk_mat33_mul_over_m0(fix16_mat43_t *m, const uint32_t *arg)
{
	fix16_mat43_t m1;

	_load(&m1, arg);
	fix16_mat33_mul(&m->rotation, &m1.rotation, &m->rotation);
}

static void
_sdk_mat33_mul_over_m1(fix16_mat43_t *m, const uint32_t *arg)
{
	const fix16_mat43_t m0 = *m;

	_load(m, arg);
	fix16_mat33_mul(&m0.rotation, &m->rotation, &m->rotation);
	m->translation = m0.translation;
}

static void
_sdk_mat43_pos3_mul_over_v(fix16_mat43_t *m, const uint32_t *arg)
{
	fix16_vec3_t v = _vec3(arg);

	fix16_mat43_pos3_mul(m, &v, &v);
	m->translation = v;
}

static void
_sdk_mat33_vec3_mul_over_v(fix16_mat43_t *m, const uint32_t *arg)
{
	fix16_vec3_t v = _vec3(arg);

	fix16_mat33_vec3_mul(&m->rotation, &v, &v);
	m->translation = v;
}

static void
_sdk_mat43_mul_over_both(fix16_mat43_t *m, const uint32_t *arg __unused)
{
	fix16_mat43_mul(m, m, m);
}

static void
_sdk_mat33_mul_over_both(fix16_mat43_t *m, const uint32_t *arg __unused)
{
	fix16_mat33_mul(&m->rotation, &m->rotation, &m->rotation);
}

/* The control: the same sums, rounded to the nearest step. */
static fix16_t
_control_sum(fix16_t a0, fix16_t b0, fix16_t a1, fix16_t b1, fix16_t a2, fix16_t b2)
{
	const uint64_t sum = (uint64_t)((int64_t)a0 * b0) + (uint64_t)((int64_t)a1 * b1) + (uint64_t)((int64_t)a2 * b2);

	return (fix16_t)(uint32_t)((sum + TEST_HALF_STEP) >> 16);
}

static fix16_t
_control_dot(const fix16_vec3_t *a, const fix16_vec3_t *b)
{
	return _control_sum(a->x, b->x, a->y, b->y, a->z, b->z);
}

static fix16_t
_word_add(fix16_t a, fix16_t b)
{
	return (fix16_t)((uint32_t)a + (uint32_t)b);
}

static fix16_t
_word_negate(fix16_t a)
{
	return (fix16_t)(0U - (uint32_t)a);
}

static void
_control_mul(fix16_mat43_t *m, const uint32_t *arg)
{
	fix16_mat43_t m1;
	fix16_mat43_t r;

	_load(&m1, arg);
	for (uint32_t i = 0; i < FIX16_MAT33_ROWS; i++) {
		const fix16_vec3_t * const row = &m->rotation.row[i];
		const fix16_vec3_t x = { m1.rotation.row[0].x, m1.rotation.row[1].x, m1.rotation.row[2].x };
		const fix16_vec3_t y = { m1.rotation.row[0].y, m1.rotation.row[1].y, m1.rotation.row[2].y };
		const fix16_vec3_t z = { m1.rotation.row[0].z, m1.rotation.row[1].z, m1.rotation.row[2].z };

		r.rotation.row[i].x = _control_dot(row, &x);
		r.rotation.row[i].y = _control_dot(row, &y);
		r.rotation.row[i].z = _control_dot(row, &z);
	}
	r.translation.x = _word_add(_control_dot(&m->rotation.row[0], &m1.translation), m->translation.x);
	r.translation.y = _word_add(_control_dot(&m->rotation.row[1], &m1.translation), m->translation.y);
	r.translation.z = _word_add(_control_dot(&m->rotation.row[2], &m1.translation), m->translation.z);
	*m = r;
}

static void
_control_translate(fix16_mat43_t *m, const uint32_t *arg)
{
	const fix16_vec3_t v = _vec3(arg);
	const fix16_vec3_t t = {
		_word_add(_control_dot(&m->rotation.row[0], &v), m->translation.x),
		_word_add(_control_dot(&m->rotation.row[1], &v), m->translation.y),
		_word_add(_control_dot(&m->rotation.row[2], &v), m->translation.z)
	};

	m->translation = t;
}

static void
_control_scale(fix16_mat43_t *m, const uint32_t *arg)
{
	const fix16_vec3_t v = _vec3(arg);

	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		fix16_vec3_t * const row = &m->rotation.row[j];

		row->x = _control_sum(row->x, v.x, 0, 0, 0, 0);
		row->y = _control_sum(row->y, v.y, 0, 0, 0, 0);
		row->z = _control_sum(row->z, v.z, 0, 0, 0, 0);
	}
}

static void
_control_x_rotate(fix16_mat43_t *m, const uint32_t *arg)
{
	const fix16_t s = (fix16_t)arg[0];
	const fix16_t c = (fix16_t)arg[1];

	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		fix16_vec3_t * const row = &m->rotation.row[j];
		const fix16_t y = _control_sum(row->y, c, row->z, s, 0, 0);
		const fix16_t z = _control_sum(row->y, _word_negate(s), row->z, c, 0, 0);

		row->y = y;
		row->z = z;
	}
}

static void
_control_y_rotate(fix16_mat43_t *m, const uint32_t *arg)
{
	const fix16_t s = (fix16_t)arg[0];
	const fix16_t c = (fix16_t)arg[1];

	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		fix16_vec3_t * const row = &m->rotation.row[j];
		const fix16_t x = _control_sum(row->x, c, row->z, _word_negate(s), 0, 0);
		const fix16_t z = _control_sum(row->x, s, row->z, c, 0, 0);

		row->x = x;
		row->z = z;
	}
}

static void
_control_z_rotate(fix16_mat43_t *m, const uint32_t *arg)
{
	const fix16_t s = (fix16_t)arg[0];
	const fix16_t c = (fix16_t)arg[1];

	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		fix16_vec3_t * const row = &m->rotation.row[j];
		const fix16_t x = _control_sum(row->x, c, row->y, s, 0, 0);
		const fix16_t y = _control_sum(row->x, _word_negate(s), row->y, c, 0, 0);

		row->x = x;
		row->y = y;
	}
}

static void
_control_invert(fix16_mat43_t *m, const uint32_t *arg __unused)
{
	const fix16_mat43_t from = *m;

	fix16_mat33_transpose(&from.rotation, &m->rotation);
	m->translation.x = _word_negate(_control_dot(&from.rotation.row[0], &from.translation));
	m->translation.y = _word_negate(_control_dot(&from.rotation.row[1], &from.translation));
	m->translation.z = _word_negate(_control_dot(&from.rotation.row[2], &from.translation));
}

static void
_control_mat33_mul(fix16_mat43_t *m, const uint32_t *arg)
{
	const fix16_vec3_t t = m->translation;

	_control_mul(m, arg);
	m->translation = t;
}

static void
_control_mat33_vec3_mul(fix16_mat43_t *m, const uint32_t *arg)
{
	fix16_vec3_zero(&m->translation);
	_control_translate(m, arg);
}

/* The matrix by itself: the control reads its right matrix as a case's words. */
static void
_control_mat43_square(fix16_mat43_t *m, const uint32_t *arg __unused)
{
	uint32_t words[sizeof(*m) / sizeof(uint32_t)];

	memcpy(words, m, sizeof(words));
	_control_mul(m, words);
}

static void
_control_mat33_square(fix16_mat43_t *m, const uint32_t *arg __unused)
{
	uint32_t words[sizeof(*m) / sizeof(uint32_t)];

	memcpy(words, m, sizeof(words));
	_control_mat33_mul(m, words);
}

typedef struct {
	const char *name;
	const test_case_t *cases;
	uint32_t count;
	test_op_t sdk;
	test_op_t control;
} test_op_entry_t;

#define TEST_OP_AS(n, sdk, control)	{ #n, _cases_##n, sizeof(_cases_##n) / sizeof(_cases_##n[0]), sdk, control }
#define TEST_OP(n)	TEST_OP_AS(n, _sdk_##n, _control_##n)

/* Called through a volatile table, so LTO doesn't fold a function into its loop. */
static test_op_entry_t volatile _ops[] = {
	TEST_OP(mul),
	TEST_OP(translate),
	TEST_OP(scale),
	TEST_OP(x_rotate),
	TEST_OP(y_rotate),
	TEST_OP(z_rotate),
	TEST_OP(invert),
	TEST_OP_AS(mat43_mul_over_m0, _sdk_mat43_mul_over_m0, _control_mul),
	TEST_OP_AS(mat43_mul_over_m1, _sdk_mat43_mul_over_m1, _control_mul),
	TEST_OP_AS(mat43_mul_over_unmoved_m1, _sdk_mat43_mul_over_m1, _control_mul),
	TEST_OP_AS(mat33_mul_over_m0, _sdk_mat33_mul_over_m0, _control_mat33_mul),
	TEST_OP_AS(mat33_mul_over_m1, _sdk_mat33_mul_over_m1, _control_mat33_mul),
	TEST_OP_AS(mat43_pos3_mul_over_v, _sdk_mat43_pos3_mul_over_v, _control_translate),
	TEST_OP_AS(mat33_vec3_mul_over_v, _sdk_mat33_vec3_mul_over_v, _control_mat33_vec3_mul),
	TEST_OP_AS(mat43_mul_over_both, _sdk_mat43_mul_over_both, _control_mat43_square),
	TEST_OP_AS(mat33_mul_over_both, _sdk_mat33_mul_over_both, _control_mat33_square),
};

#define TEST_OP_COUNT	(sizeof(_ops) / sizeof(_ops[0]))

static uint32_t
_fnv(uint32_t h, uint32_t word)
{
	for (int32_t shift = 24; shift >= 0; shift -= 8) {
		h ^= (word >> shift) & 0xFFUL;
		h *= TEST_FNV_PRIME;
	}

	return h;
}

/* The words' misses against the exact ones. */
static uint32_t
_misses(const uint32_t *got, const uint32_t *want, int32_t *first)
{
	uint32_t misses = 0;

	*first = -1;
	for (uint32_t i = 0; i < TEST_WORDS; i++) {
		if (got[i] != want[i]) {
			if (*first < 0) {
				*first = (int32_t)i;
			}
			misses++;
		}
	}

	return misses;
}

static void
_run_op(uint32_t k)
{
	const char * const name = _ops[k].name;
	const test_case_t * const cases = _ops[k].cases;
	const uint32_t count = _ops[k].count;
	const test_op_t sdk = _ops[k].sdk;
	const test_op_t control = _ops[k].control;
	uint32_t sdk_misses = 0;
	uint32_t control_misses = 0;
	uint32_t control_whole_misses = 0;
	uint32_t shown = 0;
	uint32_t h = TEST_FNV_BASIS;

	for (uint32_t c = 0; c < count; c++) {
		const test_case_t * const tc = &cases[c];
		fix16_mat43_t m;
		uint32_t got[TEST_WORDS];
		int32_t first;

		_load(&m, tc->m);
		sdk(&m, tc->arg);
		_store(got, &m);
		for (uint32_t i = 0; i < TEST_WORDS; i++) {
			h = _fnv(h, got[i]);
		}
		if (_misses(got, tc->want, &first) != 0) {
			sdk_misses++;
			if (shown < TEST_MISSES_SHOWN) {
				printf("miss %s %s %ld %08lX %08lX\n", name, tc->name, (long)first, (unsigned long)got[first],
				    (unsigned long)tc->want[first]);
				shown++;
			}
		}

		_load(&m, tc->m);
		control(&m, tc->arg);
		_store(got, &m);
		if (_misses(got, tc->want, &first) != 0) {
			control_misses++;
			if (tc->whole) {
				control_whole_misses++;
			}
		}
	}

	printf("op %s %lu %lu %lu %lu %08lX\n", name, (unsigned long)count, (unsigned long)sdk_misses,
	    (unsigned long)control_misses, (unsigned long)control_whole_misses, (unsigned long)h);
}

static bool
_same(const fix16_mat43_t *a, const fix16_mat43_t *b)
{
	uint32_t wa[TEST_WORDS];
	uint32_t wb[TEST_WORDS];
	int32_t first;

	_store(wa, a);
	_store(wb, b);

	return (_misses(wa, wb, &first) == 0);
}

static fix16_mat43_t _levels[TEST_STACK_DEPTH];

/* push, identity push, push and identity push on the full stack, pop to level 0, pop at level 0, push. */
static void
_run_stack(void)
{
	static const fix16_vec3_t move = { 0x00010000, 0x00020000, 0x00030000 };
	static const fix16_vec3_t scale = { 0x00020000, 0x00020000, 0x00020000 };
	fix16_mat43_stack_t stack;
	fix16_mat43_t identity;
	fix16_mat43_t moved;
	fix16_mat43_t scaled;
	bool r[TEST_STACK_STEPS];
	bool tops = true;

	fix16_mat43_identity(&identity);
	fix16_mat43_stack_init(&stack, _levels, TEST_STACK_DEPTH);
	tops = tops && _same(fix16_mat43_stack_top(&stack), &identity) && (stack.level == 0);
	fix16_mat43_inplace_translate(fix16_mat43_stack_top(&stack), &move);
	moved = *fix16_mat43_stack_top(&stack);

	r[0] = fix16_mat43_stack_push(&stack);
	tops = tops && _same(fix16_mat43_stack_top(&stack), &moved) && (stack.level == 1);
	fix16_mat43_inplace_scale(fix16_mat43_stack_top(&stack), &scale);
	scaled = *fix16_mat43_stack_top(&stack);
	tops = tops && _same(&_levels[0], &moved);

	r[1] = fix16_mat43_stack_identity_push(&stack);
	tops = tops && _same(fix16_mat43_stack_top(&stack), &identity) && (stack.level == 2);
	r[2] = fix16_mat43_stack_push(&stack);
	r[3] = fix16_mat43_stack_identity_push(&stack);
	tops = tops && (stack.level == 2);

	r[4] = fix16_mat43_stack_pop(&stack);
	tops = tops && _same(fix16_mat43_stack_top(&stack), &scaled);
	r[5] = fix16_mat43_stack_pop(&stack);
	tops = tops && _same(fix16_mat43_stack_top(&stack), &moved);
	r[6] = fix16_mat43_stack_pop(&stack);
	tops = tops && _same(fix16_mat43_stack_top(&stack), &moved) && (stack.level == 0);
	r[7] = fix16_mat43_stack_push(&stack);
	tops = tops && _same(fix16_mat43_stack_top(&stack), &moved) && (stack.level == 1);

	printf("stack");
	for (uint32_t i = 0; i < TEST_STACK_STEPS; i++) {
		printf(" %d", r[i] ? 1 : 0);
	}
	printf(" %d\n", tops ? 1 : 0);
}

int
main(void)
{
	for (uint32_t k = 0; k < TEST_OP_COUNT; k++) {
		_run_op(k);
	}
	_run_stack();

	printf("done\n");

	while (true) {
	}

	return 0;
}
