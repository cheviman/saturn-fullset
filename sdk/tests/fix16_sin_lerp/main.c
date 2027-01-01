/**
 *    Name:         main.c
 *    Description:  gamemath's interpolated sine and cosine on the SH-2 (#1268): every one of the 65536 angles through
 *                  fix16_sin_lerp, fix16_cos_lerp and fix16_sincos_lerp and through their controls, fix16_sin,
 *                  fix16_cos and fix16_sincos, hashed by blocks and printed over the master's SCI, and the cycles of
 *                  the three sine and cosine pairs; fix16_sin_lerp.py works the same hashes out and compares
 *    Version:      0.1.0
 *    Created:      01-01-2027
 *    Modified:     01-01-2027
 *    Author:       Sebastian Toyos
 *
 *    A hash line is "<side> <function> <block> <hash>": side "ours" or "control", the block's BLOCK_ANGLES angles
 *    from block * BLOCK_ANGLES, the hash FNV-1a over the 32-bit words the function gave for each angle in order
 *    (two words, sine then cosine, for sincos).
 *
 *    "table <differ> <between>": over the 1024 multiples of 64, how many of them give other words than the table's
 *    functions (sin, cos and the pair counted apart), and, as its control, how many of the 1024 angles halfway
 *    between two of them do.
 *
 *    A cost line, information only, is "cost <name> <stride> <CKS1-0> <ticks>": a pass of COST_CALLS calls at
 *    interrupt mask 15, the angle going on by stride from call to call, with its loop and hash. "none" is the same
 *    pass with no call: what the loop and the hash of two words take.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16.h>
#include <gamemath/fix16/fix16_trig.h>
#include <gamemath/fix16/fix16_trig_trunc.h>

/* The turn, and the blocks the hashes cover: 16 blocks of 4096 angles. */
#define TURN_ANGLES		65536UL
#define BLOCK_ANGLES		4096UL
#define BLOCK_COUNT		(TURN_ANGLES / BLOCK_ANGLES)
/* The table's step in angles, 65536 over its 1024 entries, and half of it. */
#define TABLE_STEP		64UL
#define HALF_STEP		(TABLE_STEP / 2UL)

/* FNV-1a over 32-bit words: the offset basis and the prime of 32 bits. */
#define FNV_OFFSET		0x811C9DC5UL
#define FNV_PRIME		0x01000193UL

/* The cost: calls in a pass, at the SH-2's interrupt mask 15 (SR's I3-I0) so nothing comes between. One pass
 * must stay under one FRC wrap (cpu/perf.h): the script checks it. The strides: 1, a slow turn, its entries in the
 * cache; 97, a turn gone over one and a half times, every weight and other entries at each call. */
#define COST_CALLS		2048UL
#define TIMING_MASK		15U
#define STRIDE_SLOW		1UL
#define STRIDE_SPREAD		97UL

typedef enum {
	FN_SIN,
	FN_COS,
	FN_SINCOS,
	FN_COUNT
} function_t;

static const char * const _names[FN_COUNT] = { "sin", "cos", "sincos" };

typedef enum {
	COST_NONE,
	COST_SINCOS,
	COST_LERP,
	COST_TRUNC,
	COST_COUNT
} cost_t;

static const char * const _cost_names[COST_COUNT] = { "none", "sincos", "sincos_lerp", "sincos_trunc" };

static uint32_t _hash[2][FN_COUNT][BLOCK_COUNT];
static cpu_perf_t _perf;

/* Read through a volatile pointer, so that with -flto no call is worked out by the compiler from a constant. */
static volatile uint32_t _angle_base;

static uint32_t
_fnv(uint32_t h, uint32_t word)
{
	return (h ^ word) * FNV_PRIME;
}

static uint32_t
_hash_one(uint32_t side, function_t fn, uint32_t h, angle_t a)
{
	fix16_t s;
	fix16_t c;

	switch (fn) {
	case FN_SIN:
		return _fnv(h, (uint32_t)((side == 0) ? fix16_sin_lerp(a) : fix16_sin(a)));
	case FN_COS:
		return _fnv(h, (uint32_t)((side == 0) ? fix16_cos_lerp(a) : fix16_cos(a)));
	default:
		if (side == 0) {
			fix16_sincos_lerp(a, &s, &c);
		} else {
			fix16_sincos(a, &s, &c);
		}

		return _fnv(_fnv(h, (uint32_t)s), (uint32_t)c);
	}
}

/* How many of the three, sin, cos and the pair, give other words at a than the table's functions. */
static uint32_t
_differ(angle_t a)
{
	fix16_t s;
	fix16_t c;
	fix16_t lerp_s;
	fix16_t lerp_c;

	fix16_sincos(a, &s, &c);
	fix16_sincos_lerp(a, &lerp_s, &lerp_c);

	return (uint32_t)(fix16_sin_lerp(a) != fix16_sin(a)) + (uint32_t)(fix16_cos_lerp(a) != fix16_cos(a)) +
		(uint32_t)((lerp_s != s) || (lerp_c != c));
}

/* One pass: the same angles and the same hash for each of the three, and for the empty one. */
static void
_cost(cost_t cost, uint32_t stride)
{
	const uint8_t mask = cpu_intc_mask_get();
	uint32_t h = FNV_OFFSET;

	cpu_intc_mask_set(TIMING_MASK);
	cpu_perf_clear(&_perf);
	cpu_perf_start(&_perf);
	for (uint32_t i = 0; i < COST_CALLS; i++) {
		const angle_t a = (angle_t)(_angle_base + i * stride);
		fix16_t s = (fix16_t)a;
		fix16_t c = (fix16_t)i;

		switch (cost) {
		case COST_SINCOS:
			fix16_sincos(a, &s, &c);
			break;
		case COST_LERP:
			fix16_sincos_lerp(a, &s, &c);
			break;
		case COST_TRUNC:
			fix16_sincos_trunc(a, &s, &c);
			break;
		default:
			break;
		}

		h = _fnv(_fnv(h, (uint32_t)s), (uint32_t)c);
	}
	cpu_perf_stop(&_perf);
	cpu_intc_mask_set(mask);

	printf("cost %s %lu %u %lu %08lX\n", _cost_names[cost], (unsigned long)stride, (unsigned int)_perf.clock_div,
		(unsigned long)cpu_perf_ticks_get(&_perf), (unsigned long)h);
}

int
main(void)
{
	cpu_perf_init();

	for (uint32_t side = 0; side < 2; side++) {
		for (uint32_t fn = 0; fn < FN_COUNT; fn++) {
			for (uint32_t b = 0; b < BLOCK_COUNT; b++) {
				uint32_t h = FNV_OFFSET;

				for (uint32_t i = 0; i < BLOCK_ANGLES; i++) {
					const angle_t a = (angle_t)(_angle_base + b * BLOCK_ANGLES + i);

					h = _hash_one(side, (function_t)fn, h, a);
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

	uint32_t on_table = 0;
	uint32_t between = 0;

	for (uint32_t u = 0; u < TURN_ANGLES; u += TABLE_STEP) {
		on_table += _differ((angle_t)(_angle_base + u));
		between += _differ((angle_t)(_angle_base + u + HALF_STEP));
	}
	printf("table %lu %lu\n", (unsigned long)on_table, (unsigned long)between);

	for (uint32_t cost = 0; cost < COST_COUNT; cost++) {
		_cost((cost_t)cost, STRIDE_SLOW);
		_cost((cost_t)cost, STRIDE_SPREAD);
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
