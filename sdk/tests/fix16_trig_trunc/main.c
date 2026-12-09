/**
 *    Name:         main.c
 *    Description:  gamemath's 16-bit sine, cosine and tangent, its table read at the nearest step and its view
 *                  distance from a tangent, on the SH-2 (#576): every one of the 65536 angles through each function
 *                  and through its control, hashed by blocks and printed over the master's SCI; fix16_trig_trunc.py
 *                  works the same hashes out from the exact values and compares
 *    Version:      0.1.2
 *    Created:      08-12-2026
 *    Modified:     08-12-2026 (0.1.1: the fov sweep, math3d_view_distance_fov_calc)
 *                  09-12-2026 (0.1.2: the tan4 sweep, fix16_tan_trunc_step4, #623)
 *    Author:       Sebastian Toyos
 *
 *    A hash line is "<side> <function> <block> <hash>": side "ours" or "control", the block's BLOCK_ANGLES angles
 *    from block * BLOCK_ANGLES, the hash FNV-1a over the 32-bit words the function gave for each angle in order
 *    (two words, sine then cosine, for sincos). The functions:
 *
 *    | function | ours                                              | control                                    |
 *    |----------|---------------------------------------------------|--------------------------------------------|
 *    | sin      | fix16_sin_trunc                                   | fix16_sin, the table of 1024 steps         |
 *    | cos      | fix16_cos_trunc                                   | fix16_cos                                  |
 *    | sincos   | fix16_sincos_trunc                                | fix16_sincos                               |
 *    | sincos1  | fix16_sincos_trunc_step(a, 1), 32768 steps a turn | fix16_sincos_trunc, every angle            |
 *    | tan      | fix16_tan_trunc                                   | fix16_tan                                  |
 *    | tan4     | fix16_tan_trunc_step4                             | fix16_tan_trunc, every angle its own       |
 *    | near3    | fix16_angle_table_nearest_get(_table, 3, a)       | _table[a >> 3], the step below             |
 *    | near8    | the same with a step of 256                       | _table[a >> 8]                             |
 *    | near16   | the same with a step of a turn                    | _table[a >> 16]                            |
 *    | dist     | math3d_view_distance_tan_calc(320, tan_trunc(a))  | the quotient rounded to the nearest        |
 *    | fov      | math3d_view_distance_fov_calc(320, a, 3)          | the half of the step below, ((a >> 3) << 2) |
 *
 *    A case line is "dcase <width> <tangent> <ours> <control>" for the named distances in _dcases. The cost line,
 *    information only, is "cost <name> <CKS1-0> <ticks>": a pass of COST_CALLS calls at interrupt mask 15.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16.h>
#include <gamemath/fix16/fix16_trig.h>
#include <gamemath/fix16/fix16_trig_trunc.h>
#include <gamemath/math3d.h>

/* The turn, and the blocks the hashes cover: 16 blocks of 4096 angles. */
#define TURN_ANGLES		65536UL
#define BLOCK_ANGLES		4096UL
#define BLOCK_COUNT		(TURN_ANGLES / BLOCK_ANGLES)

/* FNV-1a over 32-bit words: the offset basis and the prime of 32 bits. */
#define FNV_OFFSET		0x811C9DC5UL
#define FNV_PRIME		0x01000193UL

/* The table the nearest steps read: one value for each step of 8 angles and the one past the last,
 * (65536 >> 3) + 1, which the larger steps read a part of. Value k is k times an odd number, so no two match. */
#define TABLE_SHIFT_MIN		3
#define TABLE_COUNT		((TURN_ANGLES >> TABLE_SHIFT_MIN) + 1UL)
#define TABLE_SCATTER		0x9E3779B1UL

/* The screen's width the dist sweep takes: TV_320x224's, 320 dots. */
#define DIST_WIDTH		320
/* The fov sweep's step: 8 angles, the half angle 4j (libsgl's slPerspective). */
#define FOV_STEP_SHIFT		3U

/* The cost: calls in a pass, at the SH-2's interrupt mask 15 (SR's I3-I0) so nothing comes between. One pass
 * must stay under one FRC wrap (cpu/perf.h): the script checks it. */
#define COST_CALLS		4096UL
#define TIMING_MASK		15U

/* The control of dist: (w / 2 << 32) / |t| rounded to the nearest instead of down, saturated the same. */
#define CONTROL_DIVIDEND_SHIFT	32

typedef enum {
	FN_SIN,
	FN_COS,
	FN_SINCOS,
	FN_SINCOS1,
	FN_TAN,
	FN_TAN4,
	FN_NEAR3,
	FN_NEAR8,
	FN_NEAR16,
	FN_DIST,
	FN_FOV,
	FN_COUNT
} function_t;

static const char * const _names[FN_COUNT] = {
	"sin", "cos", "sincos", "sincos1", "tan", "tan4", "near3", "near8", "near16", "dist", "fov"
};

typedef struct {
	int16_t width;
	uint32_t tangent;
} dcase_t;

/* The distances by name: the tangent 0, one step, 1.0, its negative, fix16's largest and smallest, the steps
 * around the saturation for 320 dots (160 << 32 over 0x140 is 2^31, past fix16's largest; over 0x141 it is under),
 * an odd width, and TV_704x480's. */
static const dcase_t _dcases[] = {
	{ 320, 0x00000000UL },
	{ 320, 0x00000001UL },
	{ 320, 0xFFFFFFFFUL },
	{ 320, 0x00010000UL },
	{ 320, 0xFFFF0000UL },
	{ 320, 0x7FFFFFFFUL },
	{ 320, 0x80000000UL },
	{ 320, 0x00000140UL },
	{ 320, 0x00000141UL },
	{ 320, 0x0000013FUL },
	{ 320, 0x000093CDUL },
	{ 321, 0x000093CDUL },
	{ 704, 0x000093CDUL },
	{ 704, 0x00008000UL },
	{ 352, 0x0001BB68UL },
};

#define DCASE_COUNT		(sizeof(_dcases) / sizeof(_dcases[0]))

static uint32_t _table[TABLE_COUNT];
static uint32_t _hash[2][FN_COUNT][BLOCK_COUNT];
static cpu_perf_t _perf;

/* Read through a volatile pointer, so that with -flto no call is worked out by the compiler from a constant. */
static volatile uint32_t _angle_base;

static uint32_t
_fnv(uint32_t h, uint32_t word)
{
	return (h ^ word) * FNV_PRIME;
}

static fix16_t
_control_dist(int16_t width, fix16_t t)
{
	const uint32_t size = (t < 0) ? (0U - (uint32_t)t) : (uint32_t)t;

	if (size == 0U) {
		return MATH3D_VIEW_DISTANCE_MAX;
	}

	const uint64_t dividend = (uint64_t)(uint32_t)(width / 2) << CONTROL_DIVIDEND_SHIFT;
	const uint64_t quotient = (dividend + (size >> 1)) / size;

	return (quotient < (uint64_t)MATH3D_VIEW_DISTANCE_MAX) ? (fix16_t)quotient : MATH3D_VIEW_DISTANCE_MAX;
}

static uint32_t
_hash_ours(function_t fn, uint32_t h, angle_t a)
{
	fix16_t s;
	fix16_t c;

	switch (fn) {
	case FN_SIN:
		return _fnv(h, (uint32_t)fix16_sin_trunc(a));
	case FN_COS:
		return _fnv(h, (uint32_t)fix16_cos_trunc(a));
	case FN_SINCOS:
		fix16_sincos_trunc(a, &s, &c);
		return _fnv(_fnv(h, (uint32_t)s), (uint32_t)c);
	case FN_SINCOS1:
		fix16_sincos_trunc_step(a, 1, &s, &c);
		return _fnv(_fnv(h, (uint32_t)s), (uint32_t)c);
	case FN_TAN:
		return _fnv(h, (uint32_t)fix16_tan_trunc(a));
	case FN_TAN4:
		return _fnv(h, (uint32_t)fix16_tan_trunc_step4(a));
	case FN_NEAR3:
		return _fnv(h, (uint32_t)fix16_angle_table_nearest_get((const fix16_t *)_table, 3, a));
	case FN_NEAR8:
		return _fnv(h, (uint32_t)fix16_angle_table_nearest_get((const fix16_t *)_table, 8, a));
	case FN_NEAR16:
		return _fnv(h, (uint32_t)fix16_angle_table_nearest_get((const fix16_t *)_table, 16, a));
	case FN_DIST:
		return _fnv(h, (uint32_t)math3d_view_distance_tan_calc(DIST_WIDTH, fix16_tan_trunc(a)));
	default:
		return _fnv(h, (uint32_t)math3d_view_distance_fov_calc(DIST_WIDTH, a, FOV_STEP_SHIFT));
	}
}

static uint32_t
_hash_control(function_t fn, uint32_t h, angle_t a)
{
	fix16_t s;
	fix16_t c;
	const uint32_t u = (uint16_t)a;

	switch (fn) {
	case FN_SIN:
		return _fnv(h, (uint32_t)fix16_sin(a));
	case FN_COS:
		return _fnv(h, (uint32_t)fix16_cos(a));
	case FN_SINCOS:
		fix16_sincos(a, &s, &c);
		return _fnv(_fnv(h, (uint32_t)s), (uint32_t)c);
	case FN_SINCOS1:
		fix16_sincos_trunc(a, &s, &c);
		return _fnv(_fnv(h, (uint32_t)s), (uint32_t)c);
	case FN_TAN:
		return _fnv(h, (uint32_t)fix16_tan(a));
	case FN_TAN4:
		return _fnv(h, (uint32_t)fix16_tan_trunc(a));
	case FN_NEAR3:
		return _fnv(h, _table[u >> 3]);
	case FN_NEAR8:
		return _fnv(h, _table[u >> 8]);
	case FN_NEAR16:
		return _fnv(h, _table[u >> 16]);
	case FN_DIST:
		return _fnv(h, (uint32_t)_control_dist(DIST_WIDTH, fix16_tan_trunc(a)));
	default:
		return _fnv(h, (uint32_t)math3d_view_distance_tan_calc(DIST_WIDTH,
		    fix16_tan_trunc((angle_t)(uint16_t)((u >> FOV_STEP_SHIFT) << (FOV_STEP_SHIFT - 1U)))));
	}
}

static void
_cost(uint32_t side, function_t fn)
{
	const uint8_t mask = cpu_intc_mask_get();
	uint32_t h = FNV_OFFSET;

	cpu_intc_mask_set(TIMING_MASK);
	cpu_perf_clear(&_perf);
	cpu_perf_start(&_perf);
	for (uint32_t i = 0; i < COST_CALLS; i++) {
		const angle_t a = (angle_t)(_angle_base + i * (TURN_ANGLES / COST_CALLS));

		h = (side == 0) ? _hash_ours(fn, h, a) : _hash_control(fn, h, a);
	}
	cpu_perf_stop(&_perf);
	cpu_intc_mask_set(mask);

	printf("cost %s_%s %u %lu %08lX\n", (side == 0) ? "ours" : "control", _names[fn], (unsigned int)_perf.clock_div,
		(unsigned long)cpu_perf_ticks_get(&_perf), (unsigned long)h);
}

int
main(void)
{
	cpu_perf_init();

	for (uint32_t k = 0; k < TABLE_COUNT; k++) {
		_table[k] = k * TABLE_SCATTER;
	}

	for (uint32_t side = 0; side < 2; side++) {
		for (uint32_t fn = 0; fn < FN_COUNT; fn++) {
			for (uint32_t b = 0; b < BLOCK_COUNT; b++) {
				uint32_t h = FNV_OFFSET;

				for (uint32_t i = 0; i < BLOCK_ANGLES; i++) {
					const angle_t a = (angle_t)(_angle_base + b * BLOCK_ANGLES + i);

					h = (side == 0) ? _hash_ours((function_t)fn, h, a) : _hash_control((function_t)fn, h, a);
				}
				_hash[side][fn][b] = h;
			}
		}
	}

	for (uint32_t side = 0; side < 2; side++) {
		for (uint32_t fn = 0; fn < FN_COUNT; fn++) {
			for (uint32_t b = 0; b < BLOCK_COUNT; b++) {
				printf("%s %s %lu %08lX\n", (side == 0) ? "ours" : "control", _names[fn], (unsigned long)b,
					(unsigned long)_hash[side][fn][b]);
			}
		}
	}

	for (uint32_t k = 0; k < DCASE_COUNT; k++) {
		const fix16_t t = (fix16_t)_dcases[k].tangent;

		printf("dcase %d %08lX %08lX %08lX\n", (int)_dcases[k].width, (unsigned long)_dcases[k].tangent,
			(unsigned long)math3d_view_distance_tan_calc(_dcases[k].width, t),
			(unsigned long)_control_dist(_dcases[k].width, t));
	}

	_cost(0, FN_SINCOS);
	_cost(1, FN_SINCOS);
	_cost(0, FN_TAN);
	_cost(1, FN_TAN);
	_cost(0, FN_TAN4);
	_cost(1, FN_TAN4);

	printf("done\n");

	while (true) {
	}

	return 0;
}
