/**
 *    Name:         main.c
 *    Description:  gamemath's fix16_vec3_cross_mag on the SH-2 (#303): each case's pair of vectors goes through
 *                  it, and the program prints the pair and the result over the master's SCI; fix16_cross.py
 *                  reads them from --sci-out and checks the result against the pair's squared cross product
 *                  worked out in exact integer math.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    A line is "<case> <v0> <v1> <result>": the two vectors and the result as raw fix16 words, eight hex digits
 *    each (a vector is its three words run together). The cases go from results under 32768.0 whose cross
 *    product is whole steps, where libyaul's code was already right (the control's passing part), through pairs
 *    whose products are far past fix16 though the result fits, and results with parts of a step, to the edge of
 *    fix16 and past it, up to components of +-32768.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16/fix16_vec3.h>

/* fix16's most negative value, -32768.0: not a FIX16() constant, since +32768.0 has no fix16. */
#define TEST_FIX16_MIN		((fix16_t)INT32_MIN)
/* fix16's largest value, 32767.99998. */
#define TEST_FIX16_MAX		((fix16_t)INT32_MAX)

/* The edge, with (1.0, 0, 0) as v0 and (0, a, b) as v1, whose cross product is (0, -b, a): the exact result is
 * (a^2 + b^2) / 2^16 steps for a and b in steps, and fix16's largest, 2^31 - 1, is the result while it is
 * under 2^31 - 0.5. TEST_EDGE_TOP is the most steps whose square alone fits: 11863283^2 / 2^16 is
 * 2147483574.49. TEST_EDGE_IN_B puts the sum at 2^31 - 0.52 (11863283^2 + 2187^2 = 2^47 - 34270), the last
 * that rounds to fix16's largest; TEST_EDGE_PAST_A and _B at 2^31 - 0.4987 (2^47 - 32683), the first past it
 * that these searches found (worked out 29-11-2026). TEST_EDGE_PAST is one step past TEST_EDGE_TOP. */
#define TEST_EDGE_TOP		11863283
#define TEST_EDGE_IN_B		2187
#define TEST_EDGE_PAST_A	11863234
#define TEST_EDGE_PAST_B	34167
#define TEST_EDGE_PAST		11863284
/* 0.17677 (11585 steps), a little under 2^-2.5: its square, 2047.92 steps, rounds to 2048, where a cut gives 2047. */
#define TEST_ROUND_UP		11585

typedef struct {
	const char *name;
	fix16_vec3_t v0;
	fix16_vec3_t v1;
} test_case_t;

static const test_case_t _cases[] = {
	/* Under 32768.0, the cross product whole steps: the control. */
	{ "axes",		FIX16_VEC3_INITIALIZER(1.0, 0.0, 0.0),	FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0) },
	{ "int12",		FIX16_VEC3_INITIALIZER(3.0, 0.0, 0.0),	FIX16_VEC3_INITIALIZER(0.0, 4.0, 0.0) },
	{ "int150",		FIX16_VEC3_INITIALIZER(100.0, 0.0, 0.0),	FIX16_VEC3_INITIALIZER(0.0, 1.5, 0.0) },
	{ "len181",		FIX16_VEC3_INITIALIZER(181.0, 0.0, 0.0),	FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0) },
	{ "steps",		{ 1, 0, 0 },				{ 0, 1, 0 } },
	{ "zero",		{ 0, 0, 0 },				FIX16_VEC3_INITIALIZER(5.0, 6.0, 7.0) },
	{ "min_parallel",	{ TEST_FIX16_MIN, TEST_FIX16_MIN, TEST_FIX16_MIN },
				{ TEST_FIX16_MIN, TEST_FIX16_MIN, TEST_FIX16_MIN } },
	{ "max_parallel",	{ TEST_FIX16_MAX, TEST_FIX16_MAX, TEST_FIX16_MAX },
				{ TEST_FIX16_MAX, TEST_FIX16_MAX, TEST_FIX16_MAX - 1 } },
	/* Products far past fix16 (40000 to 1000125), the result under it and whole steps. */
	{ "wrap100",		FIX16_VEC3_INITIALIZER(200.0, 200.5, 0.0),	FIX16_VEC3_INITIALIZER(200.0, 200.0, 0.0) },
	{ "wrap125",		FIX16_VEC3_INITIALIZER(1000.0, 1000.0, 0.0),	FIX16_VEC3_INITIALIZER(1000.0, 1000.125, 0.0) },
	{ "wrap_odd",		FIX16_VEC3_INITIALIZER(-300.25, 150.5, 250.75),
				FIX16_VEC3_INITIALIZER(-300.0, 150.5, 250.5) },
	/* Under 32768.0 with parts of a step, some with products far past fix16. */
	{ "near_parallel",	FIX16_VEC3_INITIALIZER(1234.567, 0.0123, -0.0456),
				FIX16_VEC3_INITIALIZER(1234.5, 0.0124, -0.0455) },
	{ "round_up",		FIX16_VEC3_INITIALIZER(1.0, 0.0, 0.0),	{ 0, TEST_ROUND_UP, 0 } },
	{ "odd_mid",		FIX16_VEC3_INITIALIZER(1.234, -5.678, 9.012),
				FIX16_VEC3_INITIALIZER(-3.21, 6.54, 0.987) },
	{ "odd_98",		FIX16_VEC3_INITIALIZER(1.23456, 7.89012, -3.45678),
				FIX16_VEC3_INITIALIZER(9.87654, -2.34567, 5.67891) },
	{ "wrap_frac",		FIX16_VEC3_INITIALIZER(300.123, 150.456, 250.789),
				FIX16_VEC3_INITIALIZER(300.1, 150.5, 250.7) },
	{ "wrap_huge",		FIX16_VEC3_INITIALIZER(30000.123, -20000.456, 10000.789),
				FIX16_VEC3_INITIALIZER(30000.124, -20000.455, 10000.79) },
	{ "len179",		FIX16_VEC3_INITIALIZER(13.1, 2.2, 0.7),	FIX16_VEC3_INITIALIZER(-0.3, 13.6, 1.1) },
	/* 0.001 is 66 steps: a vector scaled down by 2^5 to keep 1000 under 32.0 (#136's scale) keeps 64. */
	{ "scale_drop",		FIX16_VEC3_INITIALIZER(1000.0, 0.001, 0.0),	FIX16_VEC3_INITIALIZER(1000.0, 0.0, 0.0) },
	/* The edge of fix16. */
	{ "edge_top",		FIX16_VEC3_INITIALIZER(1.0, 0.0, 0.0),	{ 0, TEST_EDGE_TOP, 0 } },
	{ "edge_in",		FIX16_VEC3_INITIALIZER(1.0, 0.0, 0.0),	{ 0, TEST_EDGE_TOP, TEST_EDGE_IN_B } },
	{ "edge_past",		FIX16_VEC3_INITIALIZER(1.0, 0.0, 0.0),	{ 0, TEST_EDGE_PAST_A, TEST_EDGE_PAST_B } },
	{ "edge_step_past",	FIX16_VEC3_INITIALIZER(1.0, 0.0, 0.0),	{ 0, TEST_EDGE_PAST, 0 } },
	/* Past fix16, up to its extremes. */
	{ "len182",		FIX16_VEC3_INITIALIZER(182.0, 0.0, 0.0),	FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0) },
	{ "past_odd",		FIX16_VEC3_INITIALIZER(13.25, 2.2, 0.7),	FIX16_VEC3_INITIALIZER(-0.3, 13.6, 1.1) },
	{ "len1000",		FIX16_VEC3_INITIALIZER(1000.0, 0.0, 0.0),	FIX16_VEC3_INITIALIZER(0.0, 1000.0, 0.0) },
	{ "component256",	FIX16_VEC3_INITIALIZER(16.0, 0.0, 0.0),	FIX16_VEC3_INITIALIZER(0.0, 16.0, 0.0) },
	{ "wrap_past",		FIX16_VEC3_INITIALIZER(-2000.0625, 1999.9375, 0.001),
				FIX16_VEC3_INITIALIZER(-2000.0, 2000.0, 0.002) },
	{ "wrap_huge_past",	FIX16_VEC3_INITIALIZER(-32000.5, 31000.25, -30000.125),
				FIX16_VEC3_INITIALIZER(-32000.5, 31000.25, -30000.0) },
	{ "odd_big",		FIX16_VEC3_INITIALIZER(0.3, 100.7, 3.1),	FIX16_VEC3_INITIALIZER(-50.9, 0.123, 77.7) },
	{ "min_axes",		{ TEST_FIX16_MIN, 0, 0 },		{ 0, TEST_FIX16_MIN, 0 } },
	{ "min_max",		{ TEST_FIX16_MIN, TEST_FIX16_MAX, TEST_FIX16_MIN },
				{ TEST_FIX16_MAX, TEST_FIX16_MIN, TEST_FIX16_MIN } },
};

#define TEST_CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))

static void
_print_vec3(const fix16_vec3_t *v)
{
	printf("%08lX%08lX%08lX", (unsigned long)(uint32_t)v->x, (unsigned long)(uint32_t)v->y,
	    (unsigned long)(uint32_t)v->z);
}

int
main(void)
{
	for (uint32_t i = 0; i < TEST_CASE_COUNT; i++) {
		const test_case_t * const c = &_cases[i];

		const fix16_t result = fix16_vec3_cross_mag(&c->v0, &c->v1);

		printf("%s ", c->name);
		_print_vec3(&c->v0);
		printf(" ");
		_print_vec3(&c->v1);
		printf(" %08lX\n", (unsigned long)(uint32_t)result);
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
