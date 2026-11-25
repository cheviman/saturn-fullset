/**
 *    Name:         main.c
 *    Description:  The low work RAM allocator's test disc (#39): the blocks it asks for and where it leaves what it
 *                  saw of them, as lwram_test.h's record.
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mm/lwram.h>
#include <mm/mm_stats.h>
#include <mm/tlsf.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "lwram_test.h"

// The control: the same program on malloc's calls, whose blocks are in high work RAM. Janus's libc has memalign
// (libc/stdlib/memalign.c) but no header of the toolchain's declares it.
#ifdef LWRAM_CONTROL_MALLOC
extern void *memalign(size_t align, size_t n);
#define lwram_malloc(n)		malloc(n)
#define lwram_memalign(a, n)	memalign(a, n)
#define lwram_realloc(o, n)	realloc(o, n)
#define lwram_free(a)		free(a)
#define lwram_heap_present()	(true)
#endif

static volatile uint32_t *_record;

#ifndef LWRAM_STACK
static uint8_t *_blocks[LWRAM_BLOCKS];
static const uint32_t _sizes[LWRAM_BLOCKS] = {
	LWRAM_SIZE_0,
	LWRAM_SIZE_1,
	LWRAM_SIZE_2,
	LWRAM_SIZE_3,
	LWRAM_SIZE_4,
	LWRAM_SIZE_5,
	LWRAM_SIZE_6,
	LWRAM_SIZE_7,
	LWRAM_SIZE_8,
	LWRAM_ALIGNED_SIZE_0,
	LWRAM_ALIGNED_SIZE_1,
	LWRAM_REALLOC_TO
};

static uint32_t _fill[2][LWRAM_FILL_TRIES];
static uint32_t _walk_entries;
static uint32_t _walk_used;
static uint32_t _walk_used_bytes;
static uint32_t _walk_free_bytes;
static uint32_t _walk_found;

// mm_stats_walk also walks malloc's heap and Janus's own pool: only low work RAM's entries are counted, so on the
// control disc, which has no such heap, every count stays 0.
static void
_walker(const mm_stats_walk_entry_t *entry)
{
	if (entry->pool_type != MM_STATS_TYPE_LWRAM) {
		return;
	}

	_walk_entries++;
	if (entry->used) {
		_walk_used++;
		_walk_used_bytes += entry->size;
		for (uint32_t k = 0; k < LWRAM_BLOCKS; k++) {
			if (_blocks[k] && entry->address == (uintptr_t)_blocks[k] && entry->size >= _sizes[k]) {
				_walk_found++;
				break;
			}
		}
	} else {
		_walk_free_bytes += entry->size;
	}
}
#endif

void
main(void)
{
	_record = (volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + LWRAM_RECORD_OFFSET);
	for (uint32_t i = 0; i < LWRAM_RECORD_WORDS; i++) {
		_record[i] = 0;
	}

#ifdef LWRAM_STACK
	_record[LWRAM_W_PRESENT] = lwram_heap_present() ? 1 : 0;
	uint32_t nulls = 0;
	if (lwram_malloc(LWRAM_SIZE_4) == NULL) {
		nulls++;
	}
	if (lwram_memalign(LWRAM_ALIGN_0, LWRAM_ALIGNED_SIZE_0) == NULL) {
		nulls++;
	}
	if (lwram_realloc(NULL, LWRAM_SIZE_4) == NULL) {
		nulls++;
	}
	lwram_free(NULL);
	if (lwram_malloc(LWRAM_SIZE_4) == NULL) {
		nulls++;
	}
	_record[LWRAM_W_NULLS] = nulls;
	_record[LWRAM_W_DONE] = LWRAM_DONE;
	while (true) {
	}
#else
	_record[LWRAM_W_PRESENT] = lwram_heap_present() ? 1 : 0;
	_record[LWRAM_W_TLSF_SIZE] = tlsf_size();

	for (uint32_t k = 0; k < LWRAM_MALLOC_BLOCKS; k++) {
		_blocks[k] = lwram_malloc(_sizes[k]);
	}
	_blocks[LWRAM_MALLOC_BLOCKS] = lwram_memalign(LWRAM_ALIGN_0, LWRAM_ALIGNED_SIZE_0);
	_blocks[LWRAM_MALLOC_BLOCKS + 1] = lwram_memalign(LWRAM_ALIGN_1, LWRAM_ALIGNED_SIZE_1);
	uint8_t *old = lwram_malloc(LWRAM_REALLOC_FROM);
	if (old != NULL) {
		for (uint32_t i = 0; i < LWRAM_REALLOC_FROM; i++) {
			old[i] = LWRAM_PATTERN(LWRAM_REALLOC_BLOCK, i);
		}
	}
	_record[LWRAM_W_REALLOC_OLD] = (uint32_t)(uintptr_t)old;
	_blocks[LWRAM_REALLOC_BLOCK] = lwram_realloc(old, LWRAM_REALLOC_TO);

	// Every read back goes through the cache-through partition (A31-A29 = 001, SH7604 hardware manual p.216): the
	// SH-2's cache could answer from the copy this CPU wrote, not from what low work RAM holds.
	uint32_t kept = 0;
	if (_blocks[LWRAM_REALLOC_BLOCK]) {
		for (uint32_t i = 0; i < LWRAM_REALLOC_FROM; i++) {
			uint8_t v = *(volatile uint8_t *)((uintptr_t)&_blocks[LWRAM_REALLOC_BLOCK][i] | CPU_CACHE_THROUGH);
			if (v != LWRAM_PATTERN(LWRAM_REALLOC_BLOCK, i)) {
				kept++;
			}
		}
	}
	_record[LWRAM_W_REALLOC_KEPT] = kept;

	for (uint32_t k = 0; k < LWRAM_BLOCKS; k++) {
		_record[LWRAM_W_BLOCK + k] = (uint32_t)(uintptr_t)_blocks[k];
		if (_blocks[k]) {
			for (uint32_t i = 0; i < _sizes[k]; i++) {
				_blocks[k][i] = LWRAM_PATTERN(k, i);
			}
		}
	}

	_walk_entries = 0;
	_walk_used = 0;
	_walk_used_bytes = 0;
	_walk_free_bytes = 0;
	_walk_found = 0;
	mm_stats_walk(_walker, NULL);
	_record[LWRAM_W_WALK_ENTRIES] = _walk_entries;
	_record[LWRAM_W_WALK_USED] = _walk_used;
	_record[LWRAM_W_WALK_USED_BYTES] = _walk_used_bytes;
	_record[LWRAM_W_WALK_FREE_BYTES] = _walk_free_bytes;
	_record[LWRAM_W_WALK_FOUND] = _walk_found;

	// The patterns sit a second before they are read back: what is checked is what the memory kept, not what a
	// write just left on the bus.
	for (uint32_t f = 0; f < LWRAM_WAIT_FRAMES; f++) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	for (uint32_t k = 0; k < LWRAM_BLOCKS; k++) {
		uint32_t bad = 0;
		if (_blocks[k]) {
			for (uint32_t i = 0; i < _sizes[k]; i++) {
				uint8_t v = *(volatile uint8_t *)((uintptr_t)&_blocks[k][i] | CPU_CACHE_THROUGH);
				if (v != LWRAM_PATTERN(k, i)) {
					bad++;
				}
			}
		}
		_record[LWRAM_W_BAD + k] = bad;
	}

	for (uint32_t k = 0; k < LWRAM_BLOCKS; k++) {
		lwram_free(_blocks[k]);
	}

	uint32_t fill_counts[2] = { 0, 0 };
	uint32_t fill_ins[2] = { 0, 0 };
	uint32_t fill_same = 0;
	for (uint32_t round = 0; round < 2; round++) {
		uint32_t count = 0;
		uint32_t in = 0;
		while (count < LWRAM_FILL_TRIES) {
			uint8_t *p = lwram_malloc(LWRAM_FILL_SIZE);
			if (p == NULL) {
				break;
			}
			_fill[round][count] = (uint32_t)(uintptr_t)p;
			if ((uintptr_t)p >= LWRAM(0) && (uintptr_t)p < LWRAM(LWRAM_SIZE)) {
				in++;
			}
			count++;
		}
		fill_counts[round] = count;
		fill_ins[round] = in;
		if (round == 1) {
			for (uint32_t j = 0; j < count; j++) {
				if (_fill[1][j] == _fill[0][j]) {
					fill_same++;
				}
			}
		}
		for (uint32_t j = 0; j < count; j++) {
			lwram_free((void *)(uintptr_t)_fill[round][j]);
		}
	}
	_record[LWRAM_W_FILL1_COUNT] = fill_counts[0];
	_record[LWRAM_W_FILL1_IN] = fill_ins[0];
	_record[LWRAM_W_FILL2_COUNT] = fill_counts[1];
	_record[LWRAM_W_FILL2_IN] = fill_ins[1];
	_record[LWRAM_W_FILL2_SAME] = fill_same;

	void *m = malloc(LWRAM_SIZE_4);
	_record[LWRAM_W_MALLOC] = (uint32_t)(uintptr_t)m;
	_record[LWRAM_W_DONE] = LWRAM_DONE;
	while (true) {
	}
#endif
}
