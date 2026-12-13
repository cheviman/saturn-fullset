/**
 *    Name:         main.c
 *    Description:  gamemath's fix16_atan2 on the SH-2 (#735): the angle of every point of a walk around a square,
 *                  of points of every size from a known sequence and of named edge cases, printed over the master's
 *                  SCI, and the FRT ticks a pass of calls takes; fix16_atan2.py works the same points out and checks
 *                  each angle against Python's math.atan2.
 *    Version:      0.1.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The points, in this order (fix16_atan2.py builds the same list):
 *    - the named cases, _named: the origin, the axes, the corners of fix16's range, equal sizes and the smallest
 *      ratios;
 *    - WALK_COUNT points around the square of half-side WALK_HALF, from (WALK_HALF, -WALK_HALF) up the right side
 *      and on anticlockwise, a step of WALK_HALF * 8 / WALK_COUNT apart: every angle of the circle, at ratios that
 *      go through every value the table's steps fall between;
 *    - SEQUENCE_COUNT points from the generator x' = x * 1664525 + 1013904223 modulo 2^32 (Numerical Recipes'
 *      constants) from SEQUENCE_SEED: three draws a point, y's word, x's word and one whose top bits shift each
 *      right (arithmetically) by 0 to 31, so the sizes go from fix16's largest to one step.
 *    Lines: "inputs <count> <hash>", the hash h = h * 31 + y, then h * 31 + x, over every point in order (so the
 *    script knows the disc took the same points); "a <first index> <angle>..." with ANGLES_A_LINE angles, four hex
 *    digits each (the angle's 16 bits); "cost <calls> <CKS1-0> <ticks of each atan2 pass> / <ticks of each empty
 *    pass>", the empty passes calling a function that returns 0, so the difference is fix16_atan2's own.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16.h>

/* The walk: WALK_COUNT points around a square of half-side WALK_HALF (about 10.24), WALK_STEP apart. WALK_HALF is a
 * multiple of WALK_COUNT / 8 so the step is whole, and not a round number so the ratios aren't either. */
#define WALK_COUNT		2048UL
#define WALK_HALF		0x000A3D00L
#define WALK_STEP		((WALK_HALF * 8L) / (int32_t)WALK_COUNT)
/* The sequence: SEQUENCE_COUNT points from a linear congruential generator (Numerical Recipes, 2nd ed., 7.1). */
#define SEQUENCE_COUNT		2048UL
#define SEQUENCE_SEED		0x13572468UL
#define SEQUENCE_MUL		1664525UL
#define SEQUENCE_ADD		1013904223UL
/* The shifts' draw: its top five bits shift y, the five under them shift x. */
#define SEQUENCE_Y_SHIFT_AT	27U
#define SEQUENCE_X_SHIFT_AT	22U
#define SEQUENCE_SHIFT_MASK	0x1FUL
/* The hash of the points: h * HASH_MUL + word. */
#define HASH_MUL		31UL
#define ANGLES_A_LINE		64UL

/* The cost: TIMING_PASSES passes over TIMING_COUNT points, each timed alone with the FRT (cpu_perf) at interrupt
 * mask 15; the script reports the last (the first may find the code out of the cache). A pass must take under one
 * FRC wrap, 65536 ticks (cpu/perf.h): the script checks that it does. */
#define TIMING_PASSES		4UL
#define TIMING_COUNT		1024UL
#define TIMING_MASK		15U

typedef struct {
	uint32_t y;
	uint32_t x;
} point_t;

static const point_t _named[] = {
	{ 0x00000000UL, 0x00000000UL },	/* the origin: 0 */
	{ 0x00000000UL, 0x00000001UL },
	{ 0x00000000UL, 0xFFFFFFFFUL },	/* a half turn */
	{ 0x00000001UL, 0x00000000UL },
	{ 0xFFFFFFFFUL, 0x00000000UL },
	{ 0x00000000UL, 0x80000000UL },	/* fix16's most negative, whose size doesn't fit a signed word */
	{ 0x80000000UL, 0x00000000UL },
	{ 0x80000000UL, 0x80000000UL },
	{ 0x7FFFFFFFUL, 0x7FFFFFFFUL },
	{ 0x7FFFFFFFUL, 0x80000000UL },
	{ 0x80000000UL, 0x7FFFFFFFUL },
	{ 0x00000001UL, 0x7FFFFFFFUL },	/* the smallest ratio */
	{ 0x7FFFFFFFUL, 0x00000001UL },
	{ 0xFFFFFFFFUL, 0x80000000UL },
	{ 0x00000001UL, 0x00000001UL },	/* equal sizes in each quadrant */
	{ 0x00000001UL, 0xFFFFFFFFUL },
	{ 0xFFFFFFFFUL, 0xFFFFFFFFUL },
	{ 0xFFFFFFFFUL, 0x00000001UL },
	{ 0x00008000UL, 0x00010000UL },	/* 0.5 / 1.0 */
	{ 0x000093CDUL, 0x00010000UL },	/* near 0.577, a twelfth of a turn, where the table's error is largest */
	{ 0x00008508UL, 0x00010000UL },	/* near 0.52, where #735's old ratio was furthest off */
	{ 0x0000FFFFUL, 0x00010000UL },	/* the last ratio under 1 */
	{ 0x00010000UL, 0x0000FFFFUL },
};

#define NAMED_COUNT		(sizeof(_named) / sizeof(_named[0]))
#define POINT_COUNT		(NAMED_COUNT + WALK_COUNT + SEQUENCE_COUNT)

/* Not const, and read through volatile pointers: with -flto the compiler could work a call of constants out, and
 * neither the angles nor the cost would then be the SH-2's. */
static point_t _points[POINT_COUNT];
static uint16_t _angles[POINT_COUNT];
static cpu_perf_t _perf[TIMING_PASSES];
static cpu_perf_t _perf_empty[TIMING_PASSES];
static volatile uint32_t _sink;

static void
_points_build(void)
{
	uint32_t n = 0;

	for (uint32_t i = 0; i < NAMED_COUNT; i++) {
		_points[n++] = _named[i];
	}

	/* Up the right side, along the top to the left, down the left side, along the bottom to the right. */
	for (uint32_t k = 0; k < WALK_COUNT; k++) {
		const int32_t p = (int32_t)k * WALK_STEP;
		const int32_t side = 2 * WALK_HALF;
		int32_t x;
		int32_t y;

		if (p < side) {
			x = WALK_HALF;
			y = -WALK_HALF + p;
		} else if (p < (2 * side)) {
			x = WALK_HALF - (p - side);
			y = WALK_HALF;
		} else if (p < (3 * side)) {
			x = -WALK_HALF;
			y = WALK_HALF - (p - (2 * side));
		} else {
			x = -WALK_HALF + (p - (3 * side));
			y = -WALK_HALF;
		}

		_points[n].y = (uint32_t)y;
		_points[n].x = (uint32_t)x;
		n++;
	}

	uint32_t state = SEQUENCE_SEED;

	for (uint32_t k = 0; k < SEQUENCE_COUNT; k++) {
		state = (state * SEQUENCE_MUL) + SEQUENCE_ADD;
		const uint32_t y = state;
		state = (state * SEQUENCE_MUL) + SEQUENCE_ADD;
		const uint32_t x = state;
		state = (state * SEQUENCE_MUL) + SEQUENCE_ADD;
		const uint32_t y_shift = (state >> SEQUENCE_Y_SHIFT_AT) & SEQUENCE_SHIFT_MASK;
		const uint32_t x_shift = (state >> SEQUENCE_X_SHIFT_AT) & SEQUENCE_SHIFT_MASK;

		_points[n].y = (uint32_t)((int32_t)y >> y_shift);
		_points[n].x = (uint32_t)((int32_t)x >> x_shift);
		n++;
	}
}

static void __noinline
_empty(fix16_t y, fix16_t x)
{
	_sink = (uint32_t)y ^ (uint32_t)x;
}

static void
_pass(uint32_t first, uint32_t count)
{
	volatile const point_t * const points = _points;

	for (uint32_t i = first; i < (first + count); i++) {
		_angles[i] = (uint16_t)fix16_atan2((fix16_t)points[i].y, (fix16_t)points[i].x);
	}
}

static void
_pass_empty(uint32_t first, uint32_t count)
{
	volatile const point_t * const points = _points;

	for (uint32_t i = first; i < (first + count); i++) {
		_empty((fix16_t)points[i].y, (fix16_t)points[i].x);
	}
}

int
main(void)
{
	cpu_perf_init();

	_points_build();

	uint32_t hash = 0;

	for (uint32_t i = 0; i < POINT_COUNT; i++) {
		hash = (hash * HASH_MUL) + _points[i].y;
		hash = (hash * HASH_MUL) + _points[i].x;
	}

	/* The cost first, over the walk's first TIMING_COUNT points; the full pass after it writes every angle. */
	for (uint32_t p = 0; p < TIMING_PASSES; p++) {
		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(TIMING_MASK);
		cpu_perf_clear(&_perf[p]);
		cpu_perf_start(&_perf[p]);
		_pass(NAMED_COUNT, TIMING_COUNT);
		cpu_perf_stop(&_perf[p]);
		cpu_perf_clear(&_perf_empty[p]);
		cpu_perf_start(&_perf_empty[p]);
		_pass_empty(NAMED_COUNT, TIMING_COUNT);
		cpu_perf_stop(&_perf_empty[p]);
		cpu_intc_mask_set(mask);
	}

	_pass(0, POINT_COUNT);

	printf("inputs %lu %08lX\n", (unsigned long)POINT_COUNT, (unsigned long)hash);

	for (uint32_t i = 0; i < POINT_COUNT; i += ANGLES_A_LINE) {
		printf("a %lu", (unsigned long)i);
		for (uint32_t j = i; (j < (i + ANGLES_A_LINE)) && (j < POINT_COUNT); j++) {
			printf(" %04X", (unsigned int)_angles[j]);
		}
		printf("\n");
	}

	printf("cost %lu %u", (unsigned long)TIMING_COUNT, (unsigned int)_perf[0].clock_div);
	for (uint32_t p = 0; p < TIMING_PASSES; p++) {
		printf(" %lu", (unsigned long)cpu_perf_ticks_get(&_perf[p]));
	}
	printf(" /");
	for (uint32_t p = 0; p < TIMING_PASSES; p++) {
		printf(" %lu", (unsigned long)cpu_perf_ticks_get(&_perf_empty[p]));
	}
	printf("\n");

	printf("done\n");

	while (true) {
	}

	return 0;
}
