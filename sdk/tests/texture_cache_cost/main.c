/**
 *    Name:         main.c
 *    Description:  What the 2D layer's texture cache costs (#968): the FRT ticks of texture_cache_add on the master with
 *                  100, 400 and 1400 textures held, its records in high and in low work RAM, when a gap fits, when it
 *                  evicts and when it fails, beside a walk of the textures held, whose cost is known to grow with them.
 *                  And those of texture_cache_add_end (#988) with 150 and 600 held, into a gap at its own end, over
 *                  what lies there, and into a gap at the other end, behind every texture.
 *                  sdk/tests/texture_cache_cost.py builds it, runs it on the native emulator with --sci-out and reads
 *                  the lines.
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     23-12-2026 (0.2.0: texture_cache_add_end's cases, #988)
 *    Author:       Sebastian Toyos
 *
 *    Each call is timed alone, at interrupt mask 15 and with the cache purged just before it. A game's adds are apart,
 *    with the picture's own copy between them, so each finds little of the records and of the code in the cache; and
 *    with a warm one, 100 records (4.4 KB) half fit in the SH-2's 4 KB and 1400 (62 KB) don't, so the figure would
 *    tell the cache's size and not the add's work. The same interval with nothing in it gives what the probe adds.
 *    Every case runs twice from the same random numbers, the counts and the memories in the other order the second
 *    time: the two must give the same ticks.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>
#include <cpu/cache.h>
#include <cpu/intc.h>
#include <cpu/perf.h>
#include <layer2d/texture_cache.h>
#include <mm/lwram.h>

/* SR's I3-I0 at 15 masks every interrupt but NMI (SH7604 hardware manual, 4.1). A call must then end within one wrap
 * of the FRC, 65536 ticks (cpu/perf.h): the script checks the longest. */
#define TEST_MASK_ALL		15
#define TEST_PASSES		2
#define TEST_COUNTS		3
#define TEST_COUNT_MOST		1400
/* texture_cache_add_end's counts: some 150 textures, as OutRunners' port holds in VDP1 VRAM (#988), and four times as
 * many. */
#define TEST_END_COUNTS		2
/* Records over the textures held, a quarter: the holes of the gap that fits, and a spare for the evictions, which are
 * then for room and not for a record. */
#define TEST_RECORDS(count)	((count) + ((count) / 4))
/* The calls timed in a case. */
#define TEST_ADDS		64
#define TEST_FAILS		8
/* The adds tried for TEST_ADDS that evict: some find a gap. */
#define TEST_TRIES_MOST		4096
/* A picture's units of TEXTURE_CACHE_UNIT: 4 to 98, 35 on average (_size_next), 1.1 KB as OutRunners' (#968). */
#define TEST_UNITS_LEAST	4
#define TEST_UNITS_MEAN		35
#define TEST_UNITS_MOST		98
/* The failing adds' texture, 12.8 KB: with every other texture kept, no run of the others and of gaps is as long, a
 * texture and the gap on each side of it, each gap shorter than TEST_UNITS_MOST. */
#define TEST_UNITS_FAIL		400
/* The failing case's kept frames: more than the frames its calls take, so what is kept stays so. */
#define TEST_KEPT_FRAMES	32
/* The region's address: the RAM cartridge's, where OutRunners' store is. The cache never reads nor writes its region, so
 * neither the address nor the region's end past the cartridge's matters, and no cartridge is needed. */
#define TEST_REGION		((void *)0x02400000UL)
#define TEST_NO_RECORD		0xFFFF

typedef enum {
	TEST_HIGH,
	TEST_LOW,
	TEST_MEMORIES
} test_memory_t;

/* A case's calls, added up. */
typedef struct {
	uint32_t calls;
	uint32_t ticks;
	uint32_t most;
	uint32_t evictions;
	uint32_t held;
} test_sum_t;

static const uint32_t _counts[TEST_COUNTS] = { 100, 400, TEST_COUNT_MOST };
static const uint32_t _end_counts[TEST_END_COUNTS] = { 150, 600 };
static const char * const _memory_names[TEST_MEMORIES] = { "high", "low" };

/* On a cache line's boundary in both memories, so the two differ in nothing but the memory. */
static texture_cache_entry_t _records_high[TEST_RECORDS(TEST_COUNT_MOST)] __aligned(16);
static texture_cache_t _cache;
static uint32_t _random;
static uint32_t _key;

/* Numerical Recipes' 32-bit LCG, by its high bits. */
static uint32_t
_size_next(void)
{
	_random = (_random * 1664525UL) + 1013904223UL;

	const uint32_t r = _random >> 16;
	uint32_t units = TEST_UNITS_LEAST + (r & 31);

	if ((r & 0x800) != 0) {
		units += (r >> 5) & 63;
	}

	return units * TEXTURE_CACHE_UNIT;
}

static texture_cache_entry_t *
_add(uint32_t size)
{
	_key++;

	return texture_cache_add(&_cache, _key, 0, 0, size);
}

static texture_cache_entry_t *
_add_end(uint32_t size, texture_cache_end_t end)
{
	_key++;

	return texture_cache_add_end(&_cache, _key, 0, 0, size, end);
}

static void
_sum_add(test_sum_t *sum, uint32_t ticks)
{
	sum->calls++;
	sum->ticks += ticks;
	sum->most = (ticks > sum->most) ? ticks : sum->most;
}

static uint32_t __attribute__((noinline))
_time_nothing(void)
{
	const uint8_t mask = cpu_intc_mask_get();
	cpu_perf_t perf;

	cpu_intc_mask_set(TEST_MASK_ALL);
	cpu_perf_clear(&perf);
	cpu_cache_purge();
	cpu_perf_start(&perf);
	cpu_perf_stop(&perf);
	cpu_intc_mask_set(mask);

	return cpu_perf_ticks_get(&perf);
}

static uint32_t __attribute__((noinline))
_time_add(uint32_t size, texture_cache_entry_t **texture)
{
	const uint8_t mask = cpu_intc_mask_get();
	cpu_perf_t perf;

	cpu_intc_mask_set(TEST_MASK_ALL);
	cpu_perf_clear(&perf);
	cpu_cache_purge();
	cpu_perf_start(&perf);
	*texture = _add(size);
	cpu_perf_stop(&perf);
	cpu_intc_mask_set(mask);

	return cpu_perf_ticks_get(&perf);
}

static uint32_t __attribute__((noinline))
_time_add_end(uint32_t size, texture_cache_end_t end, texture_cache_entry_t **texture)
{
	const uint8_t mask = cpu_intc_mask_get();
	cpu_perf_t perf;

	cpu_intc_mask_set(TEST_MASK_ALL);
	cpu_perf_clear(&perf);
	cpu_cache_purge();
	cpu_perf_start(&perf);
	*texture = _add_end(size, end);
	cpu_perf_stop(&perf);
	cpu_intc_mask_set(mask);

	return cpu_perf_ticks_get(&perf);
}

/* The control: texture_cache_stats_get reads every texture held, one after the other (texture_cache.h). */
static uint32_t __attribute__((noinline))
_time_walk(texture_cache_stats_t *stats)
{
	const uint8_t mask = cpu_intc_mask_get();
	cpu_perf_t perf;

	cpu_intc_mask_set(TEST_MASK_ALL);
	cpu_perf_clear(&perf);
	cpu_cache_purge();
	cpu_perf_start(&perf);
	texture_cache_stats_get(&_cache, stats);
	cpu_perf_stop(&perf);
	cpu_intc_mask_set(mask);

	return cpu_perf_ticks_get(&perf);
}

static bool
_cache_set(texture_cache_entry_t *records, uint32_t count, uint32_t units, uint32_t kept_frames)
{
	/* The case's own numbers: both passes make the same textures. */
	_random = count;
	_key = 0;

	return texture_cache_init(&_cache, TEST_REGION, units * TEXTURE_CACHE_UNIT, records, TEST_RECORDS(count),
	    kept_frames) == 0;
}

/* A gap that fits: a region with room for all, a quarter more textures than count added in it and one in five of them
 * taken out again, so count are held with a hole of a picture's size every four; then each timed add finds a gap, and
 * its texture is taken out again. */
static bool
_case_fit(texture_cache_entry_t *records, uint32_t count, test_sum_t *sum)
{
	const uint32_t all = TEST_RECORDS(count);

	if (!_cache_set(records, count, all * TEST_UNITS_MOST, 1)) {
		return false;
	}

	for (uint32_t i = 0; i < all; i++) {
		texture_cache_entry_t * const texture = _add(_size_next());

		if (texture == NULL) {
			return false;
		}
	}

	for (uint32_t key = 3; key <= all; key += 5) {
		texture_cache_entry_t * const texture = texture_cache_find(&_cache, key, 0, 0);

		if (texture == NULL) {
			return false;
		}

		texture_cache_remove(&_cache, texture);
	}

	for (uint32_t i = 0; i < TEST_ADDS; i++) {
		texture_cache_entry_t *texture;

		_sum_add(sum, _time_add(_size_next(), &texture));

		if (texture == NULL) {
			return false;
		}

		texture_cache_remove(&_cache, texture);
	}

	return true;
}

/* Evictions: a region of count textures' bytes, filled three times over, then an add a frame with none kept, as the
 * port's store has it. Only the adds that evicted are counted. */
static bool
_case_evict(texture_cache_entry_t *records, uint32_t count, test_sum_t *sum)
{
	if (!_cache_set(records, count, count * TEST_UNITS_MEAN, 1)) {
		return false;
	}

	for (uint32_t i = 0; i < (3 * count); i++) {
		texture_cache_frame_next(&_cache);

		if (_add(_size_next()) == NULL) {
			return false;
		}
	}

	for (uint32_t i = 0; (i < TEST_TRIES_MOST) && (sum->calls < TEST_ADDS); i++) {
		const uint32_t evictions = _cache.evictions;
		texture_cache_entry_t *texture;

		texture_cache_frame_next(&_cache);

		const uint32_t ticks = _time_add(_size_next(), &texture);

		if (texture == NULL) {
			return false;
		}

		if (_cache.evictions != evictions) {
			_sum_add(sum, ticks);
			sum->evictions += _cache.evictions - evictions;
		}
	}

	return sum->calls == TEST_ADDS;
}

/* Failures: a full region with every other texture kept, and an add that no run of the others has room for. The
 * first of a frame walks every texture, and the same add again fails by what that walk found. The walk of the
 * control is timed over the same textures. */
static bool
_case_fail(texture_cache_entry_t *records, uint32_t count, test_sum_t *first, test_sum_t *again, test_sum_t *walk)
{
	if (!_cache_set(records, count, count * TEST_UNITS_MEAN, TEST_KEPT_FRAMES)) {
		return false;
	}

	/* Everything is kept in the first frame, so the first add that no gap fits fails: the region is full. */
	while (_add(_size_next()) != NULL) {
	}

	for (uint32_t i = 0; i < TEST_KEPT_FRAMES; i++) {
		texture_cache_frame_next(&_cache);
	}

	bool keep = true;

	for (uint16_t i = _cache.lowest; i != TEST_NO_RECORD; i = records[i].higher) {
		if (keep && (texture_cache_find(&_cache, records[i].key[0], 0, 0) == NULL)) {
			return false;
		}

		keep = !keep;
	}

	for (uint32_t i = 0; i < TEST_FAILS; i++) {
		const uint32_t failures = _cache.failures;
		texture_cache_entry_t *texture;
		texture_cache_stats_t stats;

		texture_cache_frame_next(&_cache);
		_sum_add(first, _time_add(TEST_UNITS_FAIL * TEXTURE_CACHE_UNIT, &texture));
		_sum_add(again, _time_add(TEST_UNITS_FAIL * TEXTURE_CACHE_UNIT, &texture));
		_sum_add(walk, _time_walk(&stats));

		if ((_cache.failures != (failures + 2)) || (_cache.evictions != 0)) {
			return false;
		}
	}

	return true;
}

/* texture_cache_add_end into a gap: count textures from the low end up, all of them kept, and a gap for any picture
 * over them. From the high end the gap is the first thing the add meets (near), and from the low one it is behind every
 * texture (far): the same gap and the same sizes, so what far costs over near is the walk of count textures. Each
 * texture is taken out again. The region is filled with texture_cache_add, which puts each texture on the one before,
 * the room being one gap, and doesn't walk them. */
static bool
_case_end_gap(texture_cache_entry_t *records, uint32_t count, texture_cache_end_t end, test_sum_t *sum)
{
	if (!_cache_set(records, count, (count + 1) * TEST_UNITS_MOST, 1)) {
		return false;
	}

	for (uint32_t i = 0; i < count; i++) {
		if (_add(_size_next()) == NULL) {
			return false;
		}
	}

	for (uint32_t i = 0; i < TEST_ADDS; i++) {
		texture_cache_entry_t *texture;

		_sum_add(sum, _time_add_end(_size_next(), end, &texture));

		if (texture == NULL) {
			return false;
		}

		texture_cache_remove(&_cache, texture);
	}

	return true;
}

/* texture_cache_add_end over what lies at its end (over): a full region, then an add a frame with none kept, so each
 * goes to the end itself and evicts the one before it, and as many more as it is larger. The first is not timed: it may
 * find the room the filling left there. */
static bool
_case_end_over(texture_cache_entry_t *records, uint32_t count, test_sum_t *sum)
{
	if (!_cache_set(records, count, count * TEST_UNITS_MEAN, 1)) {
		return false;
	}

	/* Everything is kept in the first frame, so the first add that no gap fits fails: the region is full. */
	while (_add(_size_next()) != NULL) {
	}

	texture_cache_frame_next(&_cache);

	if (_add_end(_size_next(), TEXTURE_CACHE_END_HIGH) == NULL) {
		return false;
	}

	const uint32_t evictions = _cache.evictions;

	for (uint32_t i = 0; i < TEST_ADDS; i++) {
		texture_cache_entry_t *texture;

		texture_cache_frame_next(&_cache);
		_sum_add(sum, _time_add_end(_size_next(), TEXTURE_CACHE_END_HIGH, &texture));

		if (texture == NULL) {
			return false;
		}
	}

	sum->evictions = _cache.evictions - evictions;

	return true;
}

static void
_print(uint32_t pass, test_memory_t memory, uint32_t count, const char *what, const test_sum_t *sum)
{
	printf("pass %lu %s %lu %s calls %lu ticks %lu most %lu evictions %lu held %lu\n", (unsigned long)pass,
	    _memory_names[memory], (unsigned long)count, what, (unsigned long)sum->calls, (unsigned long)sum->ticks,
	    (unsigned long)sum->most, (unsigned long)sum->evictions, (unsigned long)sum->held);
}

static bool
_count_run(uint32_t pass, test_memory_t memory, texture_cache_entry_t *records, uint32_t count)
{
	test_sum_t fit = { 0 };
	test_sum_t evict = { 0 };
	test_sum_t first = { 0 };
	test_sum_t again = { 0 };
	test_sum_t walk = { 0 };

	if (!_case_fit(records, count, &fit)) {
		printf("bad %s %lu fit\n", _memory_names[memory], (unsigned long)count);
		return false;
	}

	fit.evictions = _cache.evictions;
	fit.held = _cache.entries;

	if (!_case_evict(records, count, &evict)) {
		printf("bad %s %lu evict\n", _memory_names[memory], (unsigned long)count);
		return false;
	}

	evict.held = _cache.entries;

	if (!_case_fail(records, count, &first, &again, &walk)) {
		printf("bad %s %lu fail\n", _memory_names[memory], (unsigned long)count);
		return false;
	}

	first.held = _cache.entries;
	again.held = _cache.entries;
	walk.held = _cache.entries;

	_print(pass, memory, count, "fit", &fit);
	_print(pass, memory, count, "evict", &evict);
	_print(pass, memory, count, "fail", &first);
	_print(pass, memory, count, "again", &again);
	_print(pass, memory, count, "walk", &walk);

	return true;
}

static bool
_end_count_run(uint32_t pass, test_memory_t memory, texture_cache_entry_t *records, uint32_t count)
{
	test_sum_t near = { 0 };
	test_sum_t over = { 0 };
	test_sum_t far = { 0 };

	if (!_case_end_gap(records, count, TEXTURE_CACHE_END_HIGH, &near)) {
		printf("bad %s %lu near\n", _memory_names[memory], (unsigned long)count);
		return false;
	}

	near.evictions = _cache.evictions;
	near.held = _cache.entries;

	if (!_case_end_over(records, count, &over)) {
		printf("bad %s %lu over\n", _memory_names[memory], (unsigned long)count);
		return false;
	}

	over.held = _cache.entries;

	if (!_case_end_gap(records, count, TEXTURE_CACHE_END_LOW, &far)) {
		printf("bad %s %lu far\n", _memory_names[memory], (unsigned long)count);
		return false;
	}

	far.evictions = _cache.evictions;
	far.held = _cache.entries;

	_print(pass, memory, count, "near", &near);
	_print(pass, memory, count, "over", &over);
	_print(pass, memory, count, "far", &far);

	return true;
}

void
main(void)
{
	texture_cache_entry_t * const records_low = lwram_memalign(16, sizeof(_records_high));
	texture_cache_entry_t * const records[TEST_MEMORIES] = {
		[TEST_HIGH] = _records_high,
		[TEST_LOW] = records_low
	};
	bool good = (records_low != NULL);

	if (!cpu_perf_counting()) {
		cpu_perf_init();
	}

	cpu_perf_t probe;

	cpu_perf_clear(&probe);
	cpu_perf_start(&probe);
	cpu_perf_stop(&probe);

	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	/* CCR: whether the cache was on (CE, bit 0), which the purge leaves as it was. */
	printf("ccr %02X cks %u record %u cache %u\n", (unsigned)cpu_ioregs->ccr, (unsigned)probe.clock_div,
	    (unsigned)sizeof(texture_cache_entry_t), (unsigned)sizeof(texture_cache_t));
	printf("records high %08lX low %08lX\n", (unsigned long)(uintptr_t)_records_high,
	    (unsigned long)(uintptr_t)records_low);

	test_sum_t nothing = { 0 };

	for (uint32_t i = 0; i < TEST_ADDS; i++) {
		_sum_add(&nothing, _time_nothing());
	}

	printf("nothing calls %lu ticks %lu most %lu\n", (unsigned long)nothing.calls, (unsigned long)nothing.ticks,
	    (unsigned long)nothing.most);

	for (uint32_t pass = 0; good && (pass < TEST_PASSES); pass++) {
		for (uint32_t k = 0; good && (k < (TEST_MEMORIES * TEST_COUNTS)); k++) {
			const uint32_t at = ((pass & 1) == 0) ? k : ((TEST_MEMORIES * TEST_COUNTS) - 1 - k);
			const test_memory_t memory = (test_memory_t)(at / TEST_COUNTS);

			good = _count_run(pass, memory, records[memory], _counts[at % TEST_COUNTS]);
		}

		for (uint32_t k = 0; good && (k < (TEST_MEMORIES * TEST_END_COUNTS)); k++) {
			const uint32_t at = ((pass & 1) == 0) ? k : ((TEST_MEMORIES * TEST_END_COUNTS) - 1 - k);
			const test_memory_t memory = (test_memory_t)(at / TEST_END_COUNTS);

			good = _end_count_run(pass, memory, records[memory], _end_counts[at % TEST_END_COUNTS]);
		}
	}

	printf("done\n");

	while (true) {
	}
}
