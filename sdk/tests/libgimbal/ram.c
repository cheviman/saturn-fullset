/**
 *    Name:         ram.c
 *    Description:  What libGimbal's type registry takes of work RAM (#95): the heap malloc's pool holds before and
 *                  after the registry's first use, printed through the SCI for sdk/tests/libgimbal.py
 *    Version:      0.1.0
 *    Created:      05-12-2026
 *    Modified:     05-12-2026
 *    Author:       Sebastian Toyos
 *
 *    GblType_count() is the registry's first use: libGimbal initializes it on the first call to the type API
 *    (gimbal_type_.h's GBL_TYPE_ENSURE_INITIALIZED_), building its hash set, the builtin types' list, the
 *    property, signal and variant tables and the builtin types. libGimbal runs nothing before main (no
 *    GBL_INITIALIZER in its library), so the heap before the call holds only what Janus took. The heap is
 *    counted by TLSF's own blocks (mm_stats_walk), so a block's header and alignment are in the bytes.
 *    RAM_BASELINE builds the same program without the call: the code and data libGimbal adds are the
 *    difference of the two programs' sections, measured on the ELF, as LTO leaves no archive to read them by.
 */

#include <stdio.h>
#include <stddef.h>
#include <stdint.h>

#include <mm/mm_stats.h>

#ifndef RAM_BASELINE
#include <gimbal/meta/types/gimbal_type.h>
#endif

typedef struct heap_count {
	size_t blocks;
	size_t bytes;
} heap_count_t;

static void
_heap_walk(const mm_stats_walk_entry_t *entry)
{
	heap_count_t *count = entry->work;

	if ((entry->pool_type == MM_STATS_TYPE_USER) && entry->used) {
		count->blocks++;
		count->bytes += entry->size;
	}
}

int
main(void)
{
	heap_count_t before = { 0, 0 };
	heap_count_t after = { 0, 0 };
	size_t types = 0;

	mm_stats_walk(_heap_walk, &before);
#ifndef RAM_BASELINE
	types = GblType_count();
#endif
	mm_stats_walk(_heap_walk, &after);

	printf("LIBGIMBAL_RAM types=%lu heap_before_blocks=%lu heap_before_bytes=%lu heap_after_blocks=%lu "
		"heap_after_bytes=%lu\n", (unsigned long)types, (unsigned long)before.blocks, (unsigned long)before.bytes,
		(unsigned long)after.blocks, (unsigned long)after.bytes);
	printf("LIBGIMBAL_RAM_END\n");

	return 0;
}
