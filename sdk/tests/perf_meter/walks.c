/**
 *    Name:         walks.c
 *    Description:  How many times one page of the performance meter walks each heap (#605): a program with a block in
 *                  each of the heaps shows the meter for one page's updates, with TLSF's walks counted (tlsf_count.c),
 *                  and leaves the counts in VDP2 VRAM for sdk/tests/perf_meter.py.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <stdlib.h>

#include <mm/dram_cart_heap.h>
#include <mm/lwram.h>
#include <mm/mm_stats.h>
#include <perf_meter.h>

#include "perf_meter_test.h"
#include "tlsf_count.h"

#define RECORD		((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + TEST_RECORD_OFFSET))

// Which heap each pool walked is: the pool of an entry's walk is the last one tlsf_count.c saw.
static tlsf_count_t _page[TLSF_COUNT_POOLS];
static uint32_t _walks_before[TLSF_COUNT_POOLS];

static void
_type_walker(const mm_stats_walk_entry_t *entry)
{
	for (uint32_t i = 0; i < TLSF_COUNT_POOLS; i++) {
		// The walk in progress is the one whose count has grown and isn't given a heap yet.
		if (tlsf_counts[i].walks != _walks_before[i]) {
			const uint32_t type = (uint32_t)entry->pool_type;

			_walks_before[i] = tlsf_counts[i].walks;
			RECORD[TEST_W_WALKS + (TEST_WALK_WORDS * type)] = _page[i].walks;
			RECORD[TEST_W_WALKS + (TEST_WALK_WORDS * type) + 1] = _page[i].blocks;
		}
	}
}

static void
_frame_wait(void)
{
	vdp2_sync();
	vdp2_sync_wait();
}

void
main(void)
{
	const perf_meter_config_t config = {
		.row = TEST_SCREEN_ROW
	};

	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
	_frame_wait();

	perf_meter_init(&config);

	dram_cart_init();
	if ((malloc(TEST_HEAP_A) == NULL) || (lwram_malloc(TEST_LWRAM) == NULL) ||
	    (dram_cart_malloc(TEST_CART) == NULL)) {
		abort();
	}

	for (uint32_t i = 0; i < TLSF_COUNT_POOLS; i++) {
		tlsf_counts[i] = (tlsf_count_t){ 0 };
	}

	// One page: the figures' update and one for each row are fewer than the period.
	perf_meter_shown_set(true);
	for (uint32_t u = 0; u < PERF_METER_PERIOD; u++) {
		perf_meter_update();
		_frame_wait();
	}

	for (uint32_t i = 0; i < TLSF_COUNT_POOLS; i++) {
		_page[i] = tlsf_counts[i];
		_walks_before[i] = tlsf_counts[i].walks;
	}
	for (uint32_t w = 0; w < (TEST_WALK_WORDS * TLSF_COUNT_POOLS); w++) {
		RECORD[TEST_W_WALKS + w] = 0;
	}
	mm_stats_walk(_type_walker, NULL);
	RECORD[TEST_W_DONE] = TEST_DONE;

	while (true) {
	}
}
