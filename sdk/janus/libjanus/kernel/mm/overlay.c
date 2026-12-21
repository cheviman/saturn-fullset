/**
 *    Name:         overlay.c
 *    Description:  Code overlays (#905): overlay_load() reads one of the program's overlays, <NAME>.OVL in the disc's
 *                  root, into the overlays' region and checks it against the program's own link before it can run.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <cd-block.h>
#include <cpu/cache.h>
#include <crc.h>

#include "fs/cd/cdfs.h"
#include "overlay.h"
#include "overlay_file.h"

// What the build writes for a program with overlays (saturn.cmake): the table, in <program>.overlays.c, and the
// region and the build id, in the program's copy of janus.x. A program that calls overlay_load() without overlays
// doesn't link: these are undefined.
extern const overlay_entry_t __janus_overlay_table[];
extern const uint32_t __janus_overlay_count;
extern uint8_t __janus_overlay_region_start[];
extern uint8_t __janus_overlay_region_end[];
extern const uint8_t __janus_build_id[];

// The table's index of the overlay in the region, or OVERLAY_NONE.
#define OVERLAY_NONE			0xFFFFFFFFUL

static uint32_t _loaded = OVERLAY_NONE;

// The header the link and satpack overlay wrote (overlay_file.h), against what this program's link says of the
// overlay at index, of size bytes.
static int
_header_check(const uint8_t *header, uint32_t index, uint32_t size)
{
	if ((overlay_file_word_get(&header[OVERLAY_FILE_OFFSET_MAGIC]) != OVERLAY_FILE_MAGIC) ||
	    (header[OVERLAY_FILE_OFFSET_VERSION] != OVERLAY_FILE_VERSION) ||
	    (header[OVERLAY_FILE_OFFSET_INDEX] != index) ||
	    (header[OVERLAY_FILE_OFFSET_ZERO] != 0) ||
	    (overlay_file_word_get(&header[OVERLAY_FILE_OFFSET_SIZE]) != size)) {
		return OVERLAY_ERROR_HEADER;
	}

	// The program's own build id is in its note, after the note's own header (overlay_file.h).
	if (memcmp(&header[OVERLAY_FILE_OFFSET_BUILD_ID], &__janus_build_id[OVERLAY_FILE_NOTE_ID_OFFSET],
	    OVERLAY_FILE_BUILD_ID_SIZE) != 0) {
		return OVERLAY_ERROR_BUILD;
	}

	if (crc_calculate(&header[OVERLAY_FILE_HEADER_SIZE], size - OVERLAY_FILE_HEADER_SIZE) !=
	    header[OVERLAY_FILE_OFFSET_CRC]) {
		return OVERLAY_ERROR_CRC;
	}

	return 0;
}

int
overlay_load(const char *name)
{
	uint32_t index;

	for (index = 0; index < __janus_overlay_count; index++) {
		if (strcmp(__janus_overlay_table[index].name, name) == 0) {
			break;
		}
	}

	if (index == __janus_overlay_count) {
		return OVERLAY_ERROR_UNKNOWN;
	}

	if (index == _loaded) {
		return 0;
	}

	// From here the region is being written: it holds no overlay until the checks pass.
	_loaded = OVERLAY_NONE;

	const overlay_entry_t *const entry = &__janus_overlay_table[index];
	const uint32_t size = (uint32_t)(uintptr_t)entry->size;

	// As open() does it (libc/sys/file.c): only if nothing has, since it empties the CD block's partitions.
	if (!cd_block_initialized()) {
		const int ret = cd_block_init();

		if (ret != 0) {
			return ret;
		}
	}

	cdfs_path_entry_t file;
	const int found = cdfs_path_find(entry->file, &file);

	if (found != 0) {
		return found;
	}

	// The size before the read: the link keeps every overlay within the region (its ASSERT), so a file of
	// another size is another build's, and one bigger than the region would be read past it.
	uint8_t *const region = __janus_overlay_region_start;
	const uint32_t region_size = (uint32_t)(__janus_overlay_region_end - __janus_overlay_region_start);

	if ((file.type != CDFS_ENTRY_TYPE_FILE) || (file.size != size) || (size > region_size) ||
	    (size < OVERLAY_FILE_HEADER_SIZE)) {
		return OVERLAY_ERROR_SIZE;
	}

	// Exactly size bytes: the last sector's rest isn't written (cd_block_sectors_read), so what follows the
	// overlay in the region keeps what it had.
	const int read = cd_block_sectors_read(file.starting_fad, region, size);

	if (read != 0) {
		return read;
	}

	const int checked = _header_check(region, index, size);

	if (checked != 0) {
		return checked;
	}

	// The CPU's cache may hold lines of the region's previous overlay: the code fetched from it must be what was
	// read (the cache is write-through, so the read's writes reached memory; SH7604 hardware manual, section 8).
	cpu_cache_purge();

	_loaded = index;

	return 0;
}

const char *
overlay_loaded(void)
{
	if (_loaded == OVERLAY_NONE) {
		return NULL;
	}

	return __janus_overlay_table[_loaded].name;
}
