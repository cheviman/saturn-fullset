/**
 *    Name:         main.c
 *    Description:  gamemath's fix16_vec2_normalize, fix16_vec2_normalized, fix16_vec2_length and
 *                  fix16_vec2_sqr_length on the SH-2 (#302): each case's vector goes through the four, and the
 *                  program prints the vector and what each gave over the master's SCI; fix16_vec2.py reads them
 *                  from --sci-out and checks them against the same vector's length and direction in floating point.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    A line is "<case> <x><y> <normalize> <normalized> <length> <sqr_length>": the vector, then the four results, as
 *    the raw fix16 words, eight hex digits each (a vector is its two words run together). The cases go from the
 *    lengths under 181, where the squared length fits fix16, through the lengths around 181, 1000 and 30000 #302
 *    names, to the ends of what fix16 holds: components of one step, the zero vector, and components near +-32768,
 *    whose length does not fit fix16.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16/fix16_vec2.h>

/* fix16's most negative value, -32768.0: not a FIX16() constant, since +32768.0 has no fix16. */
#define TEST_FIX16_MIN		((fix16_t)INT32_MIN)
/* fix16's largest value, 32767.99998. */
#define TEST_FIX16_MAX		((fix16_t)INT32_MAX)

typedef struct {
	const char *name;
	fix16_vec2_t v;
} test_case_t;

static const test_case_t _cases[] = {
	/* Under 181, where the squared length fits fix16: a 3-4-5 at 50, 141.4, 169.7 and 180.6. */
	{ "len50",		FIX16_VEC2_INITIALIZER(30.0, 40.0) },
	{ "len141",		FIX16_VEC2_INITIALIZER(100.0, -100.0) },
	{ "len170",		FIX16_VEC2_INITIALIZER(-120.0, 120.0) },
	{ "len180",		FIX16_VEC2_INITIALIZER(180.0, 15.0) },
	/* Around 181, where the squared length passes 32767: 181^2 is 32761, 128^2 * 2 is 32768. */
	{ "len181_axis",	FIX16_VEC2_INITIALIZER(181.0, 0.0) },
	{ "len181_diag",	FIX16_VEC2_INITIALIZER(128.0, 128.0) },
	{ "len181_neg",		FIX16_VEC2_INITIALIZER(-128.0, 128.0) },
	{ "len182",		FIX16_VEC2_INITIALIZER(0.0, -182.0) },
	/* Around 1000. */
	{ "len1000_xy",		FIX16_VEC2_INITIALIZER(600.0, -800.0) },
	{ "len1000_diag",	FIX16_VEC2_INITIALIZER(707.107, 707.107) },
	{ "len1000_odd",	FIX16_VEC2_INITIALIZER(-123.456, 992.35) },
	/* Around 30000. */
	{ "len30000_xy",	FIX16_VEC2_INITIALIZER(18000.0, 24000.0) },
	{ "len30000_diag",	FIX16_VEC2_INITIALIZER(-21213.2, 21213.2) },
	{ "len30000_axis",	FIX16_VEC2_INITIALIZER(0.0, -30000.0) },
	/* The ends: one step, a 3-4-5 of steps, a small odd vector, fix16's extremes (their length fits fix16 only on
	 * the positive axis: up to 32768 * sqrt(2)), and the zero vector. */
	{ "step",		{ 1, 0 } },
	{ "steps",		{ 3, -4 } },
	{ "small",		FIX16_VEC2_INITIALIZER(0.001, -0.002) },
	{ "max_axis",		{ TEST_FIX16_MAX, 0 } },
	{ "max_diag",		{ TEST_FIX16_MAX, TEST_FIX16_MAX } },
	{ "min_axis",		{ TEST_FIX16_MIN, 0 } },
	{ "min_y",		{ 0, TEST_FIX16_MIN } },
	{ "min_max",		{ TEST_FIX16_MIN, TEST_FIX16_MAX } },
	{ "zero",		{ 0, 0 } },
};

#define TEST_CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))

static void
_print_vec2(const fix16_vec2_t *v)
{
	printf("%08lX%08lX", (unsigned long)(uint32_t)v->x, (unsigned long)(uint32_t)v->y);
}

int
main(void)
{
	for (uint32_t i = 0; i < TEST_CASE_COUNT; i++) {
		const test_case_t * const c = &_cases[i];

		fix16_vec2_t in_place = c->v;
		fix16_vec2_normalize(&in_place);

		fix16_vec2_t copy;
		fix16_vec2_normalized(&c->v, &copy);

		const fix16_t length = fix16_vec2_length(&c->v);
		const fix16_t sqr_length = fix16_vec2_sqr_length(&c->v);

		printf("%s ", c->name);
		_print_vec2(&c->v);
		printf(" ");
		_print_vec2(&in_place);
		printf(" ");
		_print_vec2(&copy);
		printf(" %08lX %08lX\n", (unsigned long)(uint32_t)length, (unsigned long)(uint32_t)sqr_length);
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
