/**
 *    Name:         main.c
 *    Description:  gamemath's fix16_vec3_cross on the SH-2 (#338): each case's pair of vectors goes through the
 *                  SDK's function and through the control, libyaul's code as it was before #338, and the program
 *                  prints the pair and both results over the master's SCI, and the FRT ticks of passes of each;
 *                  fix16_vec3_cross.py reads them from --sci-out and checks each component against the exact one
 *                  worked out in integer math.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    A case's line is "<case> <v0> <v1> <sdk> <control>": the vectors and the two cross products as raw fix16
 *    words, eight hex digits each, a vector's three run together. The cases go from cross products of whole steps,
 *    where libyaul's code was already right (the control's passing part), through parts of a step and half-step
 *    ties of both signs, to the edges of fix16 (32767.99998 and -32768.0, a half step past each) and past them, up
 *    to components of +-32768. The cost's line is "cost <calls> <CKS1-0>" and then, for each of TIMING_PASSES
 *    passes, "<s|c|e><ticks>": the pass's function (the SDK's, the control or the empty baseline) and its ticks. The
 *    SDK's and the control's passes alternate which goes first, so each takes every position (the measurement
 *    method's counterbalancing).
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16/fix16_vec3.h>

/* fix16's most negative value, -32768.0: not a FIX16() constant, since +32768.0 has no fix16. */
#define TEST_FIX16_MIN		((fix16_t)INT32_MIN)
/* fix16's largest value, 32767.99998. */
#define TEST_FIX16_MAX		((fix16_t)INT32_MAX)
/* One step, 2^-16, and 1.0, as raw words. */
#define TEST_STEP		((fix16_t)1)
#define TEST_ONE		((fix16_t)0x00010000)
/* Half a step's product: 0.5 (32768 steps) times one step is 2^15 units of 2^-32, half a step. */
#define TEST_HALF		((fix16_t)0x00008000)
/* 1.5 steps' product: 1.5 (98304 steps) times one step. */
#define TEST_ONE_HALF		((fix16_t)0x00018000)
/* 0.3 and 0.7 steps' products: 0.3 is 19661 steps (0.30000305), 0.7 is 45875 (0.69999695), times one step. */
#define TEST_THREE_TENTHS	((fix16_t)19661)
#define TEST_SEVEN_TENTHS	((fix16_t)45875)

/* The top edge: 2^47 - 2^15 units (2^31 - 0.5 steps) is 2^15 * (2^16 - 1) * (2^16 + 1), so TEST_TOP_A (32767.5)
 * times TEST_TOP_B (1.0000153) is it exactly: a tie, which rounds away from zero to 2^31 steps, past fix16's
 * largest. One unit less (TEST_TOP_A * TEST_TOP_B - 1 * 1) rounds to 2^31 - 1, the largest itself. */
#define TEST_TOP_A		((fix16_t)2147450880)
#define TEST_TOP_B		((fix16_t)65537)
/* The bottom edge: 2^47 + 2^15 units (2^31 + 0.5 steps) is 2^15 * 641 * 6700417 (2^32 + 1 = 641 * 6700417), so
 * TEST_BOTTOM_A (320.5) times -TEST_BOTTOM_B (-102.24) is -(2^31 + 0.5) steps: a tie past -32768.0, which rounds
 * away from zero, past fix16; one unit more rounds to -2^31, -32768.0 itself. */
#define TEST_BOTTOM_A		((fix16_t)21004288)
#define TEST_BOTTOM_B		((fix16_t)6700417)

/* Passes over every case for the cost, in TIMING_SCHEDULE's order: the baseline (e), then pairs of the SDK's
 * function (s) and the control (c), each first in every other pair, and the baseline again. The first passes may
 * find the code and the cases out of the cache; the script reports the last of each. Each pass runs the cases
 * TIMING_REPEATS times. cpu_perf counts one FRC wrap in an interval at mask 15 and loses the ones after it
 * (cpu/perf.h), so a pass must take under one wrap's 65536 ticks: the script checks that it does. */
#define TIMING_SDK		's'
#define TIMING_CONTROL		'c'
#define TIMING_EMPTY		'e'
#define TIMING_SCHEDULE		"esccssccse"
#define TIMING_PASSES		(sizeof(TIMING_SCHEDULE) - 1)
#define TIMING_REPEATS		16UL
/* The SH-2's interrupt mask that holds off every interrupt during a pass (SR's I3-I0 at 15). */
#define TIMING_MASK		15U

typedef struct {
	const char *name;
	fix16_vec3_t v0;
	fix16_vec3_t v1;
} test_case_t;

static const test_case_t _cases[] = {
	/* Whole steps, inside fix16: libyaul's code was right here too, the control's passing part. */
	{ "axes",		{ TEST_ONE, 0, 0 },			{ 0, TEST_ONE, 0 } },
	{ "axes_swapped",	{ 0, TEST_ONE, 0 },			{ TEST_ONE, 0, 0 } },
	{ "header_example",	FIX16_VEC3_INITIALIZER(1.5, 0.0, 0.0),	FIX16_VEC3_INITIALIZER(0.0, 2.25, 0.0) },
	{ "zero",		{ 0, 0, 0 },				FIX16_VEC3_INITIALIZER(5.0, 6.0, 7.0) },
	{ "parallel",		FIX16_VEC3_INITIALIZER(2.0, -3.0, 4.0),	FIX16_VEC3_INITIALIZER(-4.0, 6.0, -8.0) },
	{ "ints",		FIX16_VEC3_INITIALIZER(3.0, -7.0, 11.0),	FIX16_VEC3_INITIALIZER(-13.0, 17.0, 19.0) },
	/* Products past fix16 (40000 and more), the components inside it and whole steps: fix16_mul's products
	 * wrap modulo 2^32 steps and their difference is still right, as #303 measured. */
	{ "wrap100",		FIX16_VEC3_INITIALIZER(200.0, 200.5, 0.0),	FIX16_VEC3_INITIALIZER(200.0, 200.0, 0.0) },
	{ "min_parallel",	{ TEST_FIX16_MIN, TEST_FIX16_MIN, TEST_FIX16_MIN },
				{ TEST_FIX16_MIN, TEST_FIX16_MIN, TEST_FIX16_MIN } },
	/* Parts of a step: each product cut down to its step put libyaul's components up to a step off. */
	{ "odd_mid",		FIX16_VEC3_INITIALIZER(1.234, -5.678, 9.012),
				FIX16_VEC3_INITIALIZER(-3.21, 6.54, 0.987) },
	{ "odd_mid_swapped",	FIX16_VEC3_INITIALIZER(-3.21, 6.54, 0.987),
				FIX16_VEC3_INITIALIZER(1.234, -5.678, 9.012) },
	{ "odd_98",		FIX16_VEC3_INITIALIZER(1.23456, 7.89012, -3.45678),
				FIX16_VEC3_INITIALIZER(9.87654, -2.34567, 5.67891) },
	/* math3d_lookat's two crosses: up (0, 1, 0) x forward, a unit vector, then forward x right. */
	{ "lookat_right",	FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0),
				FIX16_VEC3_INITIALIZER(0.4472136, -0.2672612, -0.8535534) },
	{ "lookat_up",		FIX16_VEC3_INITIALIZER(0.4472136, -0.2672612, -0.8535534),
				FIX16_VEC3_INITIALIZER(-0.8854377, 0.0, -0.4639358) },
	{ "near_parallel",	FIX16_VEC3_INITIALIZER(1234.567, 0.0123, -0.0456),
				FIX16_VEC3_INITIALIZER(1234.5, 0.0124, -0.0455) },
	{ "wrap_huge",		FIX16_VEC3_INITIALIZER(30000.123, -20000.456, 10000.789),
				FIX16_VEC3_INITIALIZER(30000.124, -20000.455, 10000.79) },
	/* Under a step: 0.3 and 0.7 of a step, of both signs. */
	{ "tenths",		{ TEST_THREE_TENTHS, TEST_SEVEN_TENTHS, 0 },	{ TEST_STEP, TEST_STEP, TEST_STEP } },
	{ "tenths_swapped",	{ TEST_STEP, TEST_STEP, TEST_STEP },	{ TEST_THREE_TENTHS, TEST_SEVEN_TENTHS, 0 } },
	/* Half-step ties, rounded away from zero: +0.5 and -0.5 steps, +1.5 and -1.5. */
	{ "tie_half",		{ TEST_HALF, 0, 0 },			{ 0, TEST_STEP, 0 } },
	{ "tie_half_swapped",	{ 0, TEST_STEP, 0 },			{ TEST_HALF, 0, 0 } },
	{ "tie_one_half",	{ TEST_ONE_HALF, 0, 0 },		{ 0, TEST_STEP, 0 } },
	{ "tie_one_half_swapped", { 0, TEST_STEP, 0 },			{ TEST_ONE_HALF, 0, 0 } },
	/* The top of fix16: 32767.99998 exactly, then a half step under 32768.0 and the unit under it. */
	{ "top_exact",		{ TEST_ONE, 0, 0 },			{ 0, TEST_FIX16_MAX, 0 } },
	{ "top_tie_past",	{ TEST_TOP_A, 0, 0 },			{ 0, TEST_TOP_B, 0 } },
	{ "top_tie_in",		{ TEST_TOP_A, TEST_STEP, 0 },		{ TEST_STEP, TEST_TOP_B, 0 } },
	/* The bottom: -32768.0 exactly, then a half step under it and the unit over it. */
	{ "bottom_exact",	{ TEST_ONE, 0, 0 },			{ 0, TEST_FIX16_MIN, 0 } },
	{ "bottom_tie_past",	{ TEST_BOTTOM_A, 0, 0 },		{ 0, -TEST_BOTTOM_B, 0 } },
	{ "bottom_tie_in",	{ TEST_BOTTOM_A, TEST_STEP, 0 },	{ -TEST_STEP, -TEST_BOTTOM_B, 0 } },
	/* -1.0 times -32768.0 is 32768.0, one step past fix16: fix16_mul wraps it to -32768.0. */
	{ "min_by_neg_one",	{ -TEST_ONE, 0, 0 },			{ 0, TEST_FIX16_MIN, 0 } },
	/* Past fix16, both signs, up to its extremes. */
	{ "past_200",		FIX16_VEC3_INITIALIZER(200.0, 0.0, 0.0),	FIX16_VEC3_INITIALIZER(0.0, 200.0, 0.0) },
	{ "past_200_neg",	FIX16_VEC3_INITIALIZER(200.0, 0.0, 0.0),	FIX16_VEC3_INITIALIZER(0.0, -200.0, 0.0) },
	{ "past_odd",		FIX16_VEC3_INITIALIZER(-2000.0625, 1999.9375, 0.001),
				FIX16_VEC3_INITIALIZER(2000.0, 2000.0, -0.002) },
	{ "min_axes",		{ TEST_FIX16_MIN, 0, 0 },		{ 0, TEST_FIX16_MIN, 0 } },
	{ "min_max",		{ TEST_FIX16_MIN, TEST_FIX16_MAX, TEST_FIX16_MIN },
				{ TEST_FIX16_MAX, TEST_FIX16_MIN, TEST_FIX16_MIN } },
	{ "max_mixed",		{ TEST_FIX16_MAX, TEST_FIX16_MIN, TEST_FIX16_MAX },
				{ TEST_FIX16_MIN, TEST_FIX16_MIN, TEST_FIX16_MAX } },
};

#define CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))

typedef void (*cross_function_t)(const fix16_vec3_t * __restrict, const fix16_vec3_t * __restrict,
    fix16_vec3_t * __restrict);

/* The control: libyaul's fix16_vec3_cross as Janus had it before #338, word for word. Not inlined, so it is called
 * as the SDK's is. */
static void __attribute__ ((__noinline__))
_control_cross(const fix16_vec3_t * const __restrict v0, const fix16_vec3_t * const __restrict v1,
    fix16_vec3_t * __restrict result)
{
	result->x = fix16_mul(v0->y, v1->z) - fix16_mul(v0->z, v1->y);
	result->y = fix16_mul(v0->z, v1->x) - fix16_mul(v0->x, v1->z);
	result->z = fix16_mul(v0->x, v1->y) - fix16_mul(v0->y, v1->x);
}

/* The baseline: a call that does nothing, so the cost of the call through the pointer and of the loop can be taken
 * out of the other two. */
static void __attribute__ ((__noinline__))
_empty_cross(const fix16_vec3_t * const __restrict v0, const fix16_vec3_t * const __restrict v1,
    fix16_vec3_t * __restrict result)
{
	(void)v0;
	(void)v1;
	(void)result;
}

/* Not const, and each function is called through a volatile pointer: with -flto the SDK's could be inlined into
 * the loop or worked out from constants, and neither the check nor the cost would then be the call a program
 * makes. */
static fix16_vec3_t _v0[CASE_COUNT];
static fix16_vec3_t _v1[CASE_COUNT];
static fix16_vec3_t _sdk[CASE_COUNT];
static fix16_vec3_t _control[CASE_COUNT];
static fix16_vec3_t _scratch[CASE_COUNT];
static cpu_perf_t _perf[TIMING_PASSES];

static cross_function_t volatile _sdk_function = fix16_vec3_cross;
static cross_function_t volatile _control_function = _control_cross;
static cross_function_t volatile _empty_function = _empty_cross;

static void
_run(cross_function_t function, fix16_vec3_t *results)
{
	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		function(&_v0[i], &_v1[i], &results[i]);
	}
}

static void
_timed_pass(uint32_t pass)
{
	const cross_function_t function = ((TIMING_SCHEDULE[pass] == TIMING_SDK) ? _sdk_function :
	    ((TIMING_SCHEDULE[pass] == TIMING_CONTROL) ? _control_function : _empty_function));
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(TIMING_MASK);
	cpu_perf_clear(&_perf[pass]);
	cpu_perf_start(&_perf[pass]);
	for (uint32_t r = 0; r < TIMING_REPEATS; r++) {
		_run(function, _scratch);
	}
	cpu_perf_stop(&_perf[pass]);
	cpu_intc_mask_set(mask);
}

static void
_print_vec3(const fix16_vec3_t *v)
{
	printf("%08lX%08lX%08lX", (unsigned long)(uint32_t)v->x, (unsigned long)(uint32_t)v->y,
	    (unsigned long)(uint32_t)v->z);
}

int
main(void)
{
	cpu_perf_init();

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		_v0[i] = _cases[i].v0;
		_v1[i] = _cases[i].v1;
	}

	_run(_sdk_function, _sdk);
	_run(_control_function, _control);

	for (uint32_t p = 0; p < TIMING_PASSES; p++) {
		_timed_pass(p);
	}

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		printf("%s ", _cases[i].name);
		_print_vec3(&_v0[i]);
		printf(" ");
		_print_vec3(&_v1[i]);
		printf(" ");
		_print_vec3(&_sdk[i]);
		printf(" ");
		_print_vec3(&_control[i]);
		printf("\n");
	}

	printf("cost %lu %u", (unsigned long)(CASE_COUNT * TIMING_REPEATS), (unsigned int)_perf[0].clock_div);
	for (uint32_t p = 0; p < TIMING_PASSES; p++) {
		printf(" %c%lu", TIMING_SCHEDULE[p], (unsigned long)cpu_perf_ticks_get(&_perf[p]));
	}
	printf("\n");

	printf("done\n");

	while (true) {
	}

	return 0;
}
