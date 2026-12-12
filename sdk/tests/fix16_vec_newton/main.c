/**
 *    Name:         main.c
 *    Description:  gamemath's fast unit vector (#588) on the SH-2: fix16_vec3_normalized_table_newton2,
 *                  fix16_vec2_normalized_table_newton2 and their in-place forms, the exact functions and two controls
 *                  over vectors at both ends of every entry of the table's range and a sweep across fix16's range,
 *                  written to VDP2 VRAM for fix16_vec_newton.py to check against the exact unit vector; and the
 *                  cycles of one unit vector, exact against the option, in interleaved passes over the master's SCI.
 *    Version:      0.1.1
 *    Created:      08-12-2026
 *    Modified:     10-12-2026 (0.1.1: the controls scale as gamemath does since #627, by products)
 *    Author:       Sebastian Toyos
 *
 *    The vectors, in this order, each list for the 3-vector and then the 2-vector (fix16_vec_newton.py makes the same
 *    lists by the same rules and checks that the record holds them):
 *    - the edges: for every index of the table a 3-vector (8 to 95) or a 2-vector (8 to 63) reaches, the vector with
 *      the least scaled squared length S in its range and the one with the largest, S >> 21 being the index. Under
 *      index 32 (S under 2^26, 1024.0) the vector is (x, 0, 0), a component alone; from 32 on, (x, x, x) or (x, x),
 *      whose S is three or two times x^2. x is the least or the largest raw fix16 in [16.0, 32.0) whose S is in the
 *      range, found from the integer root;
 *    - the sweep: SWEEP_SCALES scales, k from 0 to 31, SWEEP_PER_SCALE vectors at each, every component a word of
 *      the LCG read as signed and shifted right by k: from components of all 32 bits (+-32768.0) to one step;
 *    - the named ends: fix16's largest and most negative components, one step, (3, -4) steps and the zero vector.
 *
 *    The record, 32-bit words in VDP2 VRAM from RECORD_OFFSET (nothing else writes VDP2 VRAM in this program): the
 *    vectors' words, for each 3-vector the input, the option (normalized), the option in place (normalize), the
 *    exact (normalized), the control with one Newton step and the control with the neighbour's table entry, three
 *    words each; for each 2-vector the same with two words each; and last, at RECORD_OFFSET itself, RECORD_MAGIC,
 *    the vector counts after it, written when every vector is.
 *
 *    The cost's line, "cost <CKS1-0>" and then each pass of TIMING_SCHEDULE as "<letter><calls>:<FRT ticks>": the
 *    exact 3-vector (x) and the option (n) over the sweep, the 2-vector's (y, m), the same over the edges (X, N, Y,
 *    M), and the baseline (e), a call that does nothing. Each pass is TIMING_REPEATS times its vectors, each call
 *    through a volatile pointer.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16/fix16_vec2.h>
#include <gamemath/fix16/fix16_vec3.h>

/* gamemath's private header, for the controls: the same reciprocal with one Newton step fewer or another table. */
#include "fix16_vec-internal.h"

/* fix16's largest and most negative values. */
#define TEST_FIX16_MAX		((fix16_t)INT32_MAX)
#define TEST_FIX16_MIN		((fix16_t)INT32_MIN)

/* The edges: indices 8 to 95 for a 3-vector, 8 to 63 for a 2-vector (S under 2^27), the shape (x, x, x) or (x, x)
 * from index 32 on, and x among the raw fix16 in [16.0, 32.0). */
#define EDGE_INDEX_END_VEC2	64U
#define EDGE_SPREAD_INDEX	32U
#define EDGE_X_MIN		0x00100000UL
#define EDGE_X_END		0x00200000UL
/* S = (n * x^2) >> 16: a fix16 square, its 16 fraction bits taken off. */
#define EDGE_SQUARE_SHIFT	16
#define EDGE_VEC3_COUNT		(2U * FIX16_VEC_NEWTON_COUNT)
#define EDGE_VEC2_COUNT		(2U * (EDGE_INDEX_END_VEC2 - FIX16_VEC_NEWTON_INDEX_FIRST))

/* The sweep's LCG: Numerical Recipes' 32-bit one (s * 1664525 + 1013904223 modulo 2^32), any full-period LCG would
 * do; SWEEP_SEED is #588. */
#define SWEEP_LCG_MUL		1664525UL
#define SWEEP_LCG_ADD		1013904223UL
#define SWEEP_SEED		588UL
#define SWEEP_SCALES		32U
#define SWEEP_PER_SCALE		8U
#define SWEEP_COUNT		(SWEEP_SCALES * SWEEP_PER_SCALE)

#define NAMED_VEC3_COUNT	7U
#define NAMED_VEC2_COUNT	7U

#define VEC3_COUNT		(EDGE_VEC3_COUNT + SWEEP_COUNT + NAMED_VEC3_COUNT)
#define VEC2_COUNT		(EDGE_VEC2_COUNT + SWEEP_COUNT + NAMED_VEC2_COUNT)

/* The record: in VDP2 VRAM's first bank, which this program leaves alone. RECORD_MAGIC is "588N". */
#define RECORD_OFFSET		0x00000UL
#define RECORD_MAGIC		0x3538384EUL
#define RECORD_HEADER_WORDS	4U
#define RECORD_VEC3_WORDS	(6U * 3U)
#define RECORD_VEC2_WORDS	(6U * 2U)

/* Passes for the cost, in TIMING_SCHEDULE's order: the baseline, then each pair of the exact and the option in both
 * orders, xnnx nxxn: the 3-vector's (x, n) and the 2-vector's (y, m) over the sweep, every scale of fix16, then
 * the same over the edges (X, N, Y, M), vectors already in [16.0, 32.0), whose scale moves nothing; and the
 * baseline again. Each pass runs its vectors TIMING_REPEATS times; the script reads the passes pair by pair.
 * cpu_perf counts one FRC wrap in an interval at mask 15 and loses the ones after it (cpu/perf.h), so a pass must
 * take under one wrap's 65536 ticks: the script checks that it does. */
#define TIMING_SCHEDULE		"exnnxnxxnymmymyymXNNXNXXNYMMYMYYMe"
#define TIMING_PASSES		(sizeof(TIMING_SCHEDULE) - 1)
#define TIMING_REPEATS		2UL
/* The SH-2's interrupt mask that holds off every interrupt during a pass (SR's I3-I0 at 15). */
#define TIMING_MASK		15U

typedef void (*vec3_function_t)(const fix16_vec3_t * __restrict, fix16_vec3_t * __restrict);
typedef void (*vec2_function_t)(const fix16_vec2_t * __restrict, fix16_vec2_t * __restrict);

static fix16_vec3_t _vec3[VEC3_COUNT];
static fix16_vec2_t _vec2[VEC2_COUNT];
static fix16_vec3_t _vec3_out[VEC3_COUNT];
static fix16_vec2_t _vec2_out[VEC2_COUNT];
static int32_t _neighbour_table[FIX16_VEC_NEWTON_COUNT];
static cpu_perf_t _perf[TIMING_PASSES];
static uint32_t _lcg;

/* The integer root of a 64-bit value, bit by bit: only to find the edges' x. */
static uint32_t
_isqrt64(uint64_t value)
{
	uint64_t root = 0;
	uint64_t bit = (uint64_t)1 << 62;

	while (bit > value) {
		bit >>= 2;
	}

	while (bit != 0) {
		if (value >= (root + bit)) {
			value -= root + bit;
			root = (root >> 1) + bit;
		} else {
			root >>= 1;
		}
		bit >>= 2;
	}

	return (uint32_t)root;
}

static uint32_t
_edge_sqr(uint32_t n, uint32_t x)
{
	return (uint32_t)(((uint64_t)n * x * x) >> EDGE_SQUARE_SHIFT);
}

/* The least x whose S = (n * x^2) >> 16 is lo or more, and the largest whose S is under hi. */
static void
_edge_x(uint32_t n, uint32_t lo, uint32_t hi, uint32_t *x_lo, uint32_t *x_hi)
{
	uint32_t x = _isqrt64((((uint64_t)lo << EDGE_SQUARE_SHIFT) + n - 1) / n);

	while (_edge_sqr(n, x) < lo) {
		x++;
	}
	while ((x > EDGE_X_MIN) && (_edge_sqr(n, x - 1) >= lo)) {
		x--;
	}
	*x_lo = x;

	x = _isqrt64((((uint64_t)hi << EDGE_SQUARE_SHIFT) - 1) / n);
	while (_edge_sqr(n, x) >= hi) {
		x--;
	}
	while (((x + 1) < EDGE_X_END) && (_edge_sqr(n, x + 1) < hi)) {
		x++;
	}
	*x_hi = x;
}

static fix16_t
_lcg_next(void)
{
	_lcg = (_lcg * SWEEP_LCG_MUL) + SWEEP_LCG_ADD;

	return (fix16_t)_lcg;
}

static void
_vectors_build(void)
{
	uint32_t i3 = 0;
	uint32_t i2 = 0;

	for (uint32_t index = FIX16_VEC_NEWTON_INDEX_FIRST; index < FIX16_VEC_NEWTON_INDEX_END; index++) {
		const uint32_t lo = index << FIX16_VEC_NEWTON_INDEX_SHIFT;
		const uint32_t hi = (index + 1) << FIX16_VEC_NEWTON_INDEX_SHIFT;
		const bool spread = (index >= EDGE_SPREAD_INDEX);
		uint32_t x[2];

		_edge_x(spread ? 3U : 1U, lo, hi, &x[0], &x[1]);
		for (uint32_t e = 0; e < 2; e++) {
			const fix16_t c = (fix16_t)x[e];

			_vec3[i3++] = (fix16_vec3_t){ .x = c, .y = (spread ? c : 0), .z = (spread ? c : 0) };
		}

		if (index < EDGE_INDEX_END_VEC2) {
			_edge_x(spread ? 2U : 1U, lo, hi, &x[0], &x[1]);
			for (uint32_t e = 0; e < 2; e++) {
				const fix16_t c = (fix16_t)x[e];

				_vec2[i2++] = (fix16_vec2_t){ .x = c, .y = (spread ? c : 0) };
			}
		}
	}

	_lcg = SWEEP_SEED;
	for (uint32_t k = 0; k < SWEEP_SCALES; k++) {
		for (uint32_t j = 0; j < SWEEP_PER_SCALE; j++) {
			const fix16_t x = _lcg_next() >> k;
			const fix16_t y = _lcg_next() >> k;
			const fix16_t z = _lcg_next() >> k;

			_vec3[i3++] = (fix16_vec3_t){ .x = x, .y = y, .z = z };
		}
	}
	for (uint32_t k = 0; k < SWEEP_SCALES; k++) {
		for (uint32_t j = 0; j < SWEEP_PER_SCALE; j++) {
			const fix16_t x = _lcg_next() >> k;
			const fix16_t y = _lcg_next() >> k;

			_vec2[i2++] = (fix16_vec2_t){ .x = x, .y = y };
		}
	}

	_vec3[i3++] = (fix16_vec3_t){ TEST_FIX16_MAX, TEST_FIX16_MAX, TEST_FIX16_MAX };
	_vec3[i3++] = (fix16_vec3_t){ TEST_FIX16_MIN, 0, 0 };
	_vec3[i3++] = (fix16_vec3_t){ TEST_FIX16_MIN, TEST_FIX16_MAX, 0 };
	_vec3[i3++] = (fix16_vec3_t){ 1, 0, 0 };
	_vec3[i3++] = (fix16_vec3_t){ 0, 0, -1 };
	_vec3[i3++] = (fix16_vec3_t){ 3, -4, 0 };
	_vec3[i3++] = (fix16_vec3_t){ 0, 0, 0 };

	_vec2[i2++] = (fix16_vec2_t){ TEST_FIX16_MAX, TEST_FIX16_MAX };
	_vec2[i2++] = (fix16_vec2_t){ TEST_FIX16_MIN, 0 };
	_vec2[i2++] = (fix16_vec2_t){ TEST_FIX16_MIN, TEST_FIX16_MIN };
	_vec2[i2++] = (fix16_vec2_t){ 1, 0 };
	_vec2[i2++] = (fix16_vec2_t){ 0, -1 };
	_vec2[i2++] = (fix16_vec2_t){ 3, -4 };
	_vec2[i2++] = (fix16_vec2_t){ 0, 0 };
}

/* The controls: the option's own steps (fix16_vec3.c's _vec3_unit_table_newton2, fix16_vec2.c's
 * _vec2_unit_table_newton2) with the reciprocal from `table` and `steps`. */
static int32_t
_control_reciprocal(fix16_t sqr_length, const int32_t *table, uint32_t steps)
{
	return __fix16_vec_reciprocal_newton(sqr_length, table, steps);
}

static void __attribute__ ((__noinline__))
_control_vec3(const fix16_vec3_t *v0, fix16_vec3_t *result, const int32_t *table, uint32_t steps)
{
	uint32_t largest = __fix16_vec_magnitude(v0->x);
	const uint32_t y = __fix16_vec_magnitude(v0->y);
	const uint32_t z = __fix16_vec_magnitude(v0->z);

	if (y > largest) {
		largest = y;
	}
	if (z > largest) {
		largest = z;
	}
	if (largest == 0) {
		*result = (fix16_vec3_t){ 0, 0, 0 };
		return;
	}

	const __fix16_vec_scale_t scale = __fix16_vec_scale_get(largest);
	fix16_vec3_t scaled = *v0;

	if (scale.direction == FIX16_VEC_SCALE_DOWN) {
		scaled.x = __fix16_vec_scaled_down(v0->x, scale.complement);
		scaled.y = __fix16_vec_scaled_down(v0->y, scale.complement);
		scaled.z = __fix16_vec_scaled_down(v0->z, scale.complement);
	} else if (scale.direction == FIX16_VEC_SCALE_UP) {
		scaled.x = __fix16_vec_scaled_up(v0->x, scale.power);
		scaled.y = __fix16_vec_scaled_up(v0->y, scale.power);
		scaled.z = __fix16_vec_scaled_up(v0->z, scale.power);
	}
	const int32_t reciprocal = _control_reciprocal(fix16_vec3_sqr_length(&scaled), table, steps);

	result->x = __fix16_vec_unit_component(scaled.x, reciprocal);
	result->y = __fix16_vec_unit_component(scaled.y, reciprocal);
	result->z = __fix16_vec_unit_component(scaled.z, reciprocal);
}

static void __attribute__ ((__noinline__))
_control_vec2(const fix16_vec2_t *v0, fix16_vec2_t *result, const int32_t *table, uint32_t steps)
{
	uint32_t largest = __fix16_vec_magnitude(v0->x);
	const uint32_t y = __fix16_vec_magnitude(v0->y);

	if (y > largest) {
		largest = y;
	}
	if (largest == 0) {
		*result = (fix16_vec2_t){ 0, 0 };
		return;
	}

	const __fix16_vec_scale_t scale = __fix16_vec_scale_get(largest);
	fix16_vec2_t scaled = *v0;

	if (scale.direction == FIX16_VEC_SCALE_DOWN) {
		scaled.x = __fix16_vec_scaled_down(v0->x, scale.complement);
		scaled.y = __fix16_vec_scaled_down(v0->y, scale.complement);
	} else if (scale.direction == FIX16_VEC_SCALE_UP) {
		scaled.x = __fix16_vec_scaled_up(v0->x, scale.power);
		scaled.y = __fix16_vec_scaled_up(v0->y, scale.power);
	}
	const int32_t reciprocal = _control_reciprocal(fix16_vec2_sqr_length(&scaled), table, steps);

	result->x = __fix16_vec_unit_component(scaled.x, reciprocal);
	result->y = __fix16_vec_unit_component(scaled.y, reciprocal);
}

/* The baseline: a call that does nothing, so the cost of the call through the pointer and of the loop can be taken
 * out of the others (a 2-vector's call takes the same two pointers). */
static void __attribute__ ((__noinline__))
_empty_vec3(const fix16_vec3_t * __restrict v0, fix16_vec3_t * __restrict result)
{
	(void)v0;
	(void)result;
}

/* Each function through a volatile pointer: with -flto it could be inlined into the loop or worked out from
 * constants, and neither the check nor the cost would then be the call a program makes. */
static vec3_function_t volatile _vec3_option = fix16_vec3_normalized_table_newton2;
static vec3_function_t volatile _vec3_exact = fix16_vec3_normalized;
static vec2_function_t volatile _vec2_option = fix16_vec2_normalized_table_newton2;
static vec2_function_t volatile _vec2_exact = fix16_vec2_normalized;
static vec3_function_t volatile _vec3_empty = _empty_vec3;
static uint32_t _calls[TIMING_PASSES];

static volatile uint32_t *_record;
static uint32_t _record_at;

static void
_record_word(fix16_t word)
{
	_record[_record_at++] = (uint32_t)word;
}

static void
_record_vec3(const fix16_vec3_t *v)
{
	_record_word(v->x);
	_record_word(v->y);
	_record_word(v->z);
}

static void
_record_vec2(const fix16_vec2_t *v)
{
	_record_word(v->x);
	_record_word(v->y);
}

static void
_timed_pass(uint32_t pass)
{
	const char kind = TIMING_SCHEDULE[pass];
	vec3_function_t vec3_function = NULL;
	vec2_function_t vec2_function = NULL;
	const fix16_vec3_t *vec3 = &_vec3[EDGE_VEC3_COUNT];
	const fix16_vec2_t *vec2 = &_vec2[EDGE_VEC2_COUNT];
	uint32_t count = SWEEP_COUNT;

	switch (kind) {
	case 'x': vec3_function = _vec3_exact; break;
	case 'n': vec3_function = _vec3_option; break;
	case 'X': vec3_function = _vec3_exact; vec3 = _vec3; count = EDGE_VEC3_COUNT; break;
	case 'N': vec3_function = _vec3_option; vec3 = _vec3; count = EDGE_VEC3_COUNT; break;
	case 'y': vec2_function = _vec2_exact; break;
	case 'm': vec2_function = _vec2_option; break;
	case 'Y': vec2_function = _vec2_exact; vec2 = _vec2; count = EDGE_VEC2_COUNT; break;
	case 'M': vec2_function = _vec2_option; vec2 = _vec2; count = EDGE_VEC2_COUNT; break;
	default: vec3_function = _vec3_empty; break;
	}
	_calls[pass] = count * TIMING_REPEATS;

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(TIMING_MASK);
	cpu_perf_clear(&_perf[pass]);
	cpu_perf_start(&_perf[pass]);
	for (uint32_t r = 0; r < TIMING_REPEATS; r++) {
		if (vec3_function != NULL) {
			for (uint32_t i = 0; i < count; i++) {
				vec3_function(&vec3[i], &_vec3_out[i]);
			}
		} else {
			for (uint32_t i = 0; i < count; i++) {
				vec2_function(&vec2[i], &_vec2_out[i]);
			}
		}
	}
	cpu_perf_stop(&_perf[pass]);
	cpu_intc_mask_set(mask);
}

int
main(void)
{
	cpu_perf_init();

	_vectors_build();

	/* The neighbour's entry: entries swapped by pairs, index 8 with 9, 10 with 11 and so on to 94 with 95. */
	for (uint32_t k = 0; k < FIX16_VEC_NEWTON_COUNT; k++) {
		_neighbour_table[k] = __fix16_vec_newton_table[k ^ 1U];
	}

	_record = (volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + RECORD_OFFSET);
	_record_at = RECORD_HEADER_WORDS;

	for (uint32_t i = 0; i < VEC3_COUNT; i++) {
		fix16_vec3_t out;

		_record_vec3(&_vec3[i]);
		_vec3_option(&_vec3[i], &out);
		_record_vec3(&out);
		out = _vec3[i];
		fix16_vec3_normalize_table_newton2(&out);
		_record_vec3(&out);
		_vec3_exact(&_vec3[i], &out);
		_record_vec3(&out);
		_control_vec3(&_vec3[i], &out, __fix16_vec_newton_table, FIX16_VEC_NEWTON_STEPS - 1U);
		_record_vec3(&out);
		_control_vec3(&_vec3[i], &out, _neighbour_table, FIX16_VEC_NEWTON_STEPS);
		_record_vec3(&out);
	}

	for (uint32_t i = 0; i < VEC2_COUNT; i++) {
		fix16_vec2_t out;

		_record_vec2(&_vec2[i]);
		_vec2_option(&_vec2[i], &out);
		_record_vec2(&out);
		out = _vec2[i];
		fix16_vec2_normalize_table_newton2(&out);
		_record_vec2(&out);
		_vec2_exact(&_vec2[i], &out);
		_record_vec2(&out);
		_control_vec2(&_vec2[i], &out, __fix16_vec_newton_table, FIX16_VEC_NEWTON_STEPS - 1U);
		_record_vec2(&out);
		_control_vec2(&_vec2[i], &out, _neighbour_table, FIX16_VEC_NEWTON_STEPS);
		_record_vec2(&out);
	}

	_record[1] = VEC3_COUNT;
	_record[2] = VEC2_COUNT;
	_record[3] = _record_at;
	_record[0] = RECORD_MAGIC;

	for (uint32_t p = 0; p < TIMING_PASSES; p++) {
		_timed_pass(p);
	}

	printf("cost %u", (unsigned int)_perf[0].clock_div);
	for (uint32_t p = 0; p < TIMING_PASSES; p++) {
		printf(" %c%lu:%lu", TIMING_SCHEDULE[p], (unsigned long)_calls[p],
		    (unsigned long)cpu_perf_ticks_get(&_perf[p]));
	}
	printf("\n");

	printf("done\n");

	while (true) {
	}

	return 0;
}
