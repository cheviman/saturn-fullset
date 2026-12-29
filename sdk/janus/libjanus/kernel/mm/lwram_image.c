/**
 *    Name:         lwram_image.c
 *    Description:  The program's sections in low work RAM (#502): janus.x's .lwram, read from the disc's LWRAM.BIN,
 *                  and .lwram.bss, zeroed, before the program's constructors.
 *    Version:      0.1.1
 *    Created:      07-12-2026
 *    Modified:     29-12-2026 (0.1.1: its refusals carry no words in a program linked without them, #1149)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <cd-block.h>
#include <cpu/cache.h>
#include <scu/map.h>

#include "fs/cd/cdfs.h"

// The file saturn_add_disc writes beside A.BIN in the disc's root when the program has LOW_WORK_RAM (saturn.cmake).
#define LWRAM_IMAGE_NAME		"LWRAM.BIN"

// The constructors' priority this runs at. GCC keeps 0 to 100 for the implementation (its manual, the constructor
// attribute), and janus-c++.x runs a lower number first, so every constructor of the program's own, 101 and up and
// the default ones, finds its sections in low work RAM loaded.
#define LWRAM_IMAGE_PRIORITY		100

// janus.x's: the loaded part's end (it starts at LWRAM(0)), and .lwram.bss, both multiples of 4.
extern uint8_t __lwram_image_end[];
extern uint32_t __lwram_bss_start[];
extern uint32_t __lwram_bss_end[];

// What a disc with sections in low work RAM can't run without stops it there, with the crash screen's assert text,
// whatever NDEBUG says: the program's code there would be whatever low work RAM held.
static void __noreturn
_fail(const char *why)
{
	__janus_assert_fail(__func__, why);
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wprio-ctor-dtor"

// Not static: saturn.cmake's LOW_WORK_RAM brings this file in with -u ___lwram_image_load, and janus.x stops the
// link of a program with sections there when it is not defined. Runs from _init (__sys_init), after the CPU, SCU,
// SMPC and VDP are set up and before main; user_early_init runs before it, with low work RAM not loaded yet.
void __attribute__ ((constructor (LWRAM_IMAGE_PRIORITY)))
__lwram_image_load(void)
{
	const uint32_t size = (uint32_t)((uintptr_t)__lwram_image_end - LWRAM(0));

	if (size > 0) {
		// As open() does it (libc/sys/file.c): only if nothing has, since it empties the CD block's partitions.
		if (!cd_block_initialized() && (cd_block_init() != 0)) {
			_fail(LWRAM_IMAGE_NAME ": the CD block didn't start");
		}

		cdfs_path_entry_t entry;

		if (cdfs_path_find(LWRAM_IMAGE_NAME, &entry) != 0) {
			_fail(LWRAM_IMAGE_NAME ": not in the disc's root");
		}

		// A file of another size is another build's: what the program's code there would be is not known.
		if ((entry.type != CDFS_ENTRY_TYPE_FILE) || (entry.size != size)) {
			_fail(LWRAM_IMAGE_NAME ": not the size of the program's sections in low work RAM");
		}

		// Exactly size bytes: the last sector's rest isn't written (cd_block_sectors_read), so a stack right
		// above .lwram.bss keeps its frames.
		if (cd_block_sectors_read(entry.starting_fad, (void *)LWRAM(0), size) != 0) {
			_fail(LWRAM_IMAGE_NAME ": the read failed");
		}
	}

	for (uint32_t *bss = __lwram_bss_start; bss < __lwram_bss_end; bss++) {
		*bss = 0x00000000;
	}

	// The SH-2's cache may hold lines of these addresses from before the load (the cache is write-through, so the
	// writes themselves reached memory, SH7604 hardware manual, section 8): code fetched from them must be what
	// was read.
	cpu_cache_purge();
}

#pragma GCC diagnostic pop
