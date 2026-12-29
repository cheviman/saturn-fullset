/**
 *    Name:         main.c
 *    Description:  The malloc rule's test disc (#1202): malloc, calloc, realloc and free under a rule over the three
 *                  memories, and what it saw of them, as malloc_rule_test.h's record.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <dram-cart.h>
#include <layer2d/draw_list.h>
#include <malloc.h>
#include <mm/dram_cart_heap.h>
#include <mm/lwram.h>
#include <mm/malloc_rule.h>
#include <mm/mm_stats.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "malloc_rule_test.h"

#define ENUM_(name)		W_##name,
enum { MALLOC_RULE_WORDS(ENUM_) W_COUNT };

#define PARTITION_MASK		0xE0000000UL
// The sizes of the three classes the rule tells apart, and the one the fourth rule gives low work RAM alone.
#define SMALL_SIZE		3000
#define MIDDLE_FROM		4096
#define MIDDLE_SIZE		8192
#define BIG_FROM		65536
#define BIG_SIZE		65536
#define ONLY_FROM		200000
#define ONLY_SIZE		200000

static volatile uint32_t *_record;

static const mm_malloc_rule_t _rules[] = {
	// Out of order on purpose: the largest from that is not over the size wins.
	{ BIG_FROM, { MM_ZONE_DRAM_CART, MM_ZONE_LWRAM, MM_ZONE_HWRAM } },
	{ 0, { MM_ZONE_HWRAM, MM_ZONE_LWRAM, MM_ZONE_DRAM_CART } },
	{ ONLY_FROM, { MM_ZONE_LWRAM } },
	{ MIDDLE_FROM, { MM_ZONE_LWRAM, MM_ZONE_HWRAM, MM_ZONE_DRAM_CART } },
};

// The control: the same program with no rule, so malloc is high work RAM's alone.
static void
_rules_set(const mm_malloc_rule_t *rules, uint32_t count)
{
#ifdef MALLOC_RULE_CONTROL
	(void)rules;
	(void)count;
#else
	mm_malloc_rule_set(rules, count);
#endif
}

// 1 high work RAM, 2 low work RAM, 3 the cartridge, 0 NULL.
static uint32_t
_memory(const void *block)
{
	const uint32_t address = (uint32_t)(uintptr_t)block & ~PARTITION_MASK;

	if (block == NULL) {
		return 0;
	}

	if (address >= HWRAM(0)) {
		return MM_ZONE_HWRAM;
	}

	return (address >= (CS0(0) & ~PARTITION_MASK)) ? MM_ZONE_DRAM_CART : MM_ZONE_LWRAM;
}

typedef struct heap_state {
	uint32_t blocks;
	uint32_t used;
	uint32_t used_bytes;
	uint32_t free_bytes;
} heap_state_t;

static heap_state_t _before[3];
static heap_state_t _walked;

static void
_walker(const mm_stats_walk_entry_t *entry)
{
	_walked.blocks++;

	if (entry->used) {
		_walked.used++;
		_walked.used_bytes += entry->size;
	} else {
		_walked.free_bytes += entry->size;
	}
}

static heap_state_t
_state_of(mm_stats_type_t type)
{
	_walked = (heap_state_t){ 0, 0, 0, 0 };
	mm_stats_type_walk(type, _walker, NULL);

	return _walked;
}

static const mm_stats_type_t _types[3] = { MM_STATS_TYPE_USER, MM_STATS_TYPE_LWRAM, MM_STATS_TYPE_DRAM_CART };

static uint32_t
_same(void)
{
	uint32_t same = 0;

	for (uint32_t i = 0; i < 3; i++) {
		const heap_state_t now = _state_of(_types[i]);

		if (memcmp(&now, &_before[i], sizeof(now)) == 0) {
			same |= 1UL << i;
		}
	}

	return same;
}

// A block's two ends, written with what only its address gives.
static void
_mark(void *block, size_t size)
{
	uint32_t * const words = block;

	words[1] = (uint32_t)(uintptr_t)block;
	words[(size / 4) - 1] = ~(uint32_t)(uintptr_t)block;
}

static uint32_t
_marked(const void *block, size_t size)
{
	const uint32_t * const words = block;

	return ((words[1] == (uint32_t)(uintptr_t)block) && (words[(size / 4) - 1] == ~(uint32_t)(uintptr_t)block)) ? 0 : 1;
}

static void
_bytes_set(void *block, size_t size, uint8_t seed)
{
	uint8_t * const bytes = block;

	for (size_t i = 0; i < size; i++) {
		bytes[i] = (uint8_t)(seed + (i * 7));
	}
}

static uint32_t
_bytes_bad(const void *block, size_t size, uint8_t seed)
{
	const uint8_t * const bytes = block;

	for (size_t i = 0; i < size; i++) {
		if (bytes[i] != (uint8_t)(seed + (i * 7))) {
			return 1;
		}
	}

	return 0;
}

// Every block of size malloc gives until NULL, chained through their first word, then given back. full is 1 when no
// memory had room for one more.
static void
_fill(size_t size, uint32_t word_runs, uint32_t word_count, uint32_t word_bad, bool full, uint32_t word_full)
{
	void *chain = NULL;
	uint32_t runs = 0;
	uint32_t last = 0;
	uint32_t count = 0;
	uint32_t bad = 0;

	for (void *block = malloc(size); block != NULL; block = malloc(size)) {
		const uint32_t memory = _memory(block);

		if (memory != last) {
			runs = (runs << 4) | memory;
			last = memory;
		}

		*(void **)block = chain;
		_mark(block, size);
		chain = block;
		count++;
	}

	if (full) {
		// Asked of each heap itself: memalign is high work RAM's whatever the rule.
		uint32_t none = 1;
		void * const hwram = memalign(4, size);
		void * const lwram = lwram_malloc(size);
		void * const cart = dram_cart_malloc(size);

		if ((hwram != NULL) || (lwram != NULL) || (cart != NULL)) {
			none = 0;
		}

		_record[word_full] = none;
		free(hwram);
		lwram_free(lwram);
		dram_cart_free(cart);
	}

	while (chain != NULL) {
		void * const next = *(void **)chain;

		bad += _marked(chain, size);
		free(chain);
		chain = next;
	}

	_record[word_runs] = runs;
	_record[word_count] = count;
	_record[word_bad] = bad;
}

// High work RAM taken whole, by its own calls, in blocks from 64 KB down to 16 bytes.
static void *
_hwram_take(void)
{
	void *chain = NULL;

	for (size_t size = 0x10000; size >= 16; size /= 2) {
		for (void *block = memalign(4, size); block != NULL; block = memalign(4, size)) {
			*(void **)block = chain;
			chain = block;
		}
	}

	return chain;
}

static void
_chain_free(void *chain)
{
	while (chain != NULL) {
		void * const next = *(void **)chain;

		free(chain);
		chain = next;
	}
}

// GCC knows malloc and free: a block it sees nobody use, and what is written to it, it drops with both calls. This
// is a use of it that the compiler can't see into.
static void
_keep(const void *block)
{
	__asm__ volatile ("" : : "r" (block) : "memory");
}

static void
_test(void)
{
	_record[W_cart_size] = dram_cart_size_get();

	// Before dram_cart_init the cartridge isn't there: a big block falls to the next memory of its list.
	_rules_set(_rules, 4);
	void *block = malloc(BIG_SIZE);
	_record[W_before_init_memory] = _memory(block);
	free(block);

	dram_cart_init();
	_record[W_cart_size] = dram_cart_size_get();
	_record[W_lwram_present] = lwram_heap_present() ? 1 : 0;
	(void)dram_cart_heap_present();

	for (uint32_t i = 0; i < 3; i++) {
		_before[i] = _state_of(_types[i]);
	}

	static const struct {
		uint32_t word;
		size_t size;
	} edges[] = {
		{ W_at_4095, MIDDLE_FROM - 1 }, { W_at_4096, MIDDLE_FROM }, { W_at_65535, BIG_FROM - 1 },
		{ W_at_65536, BIG_FROM }, { W_at_200000, ONLY_FROM }
	};

	for (uint32_t i = 0; i < 5; i++) {
		block = malloc(edges[i].size);
		_record[edges[i].word] = _memory(block);
		free(block);
	}

	block = memalign(16, BIG_SIZE);
	_record[W_memalign_big] = _memory(block);
	free(block);
	_record[W_edges_same] = _same();

	_fill(SMALL_SIZE, W_small_runs, W_small_count, W_small_bad, true, W_small_full);
	_record[W_small_same] = _same();
	_fill(MIDDLE_SIZE, W_middle_runs, W_middle_count, W_middle_bad, true, W_middle_full);
	_record[W_middle_same] = _same();
	_fill(BIG_SIZE, W_big_runs, W_big_count, W_big_bad, true, W_big_full);
	_record[W_big_same] = _same();
	// Low work RAM alone: the other two have room, and are not asked.
	_fill(ONLY_SIZE, W_only_runs, W_only_count, W_only_bad, false, 0);
	_record[W_only_same] = _same();

	// calloc over a block that held something else.
	block = malloc(MIDDLE_SIZE);
	memset(block, 0xA5, MIDDLE_SIZE);
	_keep(block);
	free(block);
	block = calloc(1, MIDDLE_SIZE);
	_record[W_calloc_memory] = _memory(block);
	uint32_t nonzero = 0;

	for (uint32_t i = 0; (block != NULL) && (i < MIDDLE_SIZE); i++) {
		nonzero += (((const uint8_t *)block)[i] != 0) ? 1 : 0;
	}

	_record[W_calloc_nonzero] = nonzero;
	free(block);

	// One block across the memories and back, each step's bytes checked in the next.
	uint32_t path = 0;
	uint32_t bad = 0;
	void *p = malloc(100);
	path = _memory(p);
	_bytes_set(p, 100, 1);
	p = realloc(p, MIDDLE_SIZE);
	path = (path << 4) | _memory(p);
	bad += _bytes_bad(p, 100, 1);
	_bytes_set(p, MIDDLE_SIZE, 2);
	p = realloc(p, 100000);
	path = (path << 4) | _memory(p);
	bad += _bytes_bad(p, MIDDLE_SIZE, 2);
	_bytes_set(p, 100000, 3);
	p = realloc(p, 100);
	path = (path << 4) | _memory(p);
	bad += _bytes_bad(p, 100, 3);
	_record[W_cross_path] = path;
	_record[W_cross_bad] = bad;
	free(p);
	p = realloc(NULL, MIDDLE_SIZE);
	_record[W_cross_null] = _memory(p);
	_record[W_cross_zero] = (realloc(p, 0) == NULL) ? 1 : 0;
	_record[W_cross_same] = _same();

	// A block that grows with no room in its own memory goes to the next of its list.
	p = malloc(100);
	_record[W_own_full_from] = _memory(p);
	_bytes_set(p, 100, 4);
	void *taken = _hwram_take();
	void * const moved = realloc(p, 3000);
	_record[W_own_full_to] = _memory(moved);
	_record[W_own_full_bad] = (moved != NULL) ? _bytes_bad(moved, 100, 4) : 1;
	free((moved != NULL) ? moved : p);
	_chain_free(taken);
	_record[W_own_full_same] = _same();

	// Every listed memory full: a block that shrinks stays where it is, one that grows gives NULL and stays.
	static const mm_malloc_rule_t hwram_alone[] = { { 0, { MM_ZONE_HWRAM } } };

	_rules_set(hwram_alone, 1);
	p = malloc(1000);
	_bytes_set(p, 1000, 5);
	taken = _hwram_take();
	// Addresses as numbers: a pointer realloc has taken is gone to the compiler, moved or not.
	const uintptr_t at = (uintptr_t)p;
	void * const shrunk = realloc(p, 500);
	p = (shrunk != NULL) ? shrunk : (void *)at;
	_record[W_full_shrink_kept] = ((uintptr_t)shrunk == at) ? 1 : 0;
	void * const grown = realloc(p, 5000);
	_record[W_full_grow_null] = (grown == NULL) ? 1 : 0;
	p = (grown != NULL) ? grown : p;
	_record[W_full_bad] = _bytes_bad(p, 500, 5);
	free(p);
	_chain_free(taken);
	_record[W_full_same] = _same();
	_rules_set(_rules, 4);

	// free and realloc take the blocks lwram_malloc and dram_cart_malloc gave. Not on the control: C's free of
	// them would write the wrong heap.
	uint32_t direct = 0;
#ifndef MALLOC_RULE_CONTROL
	if (lwram_heap_present()) {
		p = lwram_malloc(100);
		_bytes_set(p, 100, 6);
		p = realloc(p, 200);
		direct = _bytes_bad(p, 100, 6) + ((_memory(p) == MM_ZONE_HWRAM) ? 0 : 1);
		free(p);
		free(lwram_malloc(100));
	}

	// NULL with no cartridge, which free takes too.
	free(dram_cart_malloc(100));
#endif
	free(NULL);
	_record[W_direct_bad] = direct;
	_record[W_direct_same] = _same();

	// The cartridge at its cached address. A block moves where one just read and freed was: its lines are still in
	// the cache, and the block's bytes were copied behind it.
	static const mm_malloc_rule_t cached[] = { { 0, { MM_ZONE_DRAM_CART_CACHED } } };

	if (dram_cart_size_get() != 0) {
		_rules_set(cached, 1);
		uint8_t * const a = malloc(70000);
		void * const guard = malloc(16);
		_keep(guard);
		uint8_t * const x = malloc(80000);

		_record[W_cached_address] = (uint32_t)(uintptr_t)a;
		_bytes_set(a, 70000, 7);
		_bytes_set(x, 80000, 8);
		// Its first KB in the cache.
		const uint32_t stale = _bytes_bad(x, 1024, 8);
		// Both addresses go through an empty asm: GCC knows realloc and takes its result for no block the program
		// had, so it answered the comparison below with false at compile time (measured, GCC 14.3 at -O2 with LTO).
		uintptr_t x_at = (uintptr_t)x;
		__asm__ volatile ("" : "+r" (x_at));
		free(x);
		uint8_t * const to = realloc(a, 80000);
		uintptr_t to_at = (uintptr_t)to;
		__asm__ volatile ("" : "+r" (to_at));
		_record[W_cached_stale] = (to != NULL) ? _bytes_bad(to, 1024, 7) : 1;
		_record[W_cached_moved_to_freed] = (to_at == x_at) ? 1 : 0;
		_record[W_cached_bad] = stale + ((to != NULL) ? _bytes_bad(to, 70000, 7) : 1);
		free(to);
		free(guard);
	}

	_record[W_cached_same] = _same();
	// liblayer2d's draw list under a rule that sends everything to low work RAM: its command tables, which the SCU's
	// DMA reads, stay in high work RAM, and its three other blocks follow the rule.
	static const mm_malloc_rule_t low_first[] = { { 0, { MM_ZONE_LWRAM, MM_ZONE_HWRAM } } };

	_rules_set(low_first, 1);
	const uint32_t hwram_used = _state_of(MM_STATS_TYPE_USER).used;
	const uint32_t lwram_used = _state_of(MM_STATS_TYPE_LWRAM).used;
	const bool listed = draw_list_init();

	_record[W_list_hwram] = listed ? (_state_of(MM_STATS_TYPE_USER).used - hwram_used) : 0;
	_record[W_list_lwram] = _state_of(MM_STATS_TYPE_LWRAM).used - lwram_used;
	_record[W_done] = MALLOC_RULE_DONE;
}

int
main(void)
{
	_record = (volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + MALLOC_RULE_RECORD_OFFSET);

	for (uint32_t i = 0; i < W_COUNT; i++) {
		_record[i] = 0;
	}

	_test();

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();
}
