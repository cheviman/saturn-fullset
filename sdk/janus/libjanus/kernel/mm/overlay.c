/**
 *    Name:         overlay.c
 *    Description:  Code overlays (#905): overlay_load() reads one of the program's overlays, <NAME>.OVL in the disc's
 *                  root, into the overlays' region and checks it against the program's own link before it can run;
 *                  overlay_load_start() and overlay_load_poll() do it in the background, with cd_read (#908).
 *    Version:      0.3.0
 *    Created:      21-12-2026
 *    Modified:     26-12-2026 (0.3.0: overlay_unload(), #1059); 21-12-2026 (0.2.0: overlay_load_start(), overlay_load_poll() and overlay_files_find(), #908);
 *                  21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <cd-block.h>
#include <cd-block/read.h>
#include <cpu/cache.h>
#include <crc.h>

#include "fs/cd/cdfs.h"
#include "overlay.h"
#include "overlay_file.h"

// What the build writes for a program with overlays (saturn.cmake): the table and the files' FADs, in
// <program>.overlays.c, and the region and the build id, in the program's copy of janus.x. A program that calls
// overlay_load() without overlays doesn't link: these are undefined.
extern const overlay_entry_t __janus_overlay_table[];
extern const uint32_t __janus_overlay_count;
// Each overlay's file's first sector once it has been found, 0 before (a data track's sectors start at FAD 150).
extern fad_t __janus_overlay_fads[];
extern uint8_t __janus_overlay_region_start[];
extern uint8_t __janus_overlay_region_end[];
extern const uint8_t __janus_build_id[];

// The table's index of the overlay in the region, or OVERLAY_NONE.
#define OVERLAY_NONE			0xFFFFFFFFUL

// The bytes one overlay_load_poll() takes the CRC of, at most: three sectors, as many as come between two
// cd_read_update()s by default (CD_READ_SECTORS_PER_UPDATE_DEFAULT), so a program that calls it once a frame has the
// CRC a frame behind the read. 9.47 cycles a byte on the native (fs_load.c), 2.2 ms at 26.85 MHz. //? On the console.
#define POLL_CRC_BYTES			(CD_READ_SECTORS_PER_UPDATE_DEFAULT * CDFS_SECTOR_SIZE)

static uint32_t _loaded = OVERLAY_NONE;

// The load in the background: its overlay, or OVERLAY_NONE with none under way; the bytes of the region whose CRC is
// taken, from its start, and the CRC so far (the header isn't in it); and its read.
static struct {
	uint32_t index;
	uint32_t checked;
	crc_t crc;
	cd_read_t read;
} _load = {
	.index = OVERLAY_NONE
};

// What overlay_load_poll() gives with no load under way: how the last one ended, or that overlay_unload() came
// after it.
static int _result = 0;

// The table's index of the overlay of that name, or OVERLAY_NONE.
static uint32_t
_index_get(const char *name)
{
	for (uint32_t index = 0; index < __janus_overlay_count; index++) {
		if (strcmp(__janus_overlay_table[index].name, name) == 0) {
			return index;
		}
	}

	return OVERLAY_NONE;
}

static uint32_t
_size_get(uint32_t index)
{
	return (uint32_t)(uintptr_t)__janus_overlay_table[index].size;
}

// A CD block call's value as overlay.h gives it, negative: most statuses are already, but a refused command's (0xFF)
// and that of a sector whose data never came (0xAA) are above 0, where OVERLAY_BUSY is.
static int
_cd_error(int status)
{
	if (status == CD_READ_STATUS_TIMEOUT) {
		return CD_BLOCK_ERROR_TIMEOUT;
	}

	return (status > 0) ? -status : status;
}

// The overlay's file, into __janus_overlay_fads: looked for on the disc once, and found only if it has the size the
// link gave the overlay.
static int
_file_find(uint32_t index)
{
	if (__janus_overlay_fads[index] != 0) {
		return 0;
	}

	// As open() does it (libc/sys/file.c): only if nothing has, since it empties the CD block's partitions.
	if (!cd_block_initialized()) {
		const int ret = cd_block_init();

		if (ret != 0) {
			return _cd_error(ret);
		}
	}

	cdfs_path_entry_t file;
	const int found = cdfs_path_find(__janus_overlay_table[index].file, &file);

	if (found != 0) {
		return found;
	}

	// The size before the read: the link keeps every overlay within the region (its ASSERT), so a file of
	// another size is another build's, and one bigger than the region would be read past it.
	const uint32_t size = _size_get(index);
	const uint32_t region_size = (uint32_t)(__janus_overlay_region_end - __janus_overlay_region_start);

	if ((file.type != CDFS_ENTRY_TYPE_FILE) || (file.size != size) || (size > region_size) ||
	    (size < OVERLAY_FILE_HEADER_SIZE)) {
		return OVERLAY_ERROR_SIZE;
	}

	__janus_overlay_fads[index] = file.starting_fad;

	return 0;
}

// The header the link and satpack overlay wrote (overlay_file.h), against what this program's link says of the
// overlay at index.
static int
_header_check(const uint8_t *header, uint32_t index)
{
	if ((overlay_file_word_get(&header[OVERLAY_FILE_OFFSET_MAGIC]) != OVERLAY_FILE_MAGIC) ||
	    (header[OVERLAY_FILE_OFFSET_VERSION] != OVERLAY_FILE_VERSION) ||
	    (header[OVERLAY_FILE_OFFSET_INDEX] != index) ||
	    (header[OVERLAY_FILE_OFFSET_ZERO] != 0) ||
	    (overlay_file_word_get(&header[OVERLAY_FILE_OFFSET_SIZE]) != _size_get(index))) {
		return OVERLAY_ERROR_HEADER;
	}

	// The program's own build id is in its note, after the note's own header (overlay_file.h).
	if (memcmp(&header[OVERLAY_FILE_OFFSET_BUILD_ID], &__janus_build_id[OVERLAY_FILE_NOTE_ID_OFFSET],
	    OVERLAY_FILE_BUILD_ID_SIZE) != 0) {
		return OVERLAY_ERROR_BUILD;
	}

	return 0;
}

// The region empty, to be written: it holds no overlay until the checks pass. A load in the background is dropped, its
// read taken back, so nothing else writes there once this returns (cd_read_cancel()).
static void
_region_empty(void)
{
	if (_load.index != OVERLAY_NONE) {
		cd_read_cancel(&_load.read);
		_load.index = OVERLAY_NONE;
	}
	_loaded = OVERLAY_NONE;
}

// The overlay's file is in the region whole, and the bytes after its header have this CRC: it is loaded if all of it is
// what this program's link made.
static int
_region_check(uint32_t index, crc_t crc)
{
	const uint8_t *const header = __janus_overlay_region_start;
	const int checked = _header_check(header, index);

	if (checked != 0) {
		return checked;
	}

	if (crc != header[OVERLAY_FILE_OFFSET_CRC]) {
		return OVERLAY_ERROR_CRC;
	}

	// The CPU's cache may hold lines of the region's previous overlay: the code fetched from it must be what was
	// read (the cache is write-through, so the read's writes reached memory; SH7604 hardware manual, section 8).
	cpu_cache_purge();

	_loaded = index;

	return 0;
}

// The file read into the region and checked, the program stopped meanwhile.
static int
_region_load(uint32_t index)
{
	const int found = _file_find(index);

	if (found != 0) {
		return found;
	}

	// Exactly size bytes: the last sector's rest isn't written (cd_block_sectors_read), so what follows the
	// overlay in the region keeps what it had.
	uint8_t *const region = __janus_overlay_region_start;
	const uint32_t size = _size_get(index);
	const int read = cd_block_sectors_read(__janus_overlay_fads[index], region, size);

	if (read != 0) {
		return _cd_error(read);
	}

	return _region_check(index, crc_calculate(&region[OVERLAY_FILE_HEADER_SIZE], size - OVERLAY_FILE_HEADER_SIZE));
}

int
overlay_files_find(void)
{
	for (uint32_t index = 0; index < __janus_overlay_count; index++) {
		const int found = _file_find(index);

		if (found != 0) {
			return found;
		}
	}

	return 0;
}

int
overlay_load(const char *name)
{
	const uint32_t index = _index_get(name);

	if (index == OVERLAY_NONE) {
		return OVERLAY_ERROR_UNKNOWN;
	}

	if (index != _loaded) {
		_region_empty();
		_result = _region_load(index);

		return _result;
	}

	return 0;
}

int
overlay_load_start(const char *name, int8_t priority)
{
	const uint32_t index = _index_get(name);

	if (index == OVERLAY_NONE) {
		return OVERLAY_ERROR_UNKNOWN;
	}

	if (index == _loaded) {
		return 0;
	}

	if (index == _load.index) {
		return OVERLAY_BUSY;
	}

	_region_empty();
	_result = _file_find(index);

	if (_result != 0) {
		return _result;
	}

	// Its members one by one, never the whole of it: a read just taken back is still in cd-block_read.c's list of those
	// to tell, linked by the rest of its members, until cd_read_start() takes it out.
	_load.read.fad = __janus_overlay_fads[index];
	_load.read.offset = 0;
	_load.read.length = _size_get(index);
	_load.read.buffer = __janus_overlay_region_start;
	_load.read.done = NULL;
	_load.read.work = NULL;
	_load.read.priority = priority;
	_load.read.cut = false;

	const int32_t started = cd_read_start(&_load.read);

	if (started != CD_READ_OK) {
		_result = (started == CD_READ_ERROR_STREAM) ? OVERLAY_ERROR_STREAM : OVERLAY_ERROR_STATE;

		return _result;
	}

	_load.index = index;
	_load.checked = OVERLAY_FILE_HEADER_SIZE;
	_load.crc = 0;

	return OVERLAY_BUSY;
}

int
overlay_load_poll(void)
{
	if (_load.index == OVERLAY_NONE) {
		return _result;
	}

	// The state before the bytes: a read seen done has all of them in.
	const cd_read_state_t state = _load.read.state;
	const uint32_t bytes = _load.read.bytes;

	if ((state != CD_READ_STATE_QUEUED) && (state != CD_READ_STATE_READING) && (state != CD_READ_STATE_DONE)) {
		_result = _cd_error((int)_load.read.error);
		_load.index = OVERLAY_NONE;

		return _result;
	}

	// The CRC goes behind the read, a piece a call: taken whole at the end it would stop the program for 36 ms with an
	// overlay of 100 KB. What cd_read says is in is in memory, and not in this CPU's cache as it was before.
	if (bytes > _load.checked) {
		const uint32_t left = bytes - _load.checked;
		const uint32_t piece = (left < POLL_CRC_BYTES) ? left : POLL_CRC_BYTES;

		_load.crc = crc_update(_load.crc, &__janus_overlay_region_start[_load.checked], piece);
		_load.checked += piece;
	}

	if ((state != CD_READ_STATE_DONE) || (_load.checked < _size_get(_load.index))) {
		return OVERLAY_BUSY;
	}

	const uint32_t index = _load.index;

	_load.index = OVERLAY_NONE;
	_result = _region_check(index, _load.crc);

	return _result;
}

void
overlay_unload(void)
{
	_region_empty();
	// Never the 0 the last load may have left: the poll's 0 is a program's leave to call into the overlay.
	_result = OVERLAY_ERROR_UNLOADED;
}

const char *
overlay_loaded(void)
{
	if (_loaded == OVERLAY_NONE) {
		return NULL;
	}

	return __janus_overlay_table[_loaded].name;
}
