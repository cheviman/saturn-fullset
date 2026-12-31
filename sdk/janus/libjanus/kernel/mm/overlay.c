/**
 *    Name:         overlay.c
 *    Description:  Code overlays (#905): overlay_load() reads one of the program's overlays, <NAME>.OVL in the disc's
 *                  root, into its region and checks it against the program's own link before it can run;
 *                  overlay_load_start() and overlay_load_poll() do it in the background, with cd_read (#908); and
 *                  overlay_load_begin() and overlay_load_end() check the bytes the program brings (#1267).
 *    Version:      0.6.0
 *    Created:      21-12-2026
 *    Modified:     31-12-2026 (0.6.0: an overlay whose bytes the program brings, #1267); 29-12-2026 (0.5.0: overlay_slave_purge_set(), #1201); 28-12-2026 (0.4.0: several regions, each with its own overlay and load, #1119); 26-12-2026 (0.3.0: overlay_unload(), #1059); 21-12-2026 (0.2.0: overlay_load_start(), overlay_load_poll() and overlay_files_find(), #908);
 *                  21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <cd-block.h>
#include <cd-block/read.h>
#include <cpu/cache.h>
#include <cpu/job.h>
#include <crc.h>

#include "fs/cd/cdfs.h"
#include "overlay.h"
#include "overlay_file.h"

// What the build writes for a program with overlays (saturn.cmake): the table, the files' FADs and the regions, in
// <program>.overlays.c, and the build id, in the program's copy of janus.x. A program that calls overlay_load()
// without overlays doesn't link: these are undefined.
extern const overlay_entry_t __janus_overlay_table[];
extern const uint32_t __janus_overlay_count;
// Each overlay's file's first sector once it has been found, 0 before (a data track's sectors start at FAD 150).
extern fad_t __janus_overlay_fads[];
// Each region with what is in it and its load in the background: no region's calls touch another's (#1119).
extern overlay_region_t __janus_overlay_regions[];
extern const uint32_t __janus_overlay_region_count;
extern const uint8_t __janus_build_id[];

// cpu_job.c's (#1201): a job handed to the slave whatever workers the system uses. Declared here and not in a header,
// as that file's own for the crash handler are: tests/jobs builds a copy of it with the installed headers alone.
extern cpu_job_id_t __cpu_jobs_slave_post(const cpu_job_t *job);

// No index of the table's: no overlay of that name.
#define OVERLAY_NONE			0xFFFFFFFFUL

// The bytes one overlay_load_poll() takes the CRC of, at most: three sectors, as many as come between two
// cd_read_update()s by default (CD_READ_SECTORS_PER_UPDATE_DEFAULT), so a program that calls it once a frame has the
// CRC a frame behind the read. 9.47 cycles a byte on the native (fs_load.c), 2.2 ms at 26.85 MHz. //? On the console.
#define POLL_CRC_BYTES			(CD_READ_SECTORS_PER_UPDATE_DEFAULT * CDFS_SECTOR_SIZE)

// Where the room after an overlay starts, a multiple of this from the region's start, itself 16-aligned: a cache line
// (SH7604 hardware manual, section 8), so what the program writes there is in no line of the overlay's.
#define REST_ALIGN			16UL

// overlay_region_t's source, who writes the region in the load under way: cd_read; the program, between
// overlay_load_begin() and its end; or nobody any more, the program's bytes all in and the poll taking their CRC.
#define SOURCE_DISC			0
#define SOURCE_PROGRAM			1
#define SOURCE_WRITTEN			2

// overlay_region_t's purge: the region's load isn't at the slave's purge; or its bytes are checked and the job isn't
// posted yet; or it is.
#define PURGE_NONE			0
#define PURGE_TO_POST			1
#define PURGE_POSTED			2

// The slave's purge of a region whose bytes are in, or NULL with none asked for. Called again until it gives true; with
// wait it gives nothing else. A pointer, and set only by overlay_slave_purge_set(): a program that never calls it has
// no reference to the job system from here, and the link drops it (--gc-sections).
static bool (*_slave_purge)(overlay_region_t *region, bool wait) = NULL;

static void
_slave_cache_purge(void *arg __unused)
{
	cpu_cache_purge();
}

static bool
_slave_purge_step(overlay_region_t *region, bool wait)
{
	if (region->purge == PURGE_TO_POST) {
		static const cpu_job_t job = {
			.run = _slave_cache_purge,
			.where = CPU_JOB_SLAVE
		};
		cpu_job_id_t id;

		// The table is full of the program's jobs: the load that waits does them first, one that doesn't tries at
		// its next poll.
		while ((id = __cpu_jobs_slave_post(&job)) == CPU_JOB_NONE) {
			if (!wait) {
				return false;
			}
			cpu_jobs_wait();
		}
		region->purge_job = id;
		region->purge = PURGE_POSTED;
	}

	if (wait) {
		cpu_jobs_job_wait(region->purge_job);
	} else if (!cpu_jobs_done(region->purge_job)) {
		return false;
	}

	return true;
}

void
overlay_slave_purge_set(bool enabled)
{
	if (enabled && !cpu_jobs_started()) {
		cpu_jobs_init();
	}
	_slave_purge = enabled ? _slave_purge_step : NULL;
}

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

static overlay_region_t *
_overlay_region_get(uint32_t index)
{
	return &__janus_overlay_regions[__janus_overlay_table[index].region];
}

// The region of that name, the program's first one for NULL, or NULL when it has none of that name.
static overlay_region_t *
_region_get(const char *name)
{
	if (name == NULL) {
		return &__janus_overlay_regions[0];
	}

	for (uint32_t index = 0; index < __janus_overlay_region_count; index++) {
		overlay_region_t *const region = &__janus_overlay_regions[index];

		if ((region->name != NULL) && (strcmp(region->name, name) == 0)) {
			return region;
		}
	}

	return NULL;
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
	const overlay_region_t *const region = _overlay_region_get(index);
	const uint32_t region_size = (uint32_t)(region->end - region->start);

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
	    (header[OVERLAY_FILE_OFFSET_ZERO] != 0)) {
		return OVERLAY_ERROR_HEADER;
	}

	// The program's own build id is in its note, after the note's own header (overlay_file.h).
	if (memcmp(&header[OVERLAY_FILE_OFFSET_BUILD_ID], &__janus_build_id[OVERLAY_FILE_NOTE_ID_OFFSET],
	    OVERLAY_FILE_BUILD_ID_SIZE) != 0) {
		return OVERLAY_ERROR_BUILD;
	}

	// After the build's: another build's overlay has its own index and size, and says so as that (#1267), where the
	// bytes come from the program and no file's size was looked at before.
	if ((header[OVERLAY_FILE_OFFSET_INDEX] != index) ||
	    (overlay_file_word_get(&header[OVERLAY_FILE_OFFSET_SIZE]) != _size_get(index))) {
		return OVERLAY_ERROR_HEADER;
	}

	return 0;
}

// The region empty, to be written: it holds no overlay until the checks pass. A load in the background is dropped, its
// read taken back, so nothing else writes there once this returns (cd_read_cancel()).
static void
_region_empty(overlay_region_t *region)
{
	if (region->loading != NULL) {
		// What the program writes itself is the program's to stop.
		if (region->source == SOURCE_DISC) {
			cd_read_cancel(&region->read);
		}
		region->loading = NULL;
	}
	// A purge already posted still runs, and does no harm: the next load posts its own, after its bytes.
	region->purge = PURGE_NONE;
	region->loaded = NULL;
}

// The last step of a load whose bytes are checked: the overlay is in the region once the slave, if asked, has purged its
// cache of what was there. OVERLAY_BUSY while it hasn't, without wait.
static int
_region_in(overlay_region_t *region, uint32_t index, bool wait)
{
	if ((region->purge != PURGE_NONE) && (_slave_purge != NULL) && !_slave_purge(region, wait)) {
		return OVERLAY_BUSY;
	}
	region->purge = PURGE_NONE;
	region->loaded = &__janus_overlay_table[index];

	return 0;
}

// The overlay's file is in its region whole, and the bytes after its header have this CRC: it is loaded if all of it is
// what this program's link made.
static int
_region_check(overlay_region_t *region, uint32_t index, crc_t crc, bool wait)
{
	const uint8_t *const header = region->start;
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

	// After the master's: what the slave's job runs on is this same memory.
	region->purge = (_slave_purge != NULL) ? PURGE_TO_POST : PURGE_NONE;

	return _region_in(region, index, wait);
}

// The CRC-8 of a whole overlay in its region, its header left out.
static crc_t
_region_crc(const overlay_region_t *region, uint32_t size)
{
	return crc_calculate(&region->start[OVERLAY_FILE_HEADER_SIZE], size - OVERLAY_FILE_HEADER_SIZE);
}

// The file read into its region and checked, the program stopped meanwhile.
static int
_region_load(overlay_region_t *region, uint32_t index)
{
	const int found = _file_find(index);

	if (found != 0) {
		return found;
	}

	// Exactly size bytes: the last sector's rest isn't written (cd_block_sectors_read), so what follows the
	// overlay in the region keeps what it had.
	const uint32_t size = _size_get(index);
	const int read = cd_block_sectors_read(__janus_overlay_fads[index], region->start, size);

	if (read != 0) {
		return _cd_error(read);
	}

	return _region_check(region, index, _region_crc(region, size), true);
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

	overlay_region_t *const region = _overlay_region_get(index);

	if (region->loaded != &__janus_overlay_table[index]) {
		_region_empty(region);
		region->result = _region_load(region, index);

		return region->result;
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

	const overlay_entry_t *const entry = &__janus_overlay_table[index];
	overlay_region_t *const region = _overlay_region_get(index);

	if (region->loaded == entry) {
		return 0;
	}

	// One the program is still writing is dropped for the read; once its bytes are all in, it is a load under way.
	if ((region->loading == entry) && (region->source != SOURCE_PROGRAM)) {
		return OVERLAY_BUSY;
	}

	_region_empty(region);
	region->result = _file_find(index);

	if (region->result != 0) {
		return region->result;
	}

	// Its members one by one, never the whole of it: a read just taken back is still in cd-block_read.c's list of those
	// to tell, linked by the rest of its members, until cd_read_start() takes it out.
	region->read.fad = __janus_overlay_fads[index];
	region->read.offset = 0;
	region->read.length = _size_get(index);
	region->read.buffer = region->start;
	region->read.done = NULL;
	region->read.work = NULL;
	region->read.priority = priority;
	region->read.cut = false;

	const int32_t started = cd_read_start(&region->read);

	if (started != CD_READ_OK) {
		region->result = (started == CD_READ_ERROR_STREAM) ? OVERLAY_ERROR_STREAM : OVERLAY_ERROR_STATE;

		return region->result;
	}

	region->loading = entry;
	region->source = SOURCE_DISC;
	region->checked = OVERLAY_FILE_HEADER_SIZE;
	region->crc = 0;

	return OVERLAY_BUSY;
}

void *
overlay_load_begin(const char *name, uint32_t *size)
{
	const uint32_t index = _index_get(name);

	if (index == OVERLAY_NONE) {
		*size = 0;

		return NULL;
	}

	overlay_region_t *const region = _overlay_region_get(index);

	// Emptied even with that overlay in it: the program is about to write there.
	_region_empty(region);
	region->loading = &__janus_overlay_table[index];
	region->source = SOURCE_PROGRAM;
	region->result = OVERLAY_BUSY;
	*size = _size_get(index);

	return region->start;
}

// The end of the program's own writes, for both ways of ending: the region that overlay_load_begin() left to them and
// the overlay's index, or why there is none. A count that isn't the overlay's ends the load, as a file of another size
// does.
static int
_written_end(const char *name, uint32_t bytes, overlay_region_t **region, uint32_t *index)
{
	*index = _index_get(name);

	if (*index == OVERLAY_NONE) {
		return OVERLAY_ERROR_UNKNOWN;
	}

	*region = _overlay_region_get(*index);

	if (((*region)->loading != &__janus_overlay_table[*index]) || ((*region)->source != SOURCE_PROGRAM)) {
		return OVERLAY_ERROR_BEGIN;
	}

	if (bytes != _size_get(*index)) {
		(*region)->loading = NULL;
		(*region)->result = OVERLAY_ERROR_SIZE;

		return OVERLAY_ERROR_SIZE;
	}

	// Before the bytes are looked at: the program may have written them past this CPU's cache, with a DMAC or from
	// the slave, and the cache still holds what was in the region before (SH7604 hardware manual, section 8).
	cpu_cache_purge();

	return 0;
}

int
overlay_load_end(const char *name, uint32_t bytes)
{
	overlay_region_t *region;
	uint32_t index;
	const int written = _written_end(name, bytes, &region, &index);

	if (written != 0) {
		return written;
	}

	region->loading = NULL;
	region->result = _region_check(region, index, _region_crc(region, bytes), true);

	return region->result;
}

int
overlay_load_end_start(const char *name, uint32_t bytes)
{
	overlay_region_t *region;
	uint32_t index;
	const int written = _written_end(name, bytes, &region, &index);

	if (written != 0) {
		return written;
	}

	region->source = SOURCE_WRITTEN;
	region->checked = OVERLAY_FILE_HEADER_SIZE;
	region->crc = 0;

	return OVERLAY_BUSY;
}

int
overlay_region_load_poll(const char *name)
{
	overlay_region_t *const region = _region_get(name);

	if (region == NULL) {
		return OVERLAY_ERROR_REGION;
	}

	if (region->loading == NULL) {
		return region->result;
	}

	// All in and checked, the slave's purge left: nothing of the read is looked at again.
	if (region->purge != PURGE_NONE) {
		const int ended = _region_in(region, (uint32_t)(region->loading - __janus_overlay_table), false);

		if (ended != OVERLAY_BUSY) {
			region->loading = NULL;
			region->result = ended;
		}

		return ended;
	}

	if (region->source == SOURCE_PROGRAM) {
		return OVERLAY_BUSY;
	}

	const uint32_t index = (uint32_t)(region->loading - __janus_overlay_table);
	// The program's bytes are all in once it says so; a read's as it brings them.
	bool all_in = true;
	uint32_t bytes = _size_get(index);

	if (region->source == SOURCE_DISC) {
		// The state before the bytes: a read seen done has all of them in.
		const cd_read_state_t state = region->read.state;

		bytes = region->read.bytes;
		all_in = (state == CD_READ_STATE_DONE);
		if (!all_in && (state != CD_READ_STATE_QUEUED) && (state != CD_READ_STATE_READING)) {
			region->result = _cd_error((int)region->read.error);
			region->loading = NULL;

			return region->result;
		}
	}

	// The CRC goes behind the read, a piece a call: taken whole at the end it would stop the program for 36 ms with an
	// overlay of 100 KB. What cd_read says is in is in memory, and not in this CPU's cache as it was before.
	if (bytes > region->checked) {
		const uint32_t left = bytes - region->checked;
		const uint32_t piece = (left < POLL_CRC_BYTES) ? left : POLL_CRC_BYTES;

		region->crc = crc_update(region->crc, &region->start[region->checked], piece);
		region->checked += piece;
	}

	if (!all_in || (region->checked < _size_get(index))) {
		return OVERLAY_BUSY;
	}

	const int ended = _region_check(region, index, region->crc, false);

	// The load is under way while the slave's purge is.
	if (ended != OVERLAY_BUSY) {
		region->loading = NULL;
		region->result = ended;
	}

	return ended;
}

int
overlay_load_poll(void)
{
	return overlay_region_load_poll(NULL);
}

int
overlay_region_unload(const char *name)
{
	overlay_region_t *const region = _region_get(name);

	if (region == NULL) {
		return OVERLAY_ERROR_REGION;
	}

	_region_empty(region);
	// Never the 0 the last load may have left: the poll's 0 is a program's leave to call into the overlay.
	region->result = OVERLAY_ERROR_UNLOADED;

	return 0;
}

void
overlay_unload(void)
{
	(void)overlay_region_unload(NULL);
}

const char *
overlay_region_loaded(const char *name)
{
	const overlay_region_t *const region = _region_get(name);

	if ((region == NULL) || (region->loaded == NULL)) {
		return NULL;
	}

	return region->loaded->name;
}

const char *
overlay_loaded(void)
{
	return overlay_region_loaded(NULL);
}

void *
overlay_region_rest_get(const char *name, uint32_t *size)
{
	const overlay_region_t *const region = _region_get(name);

	if (region == NULL) {
		*size = 0;

		return NULL;
	}

	// One on its way counts as one that is in: its read may write its bytes at any time.
	const overlay_entry_t *const entry = (region->loading != NULL) ? region->loading : region->loaded;
	const uint32_t region_size = (uint32_t)(region->end - region->start);
	uint32_t used = 0;

	if (entry != NULL) {
		used = ((uint32_t)(uintptr_t)entry->size + REST_ALIGN - 1) & ~(REST_ALIGN - 1);
		// A region's size is a multiple of 4: one that isn't of 16 may end before the next line does.
		used = (used < region_size) ? used : region_size;
	}
	*size = region_size - used;

	return &region->start[used];
}

uint32_t
overlay_size_get(const char *name)
{
	const uint32_t index = _index_get(name);

	return (index == OVERLAY_NONE) ? 0 : _size_get(index);
}
