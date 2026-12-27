/**
 *    Name:         main.c
 *    Description:  The disc the native emulator's heap reader is checked on (cheviman/saturn-chevoz#263): known
 *                  allocations on known frames in the three heaps, one block that a scene never frees, and after each
 *                  step the program's own mm_stats figures over the SCI. The control, heaps_probe_control, frees that
 *                  block. It needs a RAM cartridge (the emulator's --cart ram-4m).
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Each step runs at the start of a vertical blank, STEP_FIELDS apart, and ends with the lines
 *        H <step> <heap> <used bytes> <free bytes> <largest free> <used blocks> <free blocks>
 *    heap 1 the program's, 2 low work RAM's, 3 the cartridge's (mm_stats_type_t). Then "H end".
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>

#include <janus.h>
#include <dram-cart.h>
#include <mm/dram_cart_heap.h>
#include <mm/lwram.h>
#include <mm/mm_stats.h>

#define STEP_FIELDS	8

/* Each caller has to stay a function of its own: the reader names them */
#define CALLER		__noinline __attribute__((__noclone__))

typedef struct figures {
	size_t used;
	size_t unused;
	size_t largest;
	uint32_t used_blocks;
	uint32_t free_blocks;
} figures_t;

/* volatile: an allocation whose pointer nobody reads could be removed */
static void * volatile _kept[8];

static void
_walker(const mm_stats_walk_entry_t *entry)
{
	figures_t * const figures = entry->work;

	if (entry->used) {
		figures->used += entry->size;
		figures->used_blocks++;
		return;
	}

	figures->unused += entry->size;
	figures->free_blocks++;
	if (entry->size > figures->largest) {
		figures->largest = entry->size;
	}
}

static void
_report(uint32_t step)
{
	for (mm_stats_type_t type = MM_STATS_TYPE_USER; type <= MM_STATS_TYPE_DRAM_CART; type++) {
		if (type == MM_STATS_TYPE_JANUS) {
			continue;
		}

		figures_t figures = { 0 };

		mm_stats_type_walk(type, _walker, &figures);
		dbgio_printf("H %lu %lu %lu %lu %lu %lu %lu\n", step, (uint32_t)type, (uint32_t)figures.used,
		    (uint32_t)figures.unused, (uint32_t)figures.largest, figures.used_blocks, figures.free_blocks);
	}
}

static CALLER void
heaps_first(void)
{
	_kept[0] = malloc(1000);
	_kept[1] = malloc(2000);
	_kept[2] = lwram_malloc(4096);
	_kept[3] = dram_cart_malloc(8192);
}

static CALLER void
heaps_second(void)
{
	free(_kept[0]);
	_kept[0] = calloc(3, 100);
	_kept[4] = memalign(64, 500);
}

static CALLER void
heaps_third(void)
{
	_kept[1] = realloc(_kept[1], 5000);
	_kept[2] = lwram_realloc(_kept[2], 6000);
	_kept[3] = dram_cart_realloc(_kept[3], 100);
}

/* A scene's memory: three blocks it frees and one it forgets */
static CALLER void
scene_load(void)
{
	_kept[5] = malloc(3000);
	_kept[6] = lwram_malloc(700);
}

static CALLER void
scene_load_leaky(void)
{
	_kept[7] = malloc(12340);
}

static CALLER void
scene_unload(void)
{
	free(_kept[5]);
	lwram_free(_kept[6]);
#ifdef HEAPS_PROBE_CONTROL
	free(_kept[7]);
#endif
}

static CALLER void
heaps_last(void)
{
	free(_kept[0]);
	free(_kept[1]);
	free(_kept[4]);
	lwram_free(_kept[2]);
	dram_cart_free(_kept[3]);
}

int
main(void)
{
	static void (* const steps[])(void) = {
		heaps_first, heaps_second, heaps_third, scene_load, scene_load_leaky, scene_unload, heaps_last
	};

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_SCI);
	dram_cart_init();

	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t i = 0; i < (sizeof(steps) / sizeof(steps[0])); i++) {
		vdp2_tvmd_vblank_in_next_wait(STEP_FIELDS);
		steps[i]();
		_report(i + 1);
	}

	vdp2_tvmd_vblank_in_next_wait(STEP_FIELDS);
	dbgio_puts("H end\n");

	while (true) {
		vdp2_tvmd_vblank_in_next_wait(1);
	}
}
