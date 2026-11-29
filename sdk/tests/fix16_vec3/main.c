/**
 *    Name:         main.c
 *    Description:  gamemath's fix16_vec3_normalize, fix16_vec3_normalized and fix16_vec3_length on the SH-2 (#136):
 *                  each case's vector goes through the three, and the program prints the vector and what each
 *                  gave over the master's SCI; fix16_vec3.py reads them from --sci-out and checks them against
 *                  the same vector's length and direction in floating point.
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    A line is "<case> <x><y><z> <normalize> <normalized> <length>": the vector, then the three results, as the
 *    raw fix16 words, eight hex digits each (a vector is its three words run together). The cases go from the
 *    lengths under 181, where the squared length fits fix16 and the old code was already right (the control),
 *    through the lengths around 181, 1000 and 30000 #136 names, to the ends of what fix16 holds: components of
 *    one step, the zero vector, and components near +-32768, whose length does not fit fix16.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16/fix16_vec3.h>

/* fix16's most negative value, -32768.0: not a FIX16() constant, since +32768.0 has no fix16. */
#define TEST_FIX16_MIN		((fix16_t)INT32_MIN)
/* fix16's largest value, 32767.99998. */
#define TEST_FIX16_MAX		((fix16_t)INT32_MAX)

typedef struct {
	const char *name;
	fix16_vec3_t v;
} test_case_t;

static const test_case_t _cases[] = {
	/* Under 181: the control. scene.h's short target (0, 50, 100), 111.8 long; a 3-4-5 at 50; 173.2. */
	{ "short_target",	FIX16_VEC3_INITIALIZER(0.0, 50.0, 100.0) },
	{ "len50",		FIX16_VEC3_INITIALIZER(30.0, 40.0, 0.0) },
	{ "len173",		FIX16_VEC3_INITIALIZER(100.0, -100.0, 100.0) },
	{ "len180",		FIX16_VEC3_INITIALIZER(180.0, 20.0, -5.0) },
	/* Around 181, where the squared length passes 32767. */
	{ "len181_axis",	FIX16_VEC3_INITIALIZER(181.0, 0.0, 0.0) },
	{ "len181_diag",	FIX16_VEC3_INITIALIZER(104.5, 104.5, 104.5) },
	{ "len181_xy",		FIX16_VEC3_INITIALIZER(-128.0, 128.0, 0.0) },
	{ "len182",		FIX16_VEC3_INITIALIZER(0.0, -182.0, 0.5) },
	/* scene.h's camera at (0, 100, 200) looking at the origin, 223.6: #109's measurement. */
	{ "scene_origin",	FIX16_VEC3_INITIALIZER(0.0, 100.0, 200.0) },
	/* Around 1000. */
	{ "len1000_xy",		FIX16_VEC3_INITIALIZER(600.0, -800.0, 0.0) },
	{ "len1000_diag",	FIX16_VEC3_INITIALIZER(577.35, 577.35, -577.35) },
	{ "len1000_odd",	FIX16_VEC3_INITIALIZER(-123.456, 987.654, 65.4321) },
	/* Around 30000. */
	{ "len30000_xy",	FIX16_VEC3_INITIALIZER(18000.0, 24000.0, 0.0) },
	{ "len30000_diag",	FIX16_VEC3_INITIALIZER(-17320.5, 17320.5, 17320.5) },
	{ "len30000_axis",	FIX16_VEC3_INITIALIZER(0.0, 0.0, -30000.0) },
	/* The ends: one step's components, a small odd vector, fix16's extremes (their length does not fit
	 * fix16: up to 32768 * sqrt(3)), and the zero vector. */
	{ "steps",		{ 3, -4, 0 } },
	{ "small",		FIX16_VEC3_INITIALIZER(0.001, -0.002, 0.002) },
	{ "max_diag",		{ TEST_FIX16_MAX, TEST_FIX16_MAX, TEST_FIX16_MAX } },
	{ "min_axis",		{ TEST_FIX16_MIN, 0, 0 } },
	{ "min_max",		{ TEST_FIX16_MIN, TEST_FIX16_MAX, 0 } },
	{ "zero",		{ 0, 0, 0 } },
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

		fix16_vec3_t in_place = c->v;
		fix16_vec3_normalize(&in_place);

		fix16_vec3_t copy;
		fix16_vec3_normalized(&c->v, &copy);

		const fix16_t length = fix16_vec3_length(&c->v);

		printf("%s ", c->name);
		_print_vec3(&c->v);
		printf(" ");
		_print_vec3(&in_place);
		printf(" ");
		_print_vec3(&copy);
		printf(" %08lX\n", (unsigned long)(uint32_t)length);
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
