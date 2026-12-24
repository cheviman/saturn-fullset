/**
 *    Name:         main.c
 *    Description:  gamemath's 4x4 matrix and 4-vector on the SH-2 (#96): each case of cases.h, which fix16_mat44.py
 *                  writes with its exact results, through gamemath's function and through a control, the same sums
 *                  rounded to the nearest step; and the lengths and unit vectors, printed for the script to judge
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    "op <name> <cases> <gamemath's misses> <the control's misses> <sum>", the sum FNV-1a over the bytes of every word
 *    gamemath's function gave, high byte first; "unit <case> <length> <x> <y> <z> <w>"; and "done".
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <gamemath/fix16/fix16_mat44.h>

#define TEST_WORDS		16
/* Half a step, in the 64-bit sum's units of 2^-32: what the control adds before the cut. */
#define TEST_HALF_STEP		((uint64_t)0x8000)
/* FNV-1a's 32-bit offset basis and prime. */
#define TEST_FNV_BASIS		0x811C9DC5UL
#define TEST_FNV_PRIME		0x01000193UL

typedef struct {
	fix16_t m[TEST_WORDS];
	fix16_t arg[TEST_WORDS];
	fix16_t want[TEST_WORDS];
} test_case_t;

#include "cases.h"

typedef void (*test_op_t)(const test_case_t *c, fix16_t *out);

static const fix16_mat44_t *
_mat(const fix16_t *words)
{
	return (const fix16_mat44_t *)words;
}

static void
_mul(const test_case_t *c, fix16_t *out)
{
	fix16_mat44_mul(_mat(c->m), _mat(c->arg), (fix16_mat44_t *)out);
}

/* The result over the left matrix, and over the right one. */
static void
_mul_over_m0(const test_case_t *c, fix16_t *out)
{
	memcpy(out, c->m, sizeof(c->m));
	fix16_mat44_mul((fix16_mat44_t *)out, _mat(c->arg), (fix16_mat44_t *)out);
}

static void
_mul_over_m1(const test_case_t *c, fix16_t *out)
{
	memcpy(out, c->arg, sizeof(c->arg));
	fix16_mat44_mul(_mat(c->m), (fix16_mat44_t *)out, (fix16_mat44_t *)out);
}

static void
_vec4_mul(const test_case_t *c, fix16_t *out)
{
	memcpy(out, c->arg, sizeof(fix16_vec4_t));
	fix16_mat44_vec4_mul(_mat(c->m), (fix16_vec4_t *)out, (fix16_vec4_t *)out);
}

static void
_pos3_mul(const test_case_t *c, fix16_t *out)
{
	const fix16_vec3_t v = { c->arg[0], c->arg[1], c->arg[2] };

	fix16_mat44_pos3_mul(_mat(c->m), &v, (fix16_vec4_t *)out);
}

static void
_transpose(const test_case_t *c, fix16_t *out)
{
	memcpy(out, c->m, sizeof(c->m));
	fix16_mat44_transpose((fix16_mat44_t *)out, (fix16_mat44_t *)out);
}

/* The 4x3 matrix of the first three rows, and the 4x4 one of it. */
static void
_mat43_from(const test_case_t *c, fix16_t *out)
{
	const fix16_mat44_t *m = _mat(c->m);
	fix16_mat43_t affine;

	for (uint32_t i = 0; i < 3; i++) {
		affine.rotation.row[i] = (fix16_vec3_t){ m->row[i].x, m->row[i].y, m->row[i].z };
	}
	affine.translation = (fix16_vec3_t){ m->row[0].w, m->row[1].w, m->row[2].w };
	fix16_mat44_mat43_from(&affine, (fix16_mat44_t *)out);
}

/* The 4-vector's: m0 + arg0, m0 - arg0, m0 times arg's first number, and their dot product. */
static void
_vec4(const test_case_t *c, fix16_t *out)
{
	const fix16_vec4_t *a = (const fix16_vec4_t *)c->m;
	const fix16_vec4_t *b = (const fix16_vec4_t *)c->arg;
	fix16_vec4_t *r = (fix16_vec4_t *)out;

	fix16_vec4_add(a, b, &r[0]);
	fix16_vec4_sub(a, b, &r[1]);
	fix16_vec4_scaled(b->x, a, &r[2]);
	out[12] = fix16_vec4_dot(a, b);
	out[13] = fix16_vec4_inline_dot(a, b);
}

/* The control's product: rounded to the nearest step instead of down. */
static fix16_t
_control_dot(const fix16_t *row, const fix16_t *column, uint32_t step, uint32_t count)
{
	uint64_t sum = TEST_HALF_STEP;

	for (uint32_t i = 0; i < count; i++) {
		sum += (uint64_t)((int64_t)row[i] * (int64_t)column[i * step]);
	}

	return (fix16_t)(uint32_t)(sum >> 16);
}

static void
_mul_control(const test_case_t *c, fix16_t *out)
{
	for (uint32_t i = 0; i < 4; i++) {
		for (uint32_t j = 0; j < 4; j++) {
			out[(i * 4) + j] = _control_dot(&c->m[i * 4], &c->arg[j], 4, 4);
		}
	}
}

static void
_vec4_mul_control(const test_case_t *c, fix16_t *out)
{
	for (uint32_t i = 0; i < 4; i++) {
		out[i] = _control_dot(&c->m[i * 4], c->arg, 1, 4);
	}
}

/* A 4x3 product's: the translation left out, as if w were 0. */
static void
_pos3_mul_control(const test_case_t *c, fix16_t *out)
{
	const fix16_vec3_t v = { c->arg[0], c->arg[1], c->arg[2] };

	for (uint32_t i = 0; i < 4; i++) {
		out[i] = fix16_vec3_inline_dot((const fix16_vec3_t *)&c->m[i * 4], &v);
	}
}

/* The matrix as it came, for what only moves its numbers. */
static void
_same_control(const test_case_t *c, fix16_t *out)
{
	memcpy(out, c->m, sizeof(c->m));
}

static void
_vec4_control(const test_case_t *c, fix16_t *out)
{
	_vec4(c, out);
	out[12] = _control_dot(c->m, c->arg, 1, 4);
}

static uint32_t
_sum(uint32_t sum, uint32_t word)
{
	for (int32_t shift = 24; shift >= 0; shift -= 8) {
		sum = (sum ^ ((word >> shift) & 0xFF)) * TEST_FNV_PRIME;
	}

	return sum;
}

static void
_run(const char *name, test_op_t op, test_op_t control, const test_case_t *cases, uint32_t count)
{
	uint32_t misses = 0;
	uint32_t control_misses = 0;
	uint32_t sum = TEST_FNV_BASIS;

	for (uint32_t i = 0; i < count; i++) {
		fix16_t out[TEST_WORDS] = { 0 };
		fix16_t other[TEST_WORDS] = { 0 };

		op(&cases[i], out);
		control(&cases[i], other);
		misses += (memcmp(out, cases[i].want, sizeof(out)) != 0);
		control_misses += (memcmp(other, cases[i].want, sizeof(other)) != 0);

		for (uint32_t j = 0; j < TEST_WORDS; j++) {
			sum = _sum(sum, (uint32_t)out[j]);
		}
	}

	printf("op %s %lu %lu %lu %08lX\n", name, (unsigned long)count, (unsigned long)misses,
		(unsigned long)control_misses, (unsigned long)sum);
}

#define RUN(name, control) \
	_run(#name, _##name, _##control, _cases_##name, sizeof(_cases_##name) / sizeof(_cases_##name[0]))

int
main(void)
{
	RUN(mul, mul_control);
	RUN(mul_over_m0, mul_control);
	RUN(mul_over_m1, mul_control);
	RUN(vec4_mul, vec4_mul_control);
	RUN(pos3_mul, pos3_mul_control);
	RUN(transpose, same_control);
	RUN(mat43_from, same_control);
	RUN(vec4, vec4_control);

	for (uint32_t i = 0; i < sizeof(_units) / sizeof(_units[0]); i++) {
		fix16_vec4_t unit = _units[i];
		const fix16_t length = fix16_vec4_length(&unit);

		fix16_vec4_normalized(&unit, &unit);
		printf("unit %lu %08lX %08lX %08lX %08lX %08lX\n", (unsigned long)i, (unsigned long)(uint32_t)length,
			(unsigned long)(uint32_t)unit.x, (unsigned long)(uint32_t)unit.y, (unsigned long)(uint32_t)unit.z,
			(unsigned long)(uint32_t)unit.w);
	}
	printf("done\n");

	while (true) {
	}
}
