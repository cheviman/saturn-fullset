/**
 *    Name:         texture_cache.c
 *    Description:  A cache of VDP1 textures of any size, keyed by the program, evicted by age outside the frames in
 *                  flight (#904). Three lists over the program's records: hash buckets by key, the textures in VRAM
 *                  order (the gaps are what lies between them) and the textures in order of use.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stddef.h>

#include "texture_cache.h"

// "No record": the links are 16-bit indices, and a cache takes at most TEXTURE_CACHE_RECORDS_MAX records, so the
// largest index is one less than this.
#define NONE 0xFFFF

// Multiplicative hashing, as OutRunners' port's provisional cache does (outrunners-saturn ports/saturn/sprites.c,
// hash_of): each word times an odd constant, here xxHash's three 32-bit primes (the first is 2^32 over the golden
// ratio less 8, Knuth's constant), XORed. A product's low bits depend only on the word's low bits, and the bucket is
// the low bits, so the high half is folded down onto them.
#define HASH_K0 0x9E3779B1u
#define HASH_K1 0x85EBCA77u
#define HASH_K2 0xC2B2AE3Du

static inline uint32_t
_hash(uint32_t key0, uint32_t key1, uint32_t key2)
{
	uint32_t h = (key0 * HASH_K0) ^ (key1 * HASH_K1) ^ (key2 * HASH_K2);

	return h ^ (h >> 16);
}

static inline uint32_t
_units_of(uint32_t size)
{
	// Rounded up without size + 7, which would wrap for a size near 4 GB.
	return (size / TEXTURE_CACHE_UNIT) + (((size % TEXTURE_CACHE_UNIT) != 0) ? 1 : 0);
}

static inline uint32_t
_end_of(const texture_cache_entry_t *e)
{
	return e->unit + (e->size / TEXTURE_CACHE_UNIT);
}

// Kept: last used by one of the kept frames. The difference is unsigned, so a frame number that wraps past 2^32
// still gives each texture its age; only a texture unused for 2^32 frames (over two years at 60 frames a second)
// would look new again.
static inline bool
_kept(const texture_cache_t *cache, const texture_cache_entry_t *e)
{
	return (cache->frame - e->used_at) < cache->kept_frames;
}

static void
_records_reset(texture_cache_t *cache)
{
	texture_cache_entry_t * const records = cache->records;

	for (uint32_t i = 0; i < cache->record_count; i++) {
		records[i].hash_next = (uint16_t)(((i + 1) < cache->record_count) ? (i + 1) : NONE);
		records[i].bucket = NONE;
	}

	cache->free = 0;
	cache->lowest = NONE;
	cache->oldest = NONE;
	cache->newest = NONE;
	cache->units_used = 0;
	cache->entries = 0;
}

int
texture_cache_init(texture_cache_t *cache, void *base, uint32_t size, texture_cache_entry_t *records,
    uint32_t record_count, uint32_t kept_frames)
{
	if ((((uintptr_t)base % TEXTURE_CACHE_UNIT) != 0) || ((size / TEXTURE_CACHE_UNIT) == 0) || (records == NULL) ||
	    (record_count == 0) || (record_count > TEXTURE_CACHE_RECORDS_MAX) || (kept_frames == 0)) {
		return -1;
	}

	uint32_t buckets = 1;

	while ((buckets * 2) <= record_count) {
		buckets *= 2;
	}

	cache->base = (uint8_t *)base;
	cache->units = size / TEXTURE_CACHE_UNIT;
	cache->records = records;
	cache->record_count = record_count;
	cache->bucket_mask = buckets - 1;
	cache->kept_frames = kept_frames;
	cache->frame = 0;
	cache->hits = 0;
	cache->misses = 0;
	cache->evictions = 0;
	cache->failures = 0;
	cache->record_failures = 0;

	_records_reset(cache);

	return 0;
}

void
texture_cache_clear(texture_cache_t *cache)
{
	_records_reset(cache);
}

void
texture_cache_frame_next(texture_cache_t *cache)
{
	cache->frame++;
}

uint32_t
texture_cache_frame_get(const texture_cache_t *cache)
{
	return cache->frame;
}

// The age list: oldest first, newest last.
static void
_age_unlink(texture_cache_t *cache, uint16_t i)
{
	texture_cache_entry_t * const records = cache->records;
	texture_cache_entry_t * const e = &records[i];

	if (e->older != NONE) {
		records[e->older].newer = e->newer;
	} else {
		cache->oldest = e->newer;
	}

	if (e->newer != NONE) {
		records[e->newer].older = e->older;
	} else {
		cache->newest = e->older;
	}
}

static void
_age_append(texture_cache_t *cache, uint16_t i)
{
	texture_cache_entry_t * const records = cache->records;
	texture_cache_entry_t * const e = &records[i];

	e->older = cache->newest;
	e->newer = NONE;

	if (cache->newest != NONE) {
		records[cache->newest].newer = i;
	} else {
		cache->oldest = i;
	}

	cache->newest = i;
}

static texture_cache_entry_t *
_lookup(const texture_cache_t *cache, uint32_t key0, uint32_t key1, uint32_t key2)
{
	texture_cache_entry_t * const records = cache->records;
	uint16_t i = records[_hash(key0, key1, key2) & cache->bucket_mask].bucket;

	while (i != NONE) {
		texture_cache_entry_t * const e = &records[i];

		if ((e->key[0] == key0) && (e->key[1] == key1) && (e->key[2] == key2)) {
			return e;
		}

		i = e->hash_next;
	}

	return NULL;
}

texture_cache_entry_t *
texture_cache_find(texture_cache_t *cache, uint32_t key0, uint32_t key1, uint32_t key2)
{
	texture_cache_entry_t * const e = _lookup(cache, key0, key1, key2);

	if (e == NULL) {
		cache->misses++;
		return NULL;
	}

	// Used by this frame: newest in the age list, so the age list stays in order of used_at.
	const uint16_t i = (uint16_t)(e - cache->records);

	e->used_at = cache->frame;

	if (cache->newest != i) {
		_age_unlink(cache, i);
		_age_append(cache, i);
	}

	cache->hits++;

	return e;
}

// Out of all three lists and back to the free records.
static void
_drop(texture_cache_t *cache, uint16_t i)
{
	texture_cache_entry_t * const records = cache->records;
	texture_cache_entry_t * const e = &records[i];

	// Its hash bucket: a singly linked chain, walked from the bucket's first record.
	uint16_t *link = &records[_hash(e->key[0], e->key[1], e->key[2]) & cache->bucket_mask].bucket;

	while (*link != i) {
		link = &records[*link].hash_next;
	}

	*link = e->hash_next;

	// The VRAM order.
	if (e->lower != NONE) {
		records[e->lower].higher = e->higher;
	} else {
		cache->lowest = e->higher;
	}

	if (e->higher != NONE) {
		records[e->higher].lower = e->lower;
	}

	_age_unlink(cache, i);

	cache->units_used -= e->size / TEXTURE_CACHE_UNIT;
	cache->entries--;

	e->hash_next = cache->free;
	cache->free = i;
}

void
texture_cache_remove(texture_cache_t *cache, texture_cache_entry_t *texture)
{
	_drop(cache, (uint16_t)(texture - cache->records));
}

// The best gap for units: the smallest that fits, the lowest of equals, as the unit it starts at and the texture
// just below it (NONE for the region's start). Returns false when none fits; then *reachable is the largest gap
// that evicting every evictable texture would leave, which says whether evicting can help at all.
static bool
_gap_best(const texture_cache_t *cache, uint32_t units, uint32_t *at, uint16_t *below, uint32_t *reachable)
{
	const texture_cache_entry_t * const records = cache->records;
	uint32_t best = UINT32_MAX;
	uint32_t end = 0;
	uint32_t run = 0;
	uint32_t run_largest = 0;
	uint16_t lower = NONE;
	uint16_t i = cache->lowest;

	for (;;) {
		const uint32_t start = (i != NONE) ? records[i].unit : cache->units;
		const uint32_t gap = start - end;

		if ((gap >= units) && (gap < best)) {
			best = gap;
			*at = end;
			*below = lower;

			if (gap == units) {
				return true;
			}
		}

		// The run of gaps and evictable textures, which evicting would join into one gap.
		run += gap;

		if (i == NONE) {
			break;
		}

		if (_kept(cache, &records[i])) {
			run_largest = (run > run_largest) ? run : run_largest;
			run = 0;
		} else {
			run += records[i].size / TEXTURE_CACHE_UNIT;
		}

		end = _end_of(&records[i]);
		lower = i;
		i = records[i].higher;
	}

	run_largest = (run > run_largest) ? run : run_largest;
	*reachable = run_largest;

	return (best != UINT32_MAX);
}

static texture_cache_entry_t *
_fail(texture_cache_t *cache, bool record)
{
	cache->failures++;

	if (record) {
		cache->record_failures++;
	}

	return NULL;
}

texture_cache_entry_t *
texture_cache_add(texture_cache_t *cache, uint32_t key0, uint32_t key1, uint32_t key2, uint32_t size)
{
	assert((_lookup(cache, key0, key1, key2) == NULL) && "texture_cache_add: the key is in the cache already");

	if (size == 0) {
		return NULL;
	}

	const uint32_t units = _units_of(size);

	if (units > cache->units) {
		return _fail(cache, false);
	}

	texture_cache_entry_t * const records = cache->records;
	uint32_t at = 0;
	uint16_t below = NONE;
	uint32_t reachable = 0;
	bool fits = _gap_best(cache, units, &at, &below, &reachable);

	// Nothing is evicted unless evicting is sure to place the texture: first the room, then a record.
	if (!fits && (reachable < units)) {
		return _fail(cache, false);
	}

	if (cache->free == NONE) {
		// The age list runs in order of used_at, so the oldest texture is evictable if any is.
		if ((cache->oldest == NONE) || _kept(cache, &records[cache->oldest])) {
			return _fail(cache, true);
		}

		_drop(cache, cache->oldest);
		cache->evictions++;

		// The gap found may have had the evicted texture as its lower edge.
		fits = _gap_best(cache, units, &at, &below, &reachable);
	}

	while (!fits) {
		// _gap_best's reachable gap holds an evictable texture, or it would have fit: until it has been evicted
		// whole, the oldest texture is evictable.
		const uint16_t victim = cache->oldest;

		assert((victim != NONE) && !_kept(cache, &records[victim]));

		const uint16_t lower = records[victim].lower;
		const uint16_t higher = records[victim].higher;

		_drop(cache, victim);
		cache->evictions++;

		// The victim's room joins the gaps on both sides of it.
		const uint32_t start = (lower != NONE) ? _end_of(&records[lower]) : 0;
		const uint32_t end = (higher != NONE) ? records[higher].unit : cache->units;

		if ((end - start) >= units) {
			at = start;
			below = lower;
			fits = true;
		}
	}

	const uint16_t i = cache->free;
	texture_cache_entry_t * const e = &records[i];

	cache->free = e->hash_next;

	e->key[0] = key0;
	e->key[1] = key1;
	e->key[2] = key2;
	e->vram = cache->base + ((size_t)at * TEXTURE_CACHE_UNIT);
	e->size = units * TEXTURE_CACHE_UNIT;
	e->used_at = cache->frame;
	e->user = 0;
	e->unit = at;

	// The hash bucket's first.
	uint16_t * const bucket = &records[_hash(key0, key1, key2) & cache->bucket_mask].bucket;

	e->hash_next = *bucket;
	*bucket = i;

	// The VRAM order, just above the texture below its gap.
	e->lower = below;

	if (below != NONE) {
		e->higher = records[below].higher;
		records[below].higher = i;
	} else {
		e->higher = cache->lowest;
		cache->lowest = i;
	}

	if (e->higher != NONE) {
		records[e->higher].lower = i;
	}

	_age_append(cache, i);

	cache->units_used += units;
	cache->entries++;

	return e;
}

void
texture_cache_stats_get(const texture_cache_t *cache, texture_cache_stats_t *stats)
{
	const texture_cache_entry_t * const records = cache->records;
	uint32_t largest = 0;
	uint32_t end = 0;

	for (uint16_t i = cache->lowest; ; i = records[i].higher) {
		const uint32_t start = (i != NONE) ? records[i].unit : cache->units;

		largest = ((start - end) > largest) ? (start - end) : largest;

		if (i == NONE) {
			break;
		}

		end = _end_of(&records[i]);
	}

	stats->hits = cache->hits;
	stats->misses = cache->misses;
	stats->evictions = cache->evictions;
	stats->failures = cache->failures;
	stats->record_failures = cache->record_failures;
	stats->entries = cache->entries;
	stats->bytes_used = cache->units_used * TEXTURE_CACHE_UNIT;
	stats->largest_gap = largest * TEXTURE_CACHE_UNIT;
}
