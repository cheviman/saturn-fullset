/**
 *    Name:         texture_cache.c
 *    Description:  A cache of VDP1 textures of any size, keyed by the program, evicted by age outside the frames in
 *                  flight (#904). Four kinds of list over the program's records: hash buckets by key, the textures in
 *                  VRAM order, the textures in order of use, and the gaps between them by size (#968).
 *    Version:      0.6.0
 *    Created:      21-12-2026
 *    Modified:     24-12-2026 (0.6.0: texture_cache_peek, a find that marks nothing, #959);
 *                  24-12-2026 (0.5.0: texture_cache_above, the textures by their place, #700);
 *                  24-12-2026 (0.4.0: texture_cache_use, a hit without the search, #1009);
 *                  23-12-2026 (0.3.0: texture_cache_add_end, an add from one end of the region, #988);
 *                  21-12-2026 (0.2.0: the gaps in lists by size, so an add no longer walks the textures held, #968)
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

// The gaps by size (#968), a segregated fit as TLSF's (Janus's tlsf.c), whose own code can't serve: it writes its
// headers in the memory it manages, and this region is VRAM the CPU reads slowly and the VDP1 draws from. A gap's
// node is the record of the texture just below it, so the lists take no memory but two links a record; the gap at the
// region's start has no such texture, and its size is kept in the cache's struct (start_gap), in no list.
// A list's number is the gap's units up to 31, exactly; from 32 on each halving that takes the units under 32 adds
// GAP_LISTS_A_DOUBLING, so 32 and 33 units are list 32, 34 and 35 list 33, and so on up to GAP_UNITS_LAST, from
// which every gap is in the last list. A region of 4 MB (the RAM cartridge's) has at most 66 gaps that large.
#define GAP_UNITS_EXACT 32
#define GAP_LISTS_A_DOUBLING 16
#define GAP_LIST_LAST (TEXTURE_CACHE_GAP_LISTS - 1)
#define GAP_UNITS_LAST (31u << 6)
#define GAP_MAP_BITS 32
#define GAP_MAP_WORDS (TEXTURE_CACHE_GAP_LISTS / GAP_MAP_BITS)

// How many gaps of a size's own list an add tries when a list whose every gap fits has one. One that fits leaves
// less over than a larger gap; each one that doesn't costs the reads of two records, up to four cache lines.
#define GAP_TRIES 2

static inline uint32_t
_hash(uint32_t key0, uint32_t key1, uint32_t key2)
{
	uint32_t h = (key0 * HASH_K0) ^ (key1 * HASH_K1) ^ (key2 * HASH_K2);

	return h ^ (h >> 16);
}

// The byte just past a texture.
static inline uint8_t *
_end_of(const texture_cache_entry_t *e)
{
	return (uint8_t *)e->vram + e->size;
}

// Kept: last used by one of the kept frames. The difference is unsigned, so a frame number that wraps past 2^32
// still gives each texture its age; only a texture unused for 2^32 frames (over two years at 60 frames a second)
// would look new again.
static inline bool
_kept(const texture_cache_t *cache, const texture_cache_entry_t *e)
{
	return (cache->frame - e->used_at) < cache->kept_frames;
}

// The list a gap of this many bytes is in.
static uint32_t
_gap_list(uint32_t bytes)
{
	uint32_t units = bytes / TEXTURE_CACHE_UNIT;
	uint32_t list = 0;

	if (units >= GAP_UNITS_LAST) {
		return GAP_LIST_LAST;
	}

	// At most six halvings, and one for the 1 to 2 KB of a small sprite: less than a count of leading zeros, which the
	// SH-2 has no instruction for, and shifts by a variable count, which it does one libgcc call each.
	while (units >= GAP_UNITS_EXACT) {
		units >>= 1;
		list += GAP_LISTS_A_DOUBLING;
	}

	return list + units;
}

// The lowest bit set in a word that isn't 0.
static inline uint32_t
_bit_lowest(uint32_t word)
{
	uint32_t bit = 0;

	if ((word & 0xFFFF) == 0) {
		word >>= 16;
		bit += 16;
	}
	if ((word & 0xFF) == 0) {
		word >>= 8;
		bit += 8;
	}
	if ((word & 0xF) == 0) {
		word >>= 4;
		bit += 4;
	}
	if ((word & 0x3) == 0) {
		word >>= 2;
		bit += 2;
	}

	return bit + (((word & 0x1) == 0) ? 1 : 0);
}

// The first list from this one up that has a gap, or TEXTURE_CACHE_GAP_LISTS.
static uint32_t
_gap_list_from(const texture_cache_t *cache, uint32_t list)
{
	if (list >= TEXTURE_CACHE_GAP_LISTS) {
		return TEXTURE_CACHE_GAP_LISTS;
	}

	uint32_t word = list / GAP_MAP_BITS;
	uint32_t bits = cache->gap_map[word] & (UINT32_MAX << (list % GAP_MAP_BITS));

	while (bits == 0) {
		word++;

		if (word == GAP_MAP_WORDS) {
			return TEXTURE_CACHE_GAP_LISTS;
		}

		bits = cache->gap_map[word];
	}

	return (word * GAP_MAP_BITS) + _bit_lowest(bits);
}

// A list's first gap, or NONE.
static inline uint16_t
_gap_first(const texture_cache_t *cache, uint32_t list)
{
	if ((cache->gap_map[list / GAP_MAP_BITS] & (1u << (list % GAP_MAP_BITS))) == 0) {
		return NONE;
	}

	return cache->gap_first[list];
}

// The bytes between a texture and the one above it or the region's end; with NONE, the gap at the region's start.
static uint32_t
_gap_above(const texture_cache_t *cache, uint16_t below)
{
	if (below == NONE) {
		return cache->start_gap;
	}

	const texture_cache_entry_t * const records = cache->records;
	const uint16_t higher = records[below].higher;
	const uint8_t * const top = (higher != NONE) ? (const uint8_t *)records[higher].vram : (cache->base + cache->size);

	return (uint32_t)(top - _end_of(&records[below]));
}

// Puts the gap of this many bytes above a texture, or at the region's start, in the books; one of 0 bytes is no gap.
static void
_gap_link(texture_cache_t *cache, uint16_t below, uint32_t bytes)
{
	if (below == NONE) {
		cache->start_gap = bytes;
		return;
	}

	if (bytes == 0) {
		return;
	}

	texture_cache_entry_t * const records = cache->records;
	const uint32_t list = _gap_list(bytes);
	const uint16_t next = _gap_first(cache, list);

	records[below].gap_next = next;
	records[below].gap_prev = NONE;

	if (next != NONE) {
		records[next].gap_prev = below;
	}

	cache->gap_first[list] = below;
	cache->gap_map[list / GAP_MAP_BITS] |= 1u << (list % GAP_MAP_BITS);
}

// Takes that gap out of the books, with the bytes it was put in with.
static void
_gap_unlink(texture_cache_t *cache, uint16_t below, uint32_t bytes)
{
	if (below == NONE) {
		cache->start_gap = 0;
		return;
	}

	if (bytes == 0) {
		return;
	}

	texture_cache_entry_t * const records = cache->records;
	const uint16_t next = records[below].gap_next;
	const uint16_t prev = records[below].gap_prev;

	if (next != NONE) {
		records[next].gap_prev = prev;
	}

	if (prev != NONE) {
		records[prev].gap_next = next;
		return;
	}

	const uint32_t list = _gap_list(bytes);

	cache->gap_first[list] = next;

	if (next == NONE) {
		cache->gap_map[list / GAP_MAP_BITS] &= ~(1u << (list % GAP_MAP_BITS));
	}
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
	cache->highest = NONE;
	cache->oldest = NONE;
	cache->newest = NONE;
	cache->bytes_used = 0;
	cache->entries = 0;

	// Every list empty, which is its bit at 0: gap_first is read only under a set bit. The region is the gap at its start.
	for (uint32_t word = 0; word < GAP_MAP_WORDS; word++) {
		cache->gap_map[word] = 0;
	}

	cache->start_gap = cache->size;
	cache->reachable = cache->size;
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
	cache->size = size - (size % TEXTURE_CACHE_UNIT);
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

	// What the last frame's textures no longer hold may join what a failed add found.
	cache->reachable = cache->size;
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

// Used by this frame: newest in the age list, so the age list stays in order of used_at.
static inline void
_use(texture_cache_t *cache, texture_cache_entry_t *e)
{
	const uint16_t i = (uint16_t)(e - cache->records);

	e->used_at = cache->frame;

	if (cache->newest != i) {
		_age_unlink(cache, i);
		_age_append(cache, i);
	}

	cache->hits++;
}

void
texture_cache_use(texture_cache_t *cache, texture_cache_entry_t *texture)
{
	_use(cache, texture);
}

texture_cache_entry_t *
texture_cache_find(texture_cache_t *cache, uint32_t key0, uint32_t key1, uint32_t key2)
{
	texture_cache_entry_t * const e = _lookup(cache, key0, key1, key2);

	if (e == NULL) {
		cache->misses++;
		return NULL;
	}

	_use(cache, e);

	return e;
}

const texture_cache_entry_t *
texture_cache_peek(const texture_cache_t *cache, uint32_t key0, uint32_t key1, uint32_t key2)
{
	return _lookup(cache, key0, key1, key2);
}

// Out of every list and back to the free records, its room joined with the gaps on both sides of it into one: the
// bytes of that gap, which is above the texture that was just below.
static uint32_t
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

	// The gaps, while the VRAM order still has the texture between them.
	const uint16_t lower = e->lower;
	const uint16_t higher = e->higher;
	const uint32_t over = _gap_above(cache, i);
	const uint32_t under = _gap_above(cache, lower);
	const uint32_t joined = under + e->size + over;

	_gap_unlink(cache, i, over);
	_gap_unlink(cache, lower, under);
	_gap_link(cache, lower, joined);

	// The VRAM order.
	if (lower != NONE) {
		records[lower].higher = higher;
	} else {
		cache->lowest = higher;
	}

	if (higher != NONE) {
		records[higher].lower = lower;
	} else {
		cache->highest = lower;
	}

	_age_unlink(cache, i);

	cache->bytes_used -= e->size;
	cache->entries--;

	e->hash_next = cache->free;
	cache->free = i;

	return joined;
}

void
texture_cache_remove(texture_cache_t *cache, texture_cache_entry_t *texture)
{
	(void)_drop(cache, (uint16_t)(texture - cache->records));

	// A kept texture's room may join what a failed add found.
	cache->reachable = cache->size;
}

// A gap for bytes, as the texture just below it (NONE for the region's start): one from the first list that has a
// gap that fits, near the smallest. Returns false only when no gap fits.
static bool
_gap_find(const texture_cache_t *cache, uint32_t bytes, uint16_t *below)
{
	const texture_cache_entry_t * const records = cache->records;
	const uint32_t own = _gap_list(bytes);
	// The first list whose every gap fits is the one after the list of a gap one unit short: the size's own list when
	// the size is the least of that list (as each one under 32 units is), or the next.
	const uint32_t sure = _gap_list(bytes - TEXTURE_CACHE_UNIT) + 1;
	const uint32_t list = _gap_list_from(cache, sure);
	const bool start_fits = (cache->start_gap >= bytes);

	if (own < sure) {
		// Its own list has gaps of its size and gaps shorter than it. While there is another gap to take only a few are
		// tried; with none, every one is, since an add evicts nothing while a gap fits. //? How many there are in a full
		// region isn't counted: a gap that long is soon taken by a smaller texture, so few are expected, and
		// sdk/tests/texture_cache_cost.py's evictions at 1400 textures would show them.
		const bool other = (list < TEXTURE_CACHE_GAP_LISTS) || start_fits;
		uint32_t tries = other ? GAP_TRIES : UINT32_MAX;

		for (uint16_t i = _gap_first(cache, own); (i != NONE) && (tries != 0); i = records[i].gap_next) {
			if (_gap_above(cache, i) >= bytes) {
				*below = i;
				return true;
			}

			tries--;
		}
	}

	// The gap at the region's start is in no list: taken when no gap of a list below its own fits.
	if (start_fits && (_gap_list(cache->start_gap) <= list)) {
		*below = NONE;
		return true;
	}

	if (list == TEXTURE_CACHE_GAP_LISTS) {
		return false;
	}

	*below = cache->gap_first[list];
	return true;
}

// Whether evicting every evictable texture would leave a gap for bytes, asked when no gap fits. What evicting joins
// into one gap is a run of evictable textures and the gaps beside them, between two kept textures or the region's
// ends, so one run as large is enough. The walk starts at the run of the oldest texture: the textures round it are
// often as old, placed when it was, and then a few steps answer. It goes round the whole region only when no run is
// large enough, and what it found then holds until the next frame: a find or an add only turns evictable room into
// kept, and an eviction leaves the same run.
static bool
_room_reachable(texture_cache_t *cache, uint32_t bytes)
{
	const texture_cache_entry_t * const records = cache->records;
	const uint16_t oldest = cache->oldest;

	// The age list runs in order of used_at, so nothing is evictable unless the oldest texture is.
	if ((bytes > cache->reachable) || (oldest == NONE) || _kept(cache, &records[oldest])) {
		return false;
	}

	// Down from the oldest texture to the first one of its run.
	const uint8_t *top = _end_of(&records[oldest]);
	const uint8_t *bottom;
	uint16_t first = oldest;

	for (;;) {
		const uint16_t lower = records[first].lower;

		bottom = (lower != NONE) ? _end_of(&records[lower]) : cache->base;

		if ((uint32_t)(top - bottom) >= bytes) {
			return true;
		}

		if ((lower == NONE) || _kept(cache, &records[lower])) {
			break;
		}

		first = lower;
	}

	// Up from it, over the region's end to its start, and back to that run's first texture. The run up to each texture
	// is measured on reaching it; a kept one ends it, and the next starts at its end.
	uint32_t largest = 0;
	uint16_t i = records[oldest].higher;

	while (i != first) {
		top = (i != NONE) ? (const uint8_t *)records[i].vram : (cache->base + cache->size);

		const uint32_t run = (uint32_t)(top - bottom);

		if (run >= bytes) {
			return true;
		}

		largest = (run > largest) ? run : largest;

		if (i == NONE) {
			bottom = cache->base;
			i = cache->lowest;
			continue;
		}

		if (_kept(cache, &records[i])) {
			bottom = _end_of(&records[i]);
		}

		i = records[i].higher;
	}

	cache->reachable = largest;

	return false;
}

// The first run of gaps and evictable textures together, counting from one end of the region, that holds bytes:
// the kept texture on that end's side of the run, or NONE when the run starts at the region's end itself. The walk
// stops at the first texture that shows the run is large enough. When no run is, it has measured every one, and the
// largest holds until the next frame for the reason _room_reachable gives, so both kinds of add share it.
static bool
_run_from_low(texture_cache_t *cache, uint32_t bytes, uint16_t *side)
{
	const texture_cache_entry_t * const records = cache->records;
	const uint8_t *bottom = cache->base;
	uint32_t largest = 0;
	uint16_t kept = NONE;
	uint16_t i = cache->lowest;

	for (;;) {
		const uint8_t * const top = (i != NONE) ? (const uint8_t *)records[i].vram : (cache->base + cache->size);
		const uint32_t run = (uint32_t)(top - bottom);

		if (run >= bytes) {
			*side = kept;
			return true;
		}

		largest = (run > largest) ? run : largest;

		if (i == NONE) {
			break;
		}

		if (_kept(cache, &records[i])) {
			kept = i;
			bottom = _end_of(&records[i]);
		}

		i = records[i].higher;
	}

	cache->reachable = largest;

	return false;
}

// The same from the region's high end down.
static bool
_run_from_high(texture_cache_t *cache, uint32_t bytes, uint16_t *side)
{
	const texture_cache_entry_t * const records = cache->records;
	const uint8_t *top = cache->base + cache->size;
	uint32_t largest = 0;
	uint16_t kept = NONE;
	uint16_t i = cache->highest;

	for (;;) {
		const uint8_t * const bottom = (i != NONE) ? _end_of(&records[i]) : cache->base;
		const uint32_t run = (uint32_t)(top - bottom);

		if (run >= bytes) {
			*side = kept;
			return true;
		}

		largest = (run > largest) ? run : largest;

		if (i == NONE) {
			break;
		}

		if (_kept(cache, &records[i])) {
			kept = i;
			top = (const uint8_t *)records[i].vram;
		}

		i = records[i].lower;
	}

	cache->reachable = largest;

	return false;
}

// Evicts a texture: the bytes of the gap it leaves, above the texture that was just below it.
static uint32_t
_evict(texture_cache_t *cache, uint16_t victim)
{
	assert((victim != NONE) && !_kept(cache, &cache->records[victim]));

	cache->evictions++;

	return _drop(cache, victim);
}

// Evicts the oldest texture: the bytes of that gap, and the texture it is above.
static uint32_t
_evict_oldest(texture_cache_t *cache, uint16_t *below)
{
	const uint16_t victim = cache->oldest;

	assert(victim != NONE);

	*below = cache->records[victim].lower;

	return _evict(cache, victim);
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

// Places a texture in the gap above another (NONE for the gap at the region's start), at that gap's low or high end,
// with a free record: into every list, and what is left of the gap back into the books.
static texture_cache_entry_t *
_place(texture_cache_t *cache, uint32_t key0, uint32_t key1, uint32_t key2, uint32_t bytes, uint16_t below,
    texture_cache_end_t end)
{
	texture_cache_entry_t * const records = cache->records;
	const uint32_t gap = _gap_above(cache, below);

	assert((cache->free != NONE) && (gap >= bytes));

	_gap_unlink(cache, below, gap);

	const uint16_t i = cache->free;
	texture_cache_entry_t * const e = &records[i];
	uint8_t * const bottom = (below != NONE) ? _end_of(&records[below]) : cache->base;
	const bool high = (end == TEXTURE_CACHE_END_HIGH);

	cache->free = e->hash_next;

	e->key[0] = key0;
	e->key[1] = key1;
	e->key[2] = key2;
	e->vram = high ? (bottom + (gap - bytes)) : bottom;
	e->size = bytes;
	e->used_at = cache->frame;
	e->user = 0;

	// The hash bucket's first.
	uint16_t * const bucket = &records[_hash(key0, key1, key2) & cache->bucket_mask].bucket;

	e->hash_next = *bucket;
	*bucket = i;

	// The VRAM order, just above the texture below its gap.
	uint16_t * const link = (below != NONE) ? &records[below].higher : &cache->lowest;

	e->lower = below;
	e->higher = *link;

	if (e->higher != NONE) {
		records[e->higher].lower = i;
	} else {
		cache->highest = i;
	}

	*link = i;

	// What is left is above the new texture, or below it, which is above the texture that was below the gap.
	_gap_link(cache, high ? below : i, gap - bytes);
	_age_append(cache, i);

	cache->bytes_used += bytes;
	cache->entries++;

	return e;
}

texture_cache_entry_t *
texture_cache_add(texture_cache_t *cache, uint32_t key0, uint32_t key1, uint32_t key2, uint32_t size)
{
	assert((_lookup(cache, key0, key1, key2) == NULL) && "texture_cache_add: the key is in the cache already");

	if (size == 0) {
		return NULL;
	}

	// Before rounding up, which would wrap for a size near 4 GB: the region's size is a multiple of the unit.
	if (size > cache->size) {
		return _fail(cache, false);
	}

	const uint32_t bytes = (size + (TEXTURE_CACHE_UNIT - 1)) & ~(uint32_t)(TEXTURE_CACHE_UNIT - 1);
	texture_cache_entry_t * const records = cache->records;
	uint16_t below = NONE;
	bool fits = _gap_find(cache, bytes, &below);

	// Nothing is evicted unless evicting is sure to place the texture: first the room, then a record.
	if (!fits && !_room_reachable(cache, bytes)) {
		return _fail(cache, false);
	}

	// The age list runs in order of used_at, so the oldest texture is evictable if any is.
	if ((cache->free == NONE) && ((cache->oldest == NONE) || _kept(cache, &records[cache->oldest]))) {
		return _fail(cache, true);
	}

	// Evicting the oldest texture frees a record, and it is evictable until there is room: the run _room_reachable
	// found holds an evictable texture, or it would be a gap that fits.
	while (!fits || (cache->free == NONE)) {
		uint16_t under;
		const uint32_t joined = _evict_oldest(cache, &under);

		if (fits) {
			// Evicted for its record alone: the gap found may have been beside it, and is now part of a larger one.
			fits = _gap_find(cache, bytes, &below);
		} else if (joined >= bytes) {
			// No gap fitted before, so none but this one can.
			below = under;
			fits = true;
		}
	}

	// At the start of its gap, and what is left of the gap above it.
	return _place(cache, key0, key1, key2, bytes, below, TEXTURE_CACHE_END_LOW);
}

texture_cache_entry_t *
texture_cache_add_end(texture_cache_t *cache, uint32_t key0, uint32_t key1, uint32_t key2, uint32_t size,
    texture_cache_end_t end)
{
	assert((_lookup(cache, key0, key1, key2) == NULL) && "texture_cache_add_end: the key is in the cache already");
	assert(((end == TEXTURE_CACHE_END_LOW) || (end == TEXTURE_CACHE_END_HIGH)) && "texture_cache_add_end: no such end");

	if (size == 0) {
		return NULL;
	}

	// Before rounding up, as texture_cache_add's.
	if (size > cache->size) {
		return _fail(cache, false);
	}

	const uint32_t bytes = (size + (TEXTURE_CACHE_UNIT - 1)) & ~(uint32_t)(TEXTURE_CACHE_UNIT - 1);
	texture_cache_entry_t * const records = cache->records;
	const bool high = (end == TEXTURE_CACHE_END_HIGH);
	uint16_t side = NONE;

	if ((bytes > cache->reachable) ||
	    !(high ? _run_from_high(cache, bytes, &side) : _run_from_low(cache, bytes, &side))) {
		return _fail(cache, false);
	}

	// With no free record and nothing evictable, the run is a gap and there is no record for it.
	if ((cache->free == NONE) && ((cache->oldest == NONE) || _kept(cache, &records[cache->oldest]))) {
		return _fail(cache, true);
	}

	// The run's textures that lie where this one goes, from its side of the run on: they are evictable, or the run
	// would have ended before them.
	if (high) {
		uint8_t * const top = (side != NONE) ? (uint8_t *)records[side].vram : (cache->base + cache->size);
		uint16_t i = (side != NONE) ? records[side].lower : cache->highest;

		while ((i != NONE) && (_end_of(&records[i]) > (top - bytes))) {
			const uint16_t next = records[i].lower;

			(void)_evict(cache, i);
			i = next;
		}
	} else {
		uint8_t * const bottom = (side != NONE) ? _end_of(&records[side]) : cache->base;
		uint16_t i = (side != NONE) ? records[side].higher : cache->lowest;

		while ((i != NONE) && ((uint8_t *)records[i].vram < (bottom + bytes))) {
			const uint16_t next = records[i].higher;

			(void)_evict(cache, i);
			i = next;
		}
	}

	// It lay on no texture, and every record holds one: the oldest goes for its record. That may widen the gap, but on
	// the far side only, as the near one is a kept texture or the region's end.
	if (cache->free == NONE) {
		uint16_t under;

		(void)_evict_oldest(cache, &under);
	}

	// The gap's lower neighbour, asked for after the evictions: from the high end one of them may have been it.
	const uint16_t below = !high ? side : ((side != NONE) ? records[side].lower : cache->highest);

	return _place(cache, key0, key1, key2, bytes, below, end);
}

texture_cache_entry_t *
texture_cache_above(const texture_cache_t *cache, const texture_cache_entry_t *texture)
{
	const uint16_t i = (texture != NULL) ? texture->higher : cache->lowest;

	return (i != NONE) ? &cache->records[i] : NULL;
}

void
texture_cache_stats_get(const texture_cache_t *cache, texture_cache_stats_t *stats)
{
	const texture_cache_entry_t * const records = cache->records;
	uint32_t largest = cache->start_gap;

	// By the textures, not by the lists: it is not asked each frame, and it doesn't lean on the books it reports on.
	for (uint16_t i = cache->lowest; i != NONE; i = records[i].higher) {
		const uint32_t gap = _gap_above(cache, i);

		largest = (gap > largest) ? gap : largest;
	}

	stats->hits = cache->hits;
	stats->misses = cache->misses;
	stats->evictions = cache->evictions;
	stats->failures = cache->failures;
	stats->record_failures = cache->record_failures;
	stats->entries = cache->entries;
	stats->bytes_used = cache->bytes_used;
	stats->largest_gap = largest;
}
