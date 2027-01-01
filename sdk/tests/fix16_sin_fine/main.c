/**
 *    Name:         main.c
 *    Description:  gamemath's fine sine and cosine on the SH-2 (#1272): every one of the 65536 angles through
 *                  fix16_sin_fine, fix16_cos_fine and fix16_sincos_fine and through their controls, fix16_sin,
 *                  fix16_cos and fix16_sincos, hashed by blocks and printed over the master's SCI, and the cycles of
 *                  the three sine and cosine pairs; fix16_sin_fine.py works the same hashes out and compares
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
 *    A cost line, information only, is "cost <pair> <angles> <cache> <calls> <CKS1-0> <ticks>": a pass of calls calls at
 *    interrupt mask 15 over COST_ANGLES angles, "slow" (one apart, a slow turn) or "scattered" (random), with the cache
 *    as the calls leave it ("warm"), with 8 cache lines of other data read before each call, 8 KB in turn, as a program
 *    that works on its own data would ("shared"), or purged, code and table, before each one ("purged"). "none" is the same pass with no call. Each
 *    pair has a loop of its own, as a program's would be.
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

/* The cost: a pass goes over the angles COST_REPEATS times with the cache warm, once with it purged, at the SH-2's
 * interrupt mask 15 (SR's I3-I0) so nothing comes between. One pass must stay under one FRC wrap (cpu/perf.h): the
 * script checks it. The scattered angles come from a linear congruential generator, its high half. */
#define COST_ANGLES		256UL
#define COST_REPEATS		4UL
#define TIMING_MASK		15U
/* The other data: twice the SH-2's 4 KB cache in 16-byte lines (SH7604 hardware manual, section 8), 8 lines a call. */
#define CACHE_LINE_WORDS	4UL
#define OTHER_LINES		512UL
#define OTHER_LINES_A_CALL	8UL
#define SLOW_FROM		0x2F00UL
#define LCG_SEED		1272UL
#define LCG_FACTOR		1664525UL
#define LCG_TERM		1013904223UL

typedef enum {
	FN_SIN,
	FN_COS,
	FN_SINCOS,
	FN_COUNT
} function_t;

static const char * const _names[FN_COUNT] = { "sin", "cos", "sincos" };

static uint32_t _hash[2][FN_COUNT][BLOCK_COUNT];
static cpu_perf_t _perf;
static uint16_t _angles[2][COST_ANGLES];
static fix16_t _pairs[COST_ANGLES][2];
static volatile uint32_t _other[OTHER_LINES][CACHE_LINE_WORDS];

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
		return _fnv(h, (uint32_t)((side == 0) ? fix16_sin_fine(a) : fix16_sin(a)));
	case FN_COS:
		return _fnv(h, (uint32_t)((side == 0) ? fix16_cos_fine(a) : fix16_cos(a)));
	default:
		if (side == 0) {
			fix16_sincos_fine(a, &s, &c);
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
	fix16_t fine_s;
	fix16_t fine_c;

	fix16_sincos(a, &s, &c);
	fix16_sincos_fine(a, &fine_s, &fine_c);

	return (uint32_t)(fix16_sin_fine(a) != fix16_sin(a)) + (uint32_t)(fix16_cos_fine(a) != fix16_cos(a)) +
		(uint32_t)((fine_s != s) || (fine_c != c));
}

typedef void (*pass_t)(const uint16_t *angles);

/* A pair's three passes: the cache warm, shared with other data, and purged before each call. */
#define PASSES(name, CALL)                                                                                            \
static void __noinline                                                                                                \
_##name##_warm(const uint16_t *angles)                                                                                \
{                                                                                                                     \
	for (uint32_t r = 0; r < COST_REPEATS; r++) {                                                                 \
		for (uint32_t i = 0; i < COST_ANGLES; i++) {                                                          \
			const angle_t a = (angle_t)angles[i];                                                         \
			fix16_t * const pair = _pairs[i];                                                             \
			CALL;                                                                                         \
		}                                                                                                     \
		__asm__ volatile ("" : : : "memory");                                                                 \
	}                                                                                                             \
}                                                                                                                     \
static void __noinline                                                                                                \
_##name##_shared(const uint16_t *angles)                                                                              \
{                                                                                                                     \
	uint32_t line = 0;                                                                                            \
                                                                                                                      \
	for (uint32_t r = 0; r < COST_REPEATS; r++) {                                                                 \
		for (uint32_t i = 0; i < COST_ANGLES; i++) {                                                          \
			const angle_t a = (angle_t)angles[i];                                                         \
			fix16_t * const pair = _pairs[i];                                                             \
			for (uint32_t n = 0; n < OTHER_LINES_A_CALL; n++) {                                           \
				(void)_other[line + n][0];                                                            \
			}                                                                                             \
			line = (line + OTHER_LINES_A_CALL) % OTHER_LINES;                                             \
			CALL;                                                                                         \
		}                                                                                                     \
		__asm__ volatile ("" : : : "memory");                                                                 \
	}                                                                                                             \
}                                                                                                                     \
static void __noinline                                                                                                \
_##name##_purged(const uint16_t *angles)                                                                              \
{                                                                                                                     \
	for (uint32_t i = 0; i < COST_ANGLES; i++) {                                                                  \
		const angle_t a = (angle_t)angles[i];                                                                 \
		fix16_t * const pair = _pairs[i];                                                                     \
		cpu_cache_purge();                                                                                    \
		CALL;                                                                                                 \
	}                                                                                                             \
}

PASSES(none, pair[0] = (fix16_t)a)
PASSES(sincos, fix16_sincos(a, &pair[0], &pair[1]))
PASSES(fine, fix16_sincos_fine(a, &pair[0], &pair[1]))
PASSES(trunc, fix16_sincos_trunc(a, &pair[0], &pair[1]))

static const struct {
	const char *name;
	pass_t warm;
	pass_t shared;
	pass_t purged;
} _costs[] = {
	{ "none", _none_warm, _none_shared, _none_purged },
	{ "sincos", _sincos_warm, _sincos_shared, _sincos_purged },
	{ "sincos_fine", _fine_warm, _fine_shared, _fine_purged },
	{ "sincos_trunc", _trunc_warm, _trunc_shared, _trunc_purged }
};

static void
_cost(const char *name, pass_t pass, uint32_t scattered, const char *cache, uint32_t calls)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(TIMING_MASK);
	cpu_cache_purge();
	cpu_perf_clear(&_perf);
	cpu_perf_start(&_perf);
	pass(_angles[scattered]);
	cpu_perf_stop(&_perf);
	cpu_intc_mask_set(mask);

	printf("cost %s %s %s %lu %u %lu\n", name, (scattered != 0) ? "scattered" : "slow", cache, (unsigned long)calls,
		(unsigned int)_perf.clock_div, (unsigned long)cpu_perf_ticks_get(&_perf));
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

	uint32_t random = LCG_SEED;

	for (uint32_t i = 0; i < COST_ANGLES; i++) {
		random = random * LCG_FACTOR + LCG_TERM;
		_angles[0][i] = (uint16_t)(SLOW_FROM + i);
		_angles[1][i] = (uint16_t)(random >> 16);
	}
	for (uint32_t cost = 0; cost < sizeof(_costs) / sizeof(_costs[0]); cost++) {
		for (uint32_t scattered = 0; scattered < 2; scattered++) {
			_cost(_costs[cost].name, _costs[cost].warm, scattered, "warm", COST_ANGLES * COST_REPEATS);
			_cost(_costs[cost].name, _costs[cost].shared, scattered, "shared", COST_ANGLES * COST_REPEATS);
			_cost(_costs[cost].name, _costs[cost].purged, scattered, "purged", COST_ANGLES);
		}
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
