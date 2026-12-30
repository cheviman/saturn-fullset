/**
 *    Name:         store.c
 *    Description:  A file's chunks kept in the program's memories and the others read in the background (#1222): see
 *                  cd-block/store.h. A record a place, the full ones in a list by the picture they were last asked for
 *                  in, and a map a file from chunk to place, so that asking for a chunk and finding the one to drop are
 *                  the same work whatever the store holds.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A read isn't looked at through its done: the store looks at its state and then gives the struct back with
 *    cd_read_release(), which takes it out of Janus's lists, before it is used again. So the reads work the same in a
 *    wait, where no cd_read_update() tells them.
 */

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include <cd-block/store.h>

#define SECTOR_BYTES	2048U

// A map's values that are no place.
#define ABSENT		0xFFFFU
#define WANTED		0xFFFEU
// No place in the list of the full ones.
#define NO_PLACE	0xFFFFU

enum { PLACE_EMPTY, PLACE_COMING, PLACE_FULL };

static uint8_t *
_address(const cd_store_t *store, uint32_t place)
{
	uint32_t memory = 0;

	while (place >= (store->memories[memory].first + store->memories[memory].count)) {
		memory++;
	}

	return store->memories[memory].base + ((place - store->memories[memory].first) * store->chunk_size);
}

// ---------- The full places, the oldest first ----------

static void
_list_remove(cd_store_t *store, uint32_t place)
{
	const cd_store_place_t * const at = &store->places[place];

	if (at->older == NO_PLACE) {
		store->oldest = at->newer;
	} else {
		store->places[at->older].newer = at->newer;
	}
	if (at->newer == NO_PLACE) {
		store->newest = at->older;
	} else {
		store->places[at->newer].older = at->older;
	}
}

static void
_list_append(cd_store_t *store, uint32_t place)
{
	cd_store_place_t * const at = &store->places[place];

	at->older = store->newest;
	at->newer = NO_PLACE;
	if (store->newest == NO_PLACE) {
		store->oldest = (uint16_t)place;
	} else {
		store->places[store->newest].newer = (uint16_t)place;
	}
	store->newest = (uint16_t)place;
}

// A full place is asked for: it is the last to go.
static void
_use(cd_store_t *store, uint32_t place)
{
	store->places[place].used = store->picture;
	if (store->newest != place) {
		_list_remove(store, place);
		_list_append(store, place);
	}
}

// A full or coming place loses its chunk. A full one must have been taken out of the list by the caller.
static void
_place_empty(cd_store_t *store, uint32_t place)
{
	cd_store_place_t * const at = &store->places[place];

	store->files[at->file].map[at->chunk] = ABSENT;
	at->state = PLACE_EMPTY;
	store->stats.taken--;
	if (place < store->empty_from) {
		store->empty_from = place;
	}
}

// The first empty place, or place_count of them.
static uint32_t
_empty_find(cd_store_t *store)
{
	uint32_t place = store->empty_from;

	while ((place < store->stats.places) && (store->places[place].state != PLACE_EMPTY)) {
		place++;
	}
	store->empty_from = place;

	return place;
}

// An empty place, or else the one whose chunk was asked for longest ago; NO_PLACE while every chunk is kept.
static uint32_t
_place_find(cd_store_t *store)
{
	const uint32_t empty = _empty_find(store);

	if (empty < store->stats.places) {
		return empty;
	}

	const uint32_t place = store->oldest;

	// The list is in the order of use: if the oldest is kept, all are. A picture's number may go round 2^32.
	if ((place == NO_PLACE) || ((store->picture - store->places[place].used) < store->kept_pictures)) {
		return NO_PLACE;
	}
	_list_remove(store, place);
	_place_empty(store, place);
	store->stats.dropped++;

	return place;
}

// ---------- The reads ----------

static bool
_reading(const cd_store_t *store)
{
	for (uint32_t i = 0; i < CD_STORE_READS; i++) {
		if (store->reads[i].on) {
			return true;
		}
	}

	return false;
}

static int32_t
_read_free(const cd_store_t *store)
{
	for (uint32_t i = 0; i < CD_STORE_READS; i++) {
		if (!store->reads[i].on) {
			return (int32_t)i;
		}
	}

	return -1;
}

// How many places from `place` on can take the chunks from `chunk` on in one read, `count` at most: empty, one after the
// other in memory, the chunks absent, or with wanted only those asked for.
static uint32_t
_run(const cd_store_t *store, uint32_t file, uint32_t chunk, uint32_t place, uint32_t count, uint16_t wanted)
{
	const uint16_t * const map = store->files[file].map;
	const uint8_t * const start = _address(store, place);
	uint32_t run = 1;

	while ((run < count) && ((place + run) < store->stats.places) && (store->places[place + run].state == PLACE_EMPTY) &&
	    ((chunk + run) < store->files[file].chunks) && (map[chunk + run] == wanted) &&
	    (_address(store, place + run) == (start + (run * store->chunk_size)))) {
		run++;
	}

	return run;
}

// Reads `count` chunks from `chunk` on into places from `place` on, which are empty.
static int32_t
_read_start(cd_store_t *store, uint32_t slot, uint32_t file, uint32_t chunk, uint32_t place, uint32_t count,
    int8_t priority)
{
	cd_read_t * const read = &store->reads[slot].read;

	*read = (cd_read_t){
		.fad = store->files[file].fad + (chunk * (store->chunk_size / SECTOR_BYTES)),
		.length = count * store->chunk_size,
		.buffer = _address(store, place),
		.priority = priority,
		.cut = store->cut && (priority == CD_READ_PRIORITY_HIGH)
	};

	const int32_t result = cd_read_start(read);

	if (result != CD_READ_OK) {
		return result;
	}

	store->reads[slot].on = true;
	store->reads[slot].place = place;
	store->reads[slot].count = count;
	for (uint32_t i = 0; i < count; i++) {
		cd_store_place_t * const at = &store->places[place + i];

		at->state = PLACE_COMING;
		at->file = (uint8_t)file;
		at->chunk = (uint16_t)(chunk + i);
		at->used = store->picture;
		store->files[file].map[chunk + i] = (uint16_t)(place + i);
	}
	store->stats.taken += count;

	return CD_READ_OK;
}

static void
_range_pop(cd_store_t *store)
{
	store->range_first = (store->range_first + 1) % store->range_max;
	store->range_count--;
}

// The range a read ahead came from goes on after what that read has settled: the chunks that came, and those that
// failed, which aren't tried again. Taken back (cd_store_rest()), the rest stay in the range and are read again. The
// range may be another by now (cd_store_ahead_clear()), and then it isn't touched.
static void
_range_skip(cd_store_t *store, uint32_t file, uint32_t chunk, uint32_t count)
{
	if (store->range_count == 0) {
		return;
	}

	cd_store_range_t * const range = &store->ranges[store->range_first];

	if ((range->file != file) || (range->first != chunk) || (range->count < count)) {
		return;
	}
	range->first = (uint16_t)(range->first + count);
	range->count = (uint16_t)(range->count - count);
	store->stats.left -= count;
	if (range->count == 0) {
		_range_pop(store);
	}
}

// A read that has ended or was taken back: the chunks that came whole are full, the other places empty.
static void
_read_end(cd_store_t *store, uint32_t slot)
{
	cd_read_t * const read = &store->reads[slot].read;
	const uint32_t first = store->reads[slot].place;
	const uint32_t count = store->reads[slot].count;

	cd_read_release(read);
	store->reads[slot].on = false;

	const uint32_t whole = (read->state == CD_READ_STATE_DONE) ? count : (read->bytes / store->chunk_size);

	if (read->priority == CD_READ_PRIORITY_LOW) {
		_range_skip(store, store->places[first].file, store->places[first].chunk,
		    (read->state == CD_READ_STATE_CANCELLED) ? whole : count);
	}

	for (uint32_t i = 0; i < count; i++) {
		if (i < whole) {
			store->places[first + i].state = PLACE_FULL;
			store->places[first + i].used = store->picture;
			_list_append(store, first + i);
			store->stats.read++;
		} else {
			_place_empty(store, first + i);
		}
	}
	if (read->state == CD_READ_STATE_FAILED) {
		store->stats.failed += count - whole;
		store->stats.error = read->error;
	}
	store->arrivals++;
}

static void
_reads_look(cd_store_t *store)
{
	for (uint32_t i = 0; i < CD_STORE_READS; i++) {
		if (store->reads[i].on) {
			const cd_read_state_t state = store->reads[i].read.state;

			if ((state != CD_READ_STATE_QUEUED) && (state != CD_READ_STATE_READING)) {
				_read_end(store, i);
			}
		}
	}
}

// What a refused read means: false to try no other now.
static bool
_refused(cd_store_t *store, int32_t result, uint32_t chunks)
{
	// A sound has the drive (CD_READ_ERROR_STREAM), or the CD block isn't up: nothing is wrong with the chunks. Any
	// other answer (past the disc's end, a file with no first sector) would be the same the next time.
	if ((result == CD_READ_ERROR_STREAM) || (result == CD_READ_ERROR_STATE)) {
		return false;
	}
	store->stats.failed += chunks;
	store->stats.error = result;

	return true;
}

// The chunks asked for, in the order they were.
static void
_wants_start(cd_store_t *store)
{
	for (uint32_t i = 0; i < store->want_count; i++) {
		const uint32_t file = store->wants[i].file;
		const uint32_t chunk = store->wants[i].chunk;

		// Started already, in the run of one before it.
		if (store->files[file].map[chunk] != WANTED) {
			continue;
		}

		const int32_t slot = _read_free(store);

		if (slot < 0) {
			break;
		}

		const uint32_t place = _place_find(store);

		if (place == NO_PLACE) {
			break;
		}

		// The ones asked for that follow it go with it while there are empty places.
		const uint32_t count = _run(store, file, chunk, place, store->ahead_chunks, WANTED);
		const int32_t result = _read_start(store, (uint32_t)slot, file, chunk, place, count,
		    CD_READ_PRIORITY_HIGH);

		if (result != CD_READ_OK) {
			if (!_refused(store, result, 1)) {
				break;
			}
			store->files[file].map[chunk] = ABSENT;
		}
	}
}

// One read of the next chunks ahead, `longest` of them at most, into places that have nothing.
static void
_ahead_start(cd_store_t *store, uint32_t longest)
{
	const int32_t slot = _read_free(store);

	while ((slot >= 0) && (store->range_count != 0)) {
		cd_store_range_t * const range = &store->ranges[store->range_first];
		const uint16_t * const map = store->files[range->file].map;

		while ((range->count != 0) && (map[range->first] != ABSENT) && (map[range->first] != WANTED)) {
			range->first++;
			range->count--;
			store->stats.left--;
		}
		if (range->count == 0) {
			_range_pop(store);
			continue;
		}

		const uint32_t place = _empty_find(store);

		if (place >= store->stats.places) {
			break;
		}

		const uint32_t most = (range->count < longest) ? range->count : longest;
		const uint32_t count = _run(store, range->file, range->first, place, most, ABSENT);
		const int32_t result = _read_start(store, (uint32_t)slot, range->file, range->first, place, count,
		    CD_READ_PRIORITY_LOW);

		if (result != CD_READ_OK) {
			if (!_refused(store, result, range->count)) {
				break;
			}
			store->stats.left -= range->count;
			_range_pop(store);
			continue;
		}
		// The range keeps them until the read ends (_range_skip()).
		break;
	}
}

static void
_wants_forget(cd_store_t *store)
{
	for (uint32_t i = 0; i < store->want_count; i++) {
		uint16_t * const entry = &store->files[store->wants[i].file].map[store->wants[i].chunk];

		if (*entry == WANTED) {
			*entry = ABSENT;
		}
	}
	store->want_count = 0;
}

// ---------- The program's calls ----------

int
cd_store_init(cd_store_t *store, const cd_store_config_t *config)
{
	assert(store != NULL);
	assert(config != NULL);

	if ((config->chunk_size == 0) || ((config->chunk_size % SECTOR_BYTES) != 0) || (config->places == NULL) ||
	    (config->place_count == 0) || (config->place_count > CD_STORE_PLACES_MAX) ||
	    ((config->ranges == NULL) && (config->range_count != 0)) || (config->kept_pictures == 0)) {
		return -1;
	}

	(void)memset(store, 0, sizeof(*store));
	store->chunk_size = config->chunk_size;
	store->places = config->places;
	store->place_max = config->place_count;
	store->ranges = config->ranges;
	store->range_max = config->range_count;
	store->kept_pictures = config->kept_pictures;
	store->cut = config->cut;

	const uint32_t sectors = (config->ahead_sectors != 0) ? config->ahead_sectors : CD_STORE_AHEAD_SECTORS_DEFAULT;

	store->ahead_chunks = sectors / (config->chunk_size / SECTOR_BYTES);
	if (store->ahead_chunks == 0) {
		store->ahead_chunks = 1;
	}
	store->oldest = NO_PLACE;
	store->newest = NO_PLACE;

	return 0;
}

uint32_t
cd_store_memory_add(cd_store_t *store, void *memory, uint32_t size)
{
	assert(store != NULL);
	assert(((uintptr_t)memory & 3) == 0);

	if ((memory == NULL) || (store->memory_count == CD_STORE_MEMORIES_MAX)) {
		return 0;
	}

	const uint32_t left = store->place_max - store->stats.places;
	uint32_t count = size / store->chunk_size;

	if (count > left) {
		count = left;
	}
	if (count == 0) {
		return 0;
	}

	store->memories[store->memory_count].base = memory;
	store->memories[store->memory_count].first = store->stats.places;
	store->memories[store->memory_count].count = count;
	store->memory_count++;
	(void)memset(&store->places[store->stats.places], 0, count * sizeof(store->places[0]));
	store->stats.places += count;

	return count;
}

int
cd_store_file_set(cd_store_t *store, uint32_t file, fad_t fad, uint32_t chunks, uint16_t *map)
{
	assert(store != NULL);

	if ((file >= CD_STORE_FILES_MAX) || (chunks > CD_STORE_CHUNKS_MAX) || ((chunks != 0) && (map == NULL))) {
		return -1;
	}

	// The reads of the old file first: their places are its chunks'.
	for (uint32_t i = 0; i < CD_STORE_READS; i++) {
		if (store->reads[i].on && (store->places[store->reads[i].place].file == file)) {
			_read_end(store, i);
		}
	}
	for (uint32_t i = 0; i < store->stats.places; i++) {
		if ((store->places[i].state == PLACE_FULL) && (store->places[i].file == file)) {
			_list_remove(store, i);
			_place_empty(store, i);
		}
	}

	// What was asked for and what was to be read ahead of it goes too; the others keep their order.
	uint32_t kept = 0;

	for (uint32_t i = 0; i < store->want_count; i++) {
		if (store->wants[i].file != file) {
			store->wants[kept++] = store->wants[i];
		}
	}
	store->want_count = kept;
	kept = 0;
	for (uint32_t i = 0; i < store->range_count; i++) {
		const cd_store_range_t range = store->ranges[(store->range_first + i) % store->range_max];

		if (range.file == file) {
			store->stats.left -= range.count;
		} else {
			store->ranges[(store->range_first + kept) % store->range_max] = range;
			kept++;
		}
	}
	store->range_count = kept;

	store->files[file].fad = fad;
	store->files[file].chunks = chunks;
	store->files[file].map = map;
	if (chunks != 0) {
		(void)memset(map, 0xFF, chunks * sizeof(map[0]));
	}

	return 0;
}

const void *
cd_store_look(cd_store_t *store, uint32_t file, uint32_t chunk)
{
	assert(store != NULL);
	assert((file < CD_STORE_FILES_MAX) && (chunk < store->files[file].chunks));

	const uint32_t place = store->files[file].map[chunk];

	if ((place >= WANTED) || (store->places[place].state != PLACE_FULL)) {
		return NULL;
	}
	_use(store, place);

	return _address(store, place);
}

const void *
cd_store_get(cd_store_t *store, uint32_t file, uint32_t chunk)
{
	const void * const found = cd_store_look(store, file, chunk);

	if (found != NULL) {
		return found;
	}

	const uint32_t place = store->files[file].map[chunk];

	if (place == ABSENT) {
		store->missing++;
		if (store->want_count < CD_STORE_WANTS_MAX) {
			store->files[file].map[chunk] = WANTED;
			store->wants[store->want_count].file = (uint8_t)file;
			store->wants[store->want_count].chunk = (uint16_t)chunk;
			store->want_count++;
		}
	} else if ((place != WANTED) && (store->places[place].used != store->picture)) {
		// On its way: counted once a picture.
		store->places[place].used = store->picture;
		store->missing++;
	}

	return NULL;
}

bool
cd_store_ahead(cd_store_t *store, uint32_t file, uint32_t first, uint32_t count)
{
	assert(store != NULL);

	if ((file >= CD_STORE_FILES_MAX) || (first > store->files[file].chunks) ||
	    (count > (store->files[file].chunks - first))) {
		return false;
	}
	if (count == 0) {
		return true;
	}
	if (store->range_count == store->range_max) {
		return false;
	}

	cd_store_range_t * const range = &store->ranges[(store->range_first + store->range_count) % store->range_max];

	range->file = (uint8_t)file;
	range->first = (uint16_t)first;
	range->count = (uint16_t)count;
	store->range_count++;
	store->stats.left += count;

	return true;
}

void
cd_store_ahead_clear(cd_store_t *store)
{
	assert(store != NULL);

	store->range_count = 0;
	store->stats.left = 0;
}

void
cd_store_update(cd_store_t *store)
{
	assert(store != NULL);

	// The new picture first: what was given in the one that ends is kept by its age, and what arrives now is this
	// one's, so nothing that just came is dropped before the program has had a picture to ask for it.
	store->picture++;
	_reads_look(store);
	_wants_start(store);
	// A guess goes only when nothing is needed: no chunk of the store's asked for, and no read of anybody's.
	if ((store->want_count == 0) && !_reading(store) && !cd_read_busy()) {
		_ahead_start(store, store->ahead_chunks);
	}
	_wants_forget(store);
	store->stats.missed = store->missing;
	store->missing = 0;
}

bool
cd_store_wait(cd_store_t *store, bool ahead, uint32_t fields)
{
	assert(store != NULL);

	const uint32_t failed = store->stats.failed;
	// No picture waits, so a read ahead may be as long as the drive's range: fewer of them, fewer stops of the drive.
	const uint32_t range = CD_READ_RANGE_SECTORS / (store->chunk_size / SECTOR_BYTES);
	const uint32_t longest = (range > store->ahead_chunks) ? range : store->ahead_chunks;
	bool all = true;
	bool late = false;

	for (;;) {
		_reads_look(store);
		_wants_start(store);
		if (ahead && !_reading(store)) {
			_ahead_start(store, longest);
		}
		if (!_reading(store)) {
			break;
		}
		for (uint32_t i = 0; i < CD_STORE_READS; i++) {
			if (store->reads[i].on) {
				const cd_read_state_t state = cd_read_wait(&store->reads[i].read, fields);

				if (state != CD_READ_STATE_DONE) {
					all = false;
					// Taken back by the wait: it ran out of fields.
					late = late || (state == CD_READ_STATE_CANCELLED);
				}
				_read_end(store, i);
			}
		}
		// A read that ran out of fields would be started again for ever. A failed one isn't: its chunks are wanted and
		// ahead no more, and the wait goes on for the others.
		if (late) {
			break;
		}
	}
	// Still wanted: no place for it, or the drive isn't the reads'.
	for (uint32_t i = 0; i < store->want_count; i++) {
		if (store->files[store->wants[i].file].map[store->wants[i].chunk] == WANTED) {
			all = false;
		}
	}
	_wants_forget(store);

	return all && (store->stats.failed == failed);
}

void
cd_store_rest(cd_store_t *store)
{
	assert(store != NULL);

	// Every one is taken back before any is looked at: a tick may go on to the next as soon as one is.
	for (uint32_t i = 0; i < CD_STORE_READS; i++) {
		if (store->reads[i].on) {
			cd_read_cancel(&store->reads[i].read);
		}
	}
	_reads_look(store);
	_wants_forget(store);
}

uint32_t
cd_store_arrivals(const cd_store_t *store)
{
	assert(store != NULL);

	return store->arrivals;
}

void
cd_store_stats_get(const cd_store_t *store, cd_store_stats_t *stats)
{
	assert(store != NULL);
	assert(stats != NULL);

	*stats = store->stats;
}
