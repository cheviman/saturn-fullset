/**
 *    Name:         texture_cache_test.c
 *    Description:  Host-side test of the VDP1 texture cache (#904): a model of the textures the test believes the
 *                  cache holds, checked against what the cache's records say after every find and add, across random
 *                  workloads that slide a window of keys through frames, plus the init's rejections, the two-frame
 *                  eviction and a merge of two evictions into one gap. After every call the cache's books are checked
 *                  too, the gaps in its lists against the ones between the textures (#968), and its evictions and
 *                  failures are compared with those of a best fit, the placement before #968, on the same workloads.
 *                  texture_cache_add_end (#988) has the same random workloads with textures of two kinds, each place it
 *                  gives and each texture it evicts checked against the model's own, and the case it was made for,
 *                  where texture_cache_add fails. The cache never writes the region, so the test gives it a fake base
 *                  it never dereferences and reads every address as an offset.
 *    Version:      0.3.1
 *    Created:      21-12-2026
 *    Modified:     23-12-2026 (0.3.1: short_gap, a gap one unit short by hand, for control_overlap, #988);
 *                  23-12-2026 (0.3.0: texture_cache_add_end's checks, and that no failed add evicts, #988);
 *                  21-12-2026 (0.2.0: the gap lists checked, and the comparison with a best fit, #968)
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "texture_cache.h"

/* The cache never touches its region, so the test hands it a base it never dereferences and reads every address the
 * cache gives as an offset from here. 20H bytes is the unit a CMDSRCA counts in (texture_cache.h). */
#define REGION_BASE 0x25C10000u
#define UNIT TEXTURE_CACHE_UNIT

/* The model holds at most this many textures, and the random workloads use at most this many keys. */
#define HELD_MAX 4096
#define KEYS_MAX 600

/* The most records a workload gives the cache: OutRunners' port's store of pictures (#968). */
#define RECORDS_MAX 1400

/* The cache's "no record", its links being 16-bit indices (texture_cache.h, TEXTURE_CACHE_RECORDS_MAX). */
#define NO_RECORD 0xFFFFu

static uint32_t round_up(uint32_t size) {
	return ((size + UNIT - 1u) / UNIT) * UNIT;
}

static int g_failed = 0;

static int ok(const char *name) {
	printf("ok   %s\n", name);
	return 0;
}

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
static int failf(const char *name, const char *fmt, ...) {
	va_list args;
	printf("FAIL %s: ", name);
	va_start(args, fmt);
	vprintf(fmt, args);
	va_end(args);
	printf("\n");
	g_failed = 1;
	return 1;
}

/* The cache under test, the records it owns, and the shape it was given. */
static texture_cache_t g_cache;
static texture_cache_entry_t g_records[RECORDS_MAX];
static uint32_t g_record_count;
static uint32_t g_region_units;
static uint32_t g_kept;
static uint32_t g_frame;

/* One texture the test believes the cache holds: the key, where the cache placed it, how much, and the last frame
 * that used it. The oracle; it never asks the cache what is right. */
typedef struct held {
	uint32_t key[3];
	uint32_t offset;
	uint32_t size;
	uint32_t used_at;
} held_t;

static held_t g_held[HELD_MAX];
static uint32_t g_held_count;

/* What the cache walked out of its records, for the checks to compare against the model. */
static held_t g_seen[HELD_MAX];
static uint32_t g_seen_count;

/* The test's own counts, which texture_cache_stats_get() must agree with. */
static uint32_t g_hits;
static uint32_t g_misses;
static uint32_t g_evictions;
static uint32_t g_failures;
static uint32_t g_record_failures;

/* The test's own random numbers (a 32-bit LCG, Numerical Recipes' constants), so a seed gives the same sequence on
 * every host. */
static uint32_t g_rng;

static uint32_t rng_next(uint32_t bound) {
	g_rng = g_rng * 1664525u + 1013904223u;
	return (g_rng >> 8) % bound;
}

/* A texture is kept while its last use falls in the kept frames, the current one included. */
static bool is_kept(uint32_t used_at) {
	return (g_frame - used_at) < g_kept;
}

/* The offset of an address the cache gave, as bytes from the region's base. */
static uint32_t offset_of(const texture_cache_entry_t *e) {
	return (uint32_t)((uintptr_t)e->vram - REGION_BASE);
}

static held_t *held_find(const uint32_t *key) {
	for (uint32_t i = 0; i < g_held_count; i++) {
		if ((g_held[i].key[0] == key[0]) &&
		    (g_held[i].key[1] == key[1]) &&
		    (g_held[i].key[2] == key[2])) {
			return &g_held[i];
		}
	}
	return NULL;
}

/* Drops the held texture at idx, keeping the array packed by moving the last one into its place. */
static void held_remove_at(uint32_t idx) {
	g_held_count--;
	if (idx < g_held_count) {
		g_held[idx] = g_held[g_held_count];
	}
}

static void held_add(const uint32_t *key, uint32_t offset, uint32_t size, uint32_t used_at) {
	held_t *h = &g_held[g_held_count++];
	h->key[0] = key[0];
	h->key[1] = key[1];
	h->key[2] = key[2];
	h->offset = offset;
	h->size = size;
	h->used_at = used_at;
}

/* Sets a fresh cache over a region of region_bytes bytes, record_count records, kept_frames kept frames, and resets
 * the model and the counts to match. */
static void cache_reset(uint32_t region_bytes, uint32_t records, uint32_t kept) {
	g_region_units = region_bytes / UNIT;
	g_record_count = records;
	g_kept = kept;
	g_frame = 0;
	g_held_count = 0;
	g_seen_count = 0;
	g_hits = 0;
	g_misses = 0;
	g_evictions = 0;
	g_failures = 0;
	g_record_failures = 0;
	if (texture_cache_init(&g_cache, (void *)(uintptr_t)REGION_BASE, region_bytes, g_records, records, kept) != 0) {
		failf("init", "texture_cache_init returned an error for region %u records %u kept %u",
		    (unsigned)region_bytes, (unsigned)records, (unsigned)kept);
	}
}

/* Walks the cache's records in VRAM order, from cache.lowest through each record's higher, copying what they say into
 * g_seen[]. Returns false, with a failure, if the walk doesn't end within record_count steps: a cycle in the records. */
static bool cache_walk(const char *name) {
	uint32_t count = 0;
	uint16_t idx = g_cache.lowest;
	while (idx != NO_RECORD) {
		if (count >= g_record_count) {
			failf(name, "the VRAM walk exceeded record_count %u (a loop)", (unsigned)g_record_count);
			return false;
		}
		const texture_cache_entry_t *e = &g_records[idx];
		g_seen[count].key[0] = e->key[0];
		g_seen[count].key[1] = e->key[1];
		g_seen[count].key[2] = e->key[2];
		g_seen[count].offset = offset_of(e);
		g_seen[count].size = e->size;
		g_seen[count].used_at = e->used_at;
		count++;
		idx = e->higher;
	}
	g_seen_count = count;
	return true;
}

/* In the walked order each texture must start at or after the previous one's end, sit on UNIT, hold a size that is a
 * multiple of UNIT and not zero, and stay inside the region. */
static int check_layout(const char *name) {
	if (!cache_walk(name)) {
		return 1;
	}
	const uint32_t count = g_seen_count;
	uint32_t region_bytes = g_region_units * UNIT;
	for (uint32_t i = 1; i < count; i++) {
		uint32_t prev_end = g_seen[i - 1].offset + g_seen[i - 1].size;
		if (g_seen[i].offset < prev_end) {
			return failf(name, "overlaps: offset %u size %u starts before the previous ends at %u",
			    (unsigned)g_seen[i].offset, (unsigned)g_seen[i].size, (unsigned)prev_end);
		}
	}
	for (uint32_t i = 0; i < count; i++) {
		if ((g_seen[i].offset % UNIT) != 0) {
			return failf(name, "offset %u is not a multiple of %u",
			    (unsigned)g_seen[i].offset, (unsigned)UNIT);
		}
		if ((g_seen[i].size % UNIT) != 0) {
			return failf(name, "size %u is not a multiple of %u",
			    (unsigned)g_seen[i].size, (unsigned)UNIT);
		}
		if (g_seen[i].size == 0) {
			return failf(name, "a texture of size 0 at offset %u", (unsigned)g_seen[i].offset);
		}
		if ((g_seen[i].offset + g_seen[i].size) > region_bytes) {
			return failf(name, "outside the region: offset %u + size %u past %u",
			    (unsigned)g_seen[i].offset, (unsigned)g_seen[i].size, (unsigned)region_bytes);
		}
	}
	return 0;
}

/* The units of the gaps a list holds, as TEXTURE_CACHE_GAP_LISTS states them: written from the list's number to the
 * sizes, the other way round from the cache's own. */
static void gap_list_range(uint32_t list, uint32_t *least, uint32_t *most) {
	if (list < 32) {
		*least = list;
		*most = list;
		return;
	}
	const uint32_t doublings = (list / 16) - 1;
	*least = (16 + (list % 16)) << doublings;
	*most = (list == (TEXTURE_CACHE_GAP_LISTS - 1)) ? UINT32_MAX : (*least + (1u << doublings) - 1);
}

/* The cache's books against a walk of its textures, once check_layout has passed them: each gap above a texture is in
 * one list, that of its size, and nothing else is in any; the gap at the region's start is the cache's start_gap; the
 * links down answer the links up; and the list by age holds every texture, its last uses in order. */
static int check_books(const char *name) {
	static uint32_t gap_above[RECORDS_MAX];
	static bool listed[RECORDS_MAX];
	const uint32_t region_bytes = g_region_units * UNIT;
	uint32_t gaps = 0;
	uint32_t end = 0;
	uint16_t below = NO_RECORD;
	uint16_t idx = g_cache.lowest;

	memset(gap_above, 0, sizeof(gap_above));
	memset(listed, 0, sizeof(listed));
	for (;;) {
		const uint32_t start = (idx != NO_RECORD) ? offset_of(&g_records[idx]) : region_bytes;
		const uint32_t gap = start - end;
		if (below != NO_RECORD) {
			gap_above[below] = gap;
			gaps += (gap != 0) ? 1 : 0;
		} else if (g_cache.start_gap != gap) {
			return failf(name, "start gap: the cache has %u bytes at the region's start, the textures leave %u",
			    (unsigned)g_cache.start_gap, (unsigned)gap);
		}
		if (idx == NO_RECORD) {
			break;
		}
		if (g_records[idx].lower != below) {
			return failf(name, "VRAM order: record %u has %u below it, and the walk came from %u", (unsigned)idx,
			    (unsigned)g_records[idx].lower, (unsigned)below);
		}
		end = start + g_records[idx].size;
		below = idx;
		idx = g_records[idx].higher;
	}
	if (g_cache.highest != below) {
		return failf(name, "VRAM order: the cache's highest is record %u, and the walk up ends at %u",
		    (unsigned)g_cache.highest, (unsigned)below);
	}

	uint32_t found = 0;
	for (uint32_t list = 0; list < TEXTURE_CACHE_GAP_LISTS; list++) {
		if ((g_cache.gap_map[list / 32] & (1u << (list % 32))) == 0) {
			continue;
		}
		uint32_t least;
		uint32_t most;
		uint16_t prev = NO_RECORD;
		gap_list_range(list, &least, &most);
		idx = g_cache.gap_first[list];
		if (idx == NO_RECORD) {
			return failf(name, "gap list %u: marked as having a gap, and empty", (unsigned)list);
		}
		while (idx != NO_RECORD) {
			if ((idx >= g_record_count) || (gap_above[idx] == 0)) {
				return failf(name, "gap list %u: record %u is in it with no gap above", (unsigned)list, (unsigned)idx);
			}
			if (listed[idx]) {
				return failf(name, "gap list %u: record %u is in the lists twice", (unsigned)list, (unsigned)idx);
			}
			const uint32_t units = gap_above[idx] / UNIT;
			if ((units < least) || (units > most)) {
				return failf(name, "gap list %u: a gap of %u units in it, and its sizes are %u to %u", (unsigned)list,
				    (unsigned)units, (unsigned)least, (unsigned)most);
			}
			if (g_records[idx].gap_prev != prev) {
				return failf(name, "gap list %u: record %u has %u before it, and the walk came from %u", (unsigned)list,
				    (unsigned)idx, (unsigned)g_records[idx].gap_prev, (unsigned)prev);
			}
			listed[idx] = true;
			found++;
			prev = idx;
			idx = g_records[idx].gap_next;
		}
	}
	if (found != gaps) {
		return failf(name, "gap lists: %u gaps in them, and %u between the textures", (unsigned)found, (unsigned)gaps);
	}

	uint32_t aged = 0;
	uint16_t before = NO_RECORD;
	for (idx = g_cache.oldest; idx != NO_RECORD; idx = g_records[idx].newer) {
		if (aged >= g_record_count) {
			return failf(name, "age list: longer than the %u records (a loop)", (unsigned)g_record_count);
		}
		if (g_records[idx].older != before) {
			return failf(name, "age list: record %u has %u before it, and the walk came from %u", (unsigned)idx,
			    (unsigned)g_records[idx].older, (unsigned)before);
		}
		if ((before != NO_RECORD) && (g_records[before].used_at > g_records[idx].used_at)) {
			return failf(name, "age list: record %u, last used at %u, before one last used at %u", (unsigned)before,
			    (unsigned)g_records[before].used_at, (unsigned)g_records[idx].used_at);
		}
		aged++;
		before = idx;
	}
	if ((aged != g_cache.entries) || (g_cache.newest != before)) {
		return failf(name, "age list: %u textures up to record %u, and the cache holds %u up to %u", (unsigned)aged,
		    (unsigned)before, (unsigned)g_cache.entries, (unsigned)g_cache.newest);
	}
	return 0;
}

/* After an add: every texture walked must be one the model already held at the same offset and size (a texture never
 * moves), or the new_key the add just placed. Every model texture not walked was evicted by this add and must not be
 * kept. The evictions the cache counted must equal the ones the model lost. */
static int check_against_model(const char *name, const uint32_t *new_key, uint32_t evictions_before) {
	if (!cache_walk(name)) {
		return 1;
	}
	const uint32_t count = g_seen_count;
	bool new_key_seen = false;
	for (uint32_t i = 0; i < count; i++) {
		held_t *h = held_find(g_seen[i].key);
		if (h != NULL) {
			if (h->offset != g_seen[i].offset) {
				return failf(name, "texture moved: key {%u,%u,%u} at offset %u, the model has it at %u",
				    (unsigned)g_seen[i].key[0], (unsigned)g_seen[i].key[1],
				    (unsigned)g_seen[i].key[2],
				    (unsigned)g_seen[i].offset, (unsigned)h->offset);
			}
			if (h->size != g_seen[i].size) {
				return failf(name, "texture size changed: key {%u,%u,%u} size %u, the model has %u",
				    (unsigned)g_seen[i].key[0], (unsigned)g_seen[i].key[1],
				    (unsigned)g_seen[i].key[2],
				    (unsigned)g_seen[i].size, (unsigned)h->size);
			}
		} else if ((new_key != NULL) &&
			   (g_seen[i].key[0] == new_key[0]) &&
			   (g_seen[i].key[1] == new_key[1]) &&
			   (g_seen[i].key[2] == new_key[2])) {
			new_key_seen = true;
		} else {
			return failf(name, "unexpected texture: key {%u,%u,%u} at offset %u",
			    (unsigned)g_seen[i].key[0], (unsigned)g_seen[i].key[1],
			    (unsigned)g_seen[i].key[2], (unsigned)g_seen[i].offset);
		}
	}
	if ((new_key != NULL) && !new_key_seen) {
		return failf(name, "the new texture is not in the cache's records");
	}
	uint32_t evicted_count = 0;
	for (uint32_t i = 0; i < g_held_count;) {
		held_t *h = &g_held[i];
		bool found = false;
		for (uint32_t j = 0; j < count; j++) {
			if ((g_seen[j].key[0] == h->key[0]) &&
			    (g_seen[j].key[1] == h->key[1]) &&
			    (g_seen[j].key[2] == h->key[2])) {
				found = true;
				break;
			}
		}
		if (found) {
			i++;
			continue;
		}
		if (is_kept(h->used_at)) {
			return failf(name, "kept texture evicted: key {%u,%u,%u} used at frame %u, now frame %u",
			    (unsigned)h->key[0], (unsigned)h->key[1], (unsigned)h->key[2],
			    (unsigned)h->used_at, (unsigned)g_frame);
		}
		held_remove_at(i);
		evicted_count++;
	}
	texture_cache_stats_t stats;
	texture_cache_stats_get(&g_cache, &stats);
	uint32_t actual_evictions = stats.evictions - evictions_before;
	if (actual_evictions != evicted_count) {
		return failf(name, "evictions: the cache counted %u, the model lost %u",
		    (unsigned)actual_evictions, (unsigned)evicted_count);
	}
	g_evictions += actual_evictions;
	return 0;
}

/* A held texture's place, for sorting by offset. */
typedef struct span {
	uint32_t offset;
	uint32_t size;
} span_t;

static int span_compare(const void *a, const void *b) {
	const uint32_t x = ((const span_t *)a)->offset;
	const uint32_t y = ((const span_t *)b)->offset;
	return (x > y) - (x < y);
}

/* The largest gap the held textures leave in the region, from the model alone: with kept_only false, the gaps as they
 * stand (what an add places with no eviction, and what stats.largest_gap must say); with kept_only true, the evictable
 * ones counted as free, which is the room an add reaches by evicting every evictable texture. */
static uint32_t model_largest_gap(bool kept_only) {
	static span_t spans[HELD_MAX];
	uint32_t count = 0;
	for (uint32_t i = 0; i < g_held_count; i++) {
		if (!kept_only || is_kept(g_held[i].used_at)) {
			spans[count].offset = g_held[i].offset;
			spans[count].size = g_held[i].size;
			count++;
		}
	}
	qsort(spans, count, sizeof(spans[0]), span_compare);
	const uint32_t region_bytes = g_region_units * UNIT;
	uint32_t end = 0;
	uint32_t largest = 0;
	for (uint32_t i = 0; i < count; i++) {
		/* The model holds only what check_layout passed, so no span starts before the previous one's end. */
		const uint32_t gap = spans[i].offset - end;
		largest = (gap > largest) ? gap : largest;
		end = spans[i].offset + spans[i].size;
	}
	const uint32_t tail = region_bytes - end;
	return (tail > largest) ? tail : largest;
}

/* Whether every record is held by a kept texture, so no record could be freed for the new one. */
static bool records_all_kept(void) {
	if (g_held_count < g_record_count) {
		return false;
	}
	for (uint32_t i = 0; i < g_held_count; i++) {
		if (!is_kept(g_held[i].used_at)) {
			return false;
		}
	}
	return true;
}

/* The counts and what the cache holds must equal the model's. */
static int check_stats(const char *name) {
	texture_cache_stats_t stats;
	texture_cache_stats_get(&g_cache, &stats);
	if (stats.hits != g_hits) {
		return failf(name, "stats: hits %u, the model has %u",
		    (unsigned)stats.hits, (unsigned)g_hits);
	}
	if (stats.misses != g_misses) {
		return failf(name, "stats: misses %u, the model has %u",
		    (unsigned)stats.misses, (unsigned)g_misses);
	}
	if (stats.evictions != g_evictions) {
		return failf(name, "stats: evictions %u, the model has %u",
		    (unsigned)stats.evictions, (unsigned)g_evictions);
	}
	if (stats.failures != g_failures) {
		return failf(name, "stats: failures %u, the model has %u",
		    (unsigned)stats.failures, (unsigned)g_failures);
	}
	if (stats.record_failures != g_record_failures) {
		return failf(name, "stats: record_failures %u, the model has %u",
		    (unsigned)stats.record_failures, (unsigned)g_record_failures);
	}
	if (stats.entries != g_held_count) {
		return failf(name, "stats: entries %u, the model has %u",
		    (unsigned)stats.entries, (unsigned)g_held_count);
	}
	uint32_t expected_bytes = 0;
	for (uint32_t i = 0; i < g_held_count; i++) {
		expected_bytes += g_held[i].size;
	}
	if (stats.bytes_used != expected_bytes) {
		return failf(name, "stats: bytes_used %u, the model has %u",
		    (unsigned)stats.bytes_used, (unsigned)expected_bytes);
	}
	const uint32_t expected_gap = model_largest_gap(false);
	if (stats.largest_gap != expected_gap) {
		return failf(name, "stats: largest_gap %u, the model has %u",
		    (unsigned)stats.largest_gap, (unsigned)expected_gap);
	}
	return 0;
}

/* Everything checked after a call: where the textures are first, then the books that say it, then the counts; and the
 * size over which the cache fails with no walk, which may not be under the room evicting would really leave. */
static int check_state(const char *name) {
	if ((check_layout(name) != 0) || (check_books(name) != 0) || (check_stats(name) != 0)) {
		return 1;
	}
	const uint32_t room = model_largest_gap(true);
	if (g_cache.reachable < room) {
		return failf(name, "reachable: the cache fails with no walk over %u bytes, and evicting leaves a gap of %u",
		    (unsigned)g_cache.reachable, (unsigned)room);
	}
	return 0;
}

/* A find: a key the model holds must be found at the same offset and marked used by this frame; a key it doesn't
 * hold must come back NULL. */
static int do_find(const char *name, uint32_t k0, uint32_t k1, uint32_t k2) {
	uint32_t key[3] = { k0, k1, k2 };
	held_t *h = held_find(key);
	texture_cache_entry_t *e = texture_cache_find(&g_cache, k0, k1, k2);
	if (h != NULL) {
		if (e == NULL) {
			return failf(name, "lost: key {%u,%u,%u} is held but the cache did not find it",
			    (unsigned)k0, (unsigned)k1, (unsigned)k2);
		}
		if (offset_of(e) != h->offset) {
			return failf(name, "lost: key {%u,%u,%u} at offset %u, the model has it at %u",
			    (unsigned)k0, (unsigned)k1, (unsigned)k2,
			    (unsigned)offset_of(e), (unsigned)h->offset);
		}
		h->used_at = g_frame;
		g_hits++;
	} else {
		if (e != NULL) {
			return failf(name, "phantom: key {%u,%u,%u} found but the model does not hold it",
			    (unsigned)k0, (unsigned)k1, (unsigned)k2);
		}
		g_misses++;
	}
	return 0;
}

/* What either add writes in the texture it places, besides where. */
static int check_entry(const char *name, const texture_cache_entry_t *e, const uint32_t *key, uint32_t rounded) {
	if ((e->key[0] != key[0]) || (e->key[1] != key[1]) || (e->key[2] != key[2])) {
		return failf(name, "add: the entry's key is not the one asked for");
	}
	if (e->size != rounded) {
		return failf(name, "add: size %u, expected %u", (unsigned)e->size, (unsigned)rounded);
	}
	if (e->used_at != g_frame) {
		return failf(name, "add: used_at %u, expected frame %u", (unsigned)e->used_at, (unsigned)g_frame);
	}
	if (e->user != 0) {
		return failf(name, "add: user %u, expected 0", (unsigned)e->user);
	}
	return 0;
}

/* An add of either kind that failed, for a size other than 0: nothing evicted, and unavoidable, since evicting every
 * evictable texture leaves no gap of the rounded size (reachable false) or every record holds a kept texture. The
 * cache asks for the room first, so a record failure is one where the room was reachable. */
static int check_failed_add(const char *name, uint32_t size, bool reachable, bool records_kept,
    uint32_t evictions_before) {
	if (check_against_model(name, NULL, evictions_before) != 0) {
		return 1;
	}
	if (g_evictions != evictions_before) {
		return failf(name, "a failed add evicted %u textures", (unsigned)(g_evictions - evictions_before));
	}
	if (reachable && !records_kept) {
		return failf(name, "avoidable failure: %u bytes (rounded %u) fit once the evictable textures go, and %u of "
		    "%u records hold one", (unsigned)size, (unsigned)round_up(size), (unsigned)g_held_count,
		    (unsigned)g_record_count);
	}
	g_failures++;
	if (reachable) {
		g_record_failures++;
	}
	return 0;
}

/* An add: the model decides first whether the room was there without eviction, and whether a failure was unavoidable;
 * then the cache's answer is checked against it. */
static int do_add(const char *name, uint32_t k0, uint32_t k1, uint32_t k2, uint32_t size) {
	uint32_t key[3] = { k0, k1, k2 };
	uint32_t rounded = round_up(size);
	uint32_t evictions_before = g_evictions;
	const uint32_t region_bytes = g_region_units * UNIT;
	const bool fits_now = (rounded > 0) && (rounded <= region_bytes) && (model_largest_gap(false) >= rounded);
	const bool reachable = (rounded > 0) && (rounded <= region_bytes) && (model_largest_gap(true) >= rounded);
	const bool had_record = (g_held_count < g_record_count);
	const bool records_kept = records_all_kept();

	texture_cache_entry_t *e = texture_cache_add(&g_cache, k0, k1, k2, size);

	if (e != NULL) {
		if (check_against_model(name, key, evictions_before) != 0) {
			return 1;
		}
		if (fits_now && had_record) {
			if (g_evictions != evictions_before) {
				return failf(name, "needless eviction: a gap of %u bytes fit with a record free",
				    (unsigned)rounded);
			}
		}
		if (check_entry(name, e, key, rounded) != 0) {
			return 1;
		}
		held_add(key, offset_of(e), rounded, g_frame);
	} else if ((size != 0) &&
		   (check_failed_add(name, size, reachable, records_kept, evictions_before) != 0)) {
		return 1;
	}
	return 0;
}

/* Where texture_cache_add_end must place size bytes: the place nearest that end of the region that no kept texture
 * lies on. Which is the near side of the first run of gaps and evictable textures that holds them, said without runs
 * nor an order: from the end on, each kept texture in the way moves the place past it, until none is. False when that
 * leaves the region. */
static bool model_end_place(uint32_t size, texture_cache_end_t end, uint32_t *offset) {
	const uint32_t region_bytes = g_region_units * UNIT;
	const bool high = (end == TEXTURE_CACHE_END_HIGH);
	if (size > region_bytes) {
		return false;
	}
	uint32_t at = high ? (region_bytes - size) : 0;
	bool moved = true;
	while (moved) {
		moved = false;
		for (uint32_t i = 0; i < g_held_count; i++) {
			const held_t *h = &g_held[i];
			if (!is_kept(h->used_at) || (h->offset >= (at + size)) || (at >= (h->offset + h->size))) {
				continue;
			}
			if (high && (h->offset < size)) {
				return false;
			}
			at = high ? (h->offset - size) : (h->offset + h->size);
			if ((at + size) > region_bytes) {
				return false;
			}
			moved = true;
		}
	}
	*offset = at;
	return true;
}

/* How often each path of texture_cache_add_end was taken, so the random run can tell that none was left untried. */
typedef struct end_paths {
	/* The textures placed from each end. */
	uint32_t placed[2];
	/* Of those, the ones placed past a kept texture: not at the region's end itself. */
	uint32_t past;
	/* The textures evicted for their place, and those for their record alone. */
	uint32_t in_the_way;
	uint32_t for_record;
} end_paths_t;

static end_paths_t g_end_paths;

/* An add from one end: the model says first where it goes and which textures lie there; then the cache must place it
 * there and evict those and no others, or, with every record taken and none in the way, one of the oldest. */
static int do_add_end(const char *name, uint32_t k0, uint32_t k1, uint32_t k2, uint32_t size, texture_cache_end_t end) {
	const uint32_t key[3] = { k0, k1, k2 };
	const uint32_t rounded = round_up(size);
	const uint32_t evictions_before = g_evictions;
	const bool high = (end == TEXTURE_CACHE_END_HIGH);
	const bool had_record = (g_held_count < g_record_count);
	const bool records_kept = records_all_kept();
	uint32_t place = 0;
	const bool room = model_end_place(rounded, end, &place);
	uint32_t in_the_way = 0;
	uint32_t oldest_at = UINT32_MAX;
	uint32_t oldest_count = 0;

	for (uint32_t i = 0; i < g_held_count; i++) {
		const held_t *h = &g_held[i];
		if (room && (h->offset < (place + rounded)) && (place < (h->offset + h->size))) {
			in_the_way++;
		}
		if (h->used_at < oldest_at) {
			oldest_at = h->used_at;
			oldest_count = 0;
		}
		oldest_count += (h->used_at == oldest_at) ? 1 : 0;
	}
	const bool for_record = (in_the_way == 0) && !had_record;

	const texture_cache_entry_t *e = texture_cache_add_end(&g_cache, k0, k1, k2, size, end);

	if (e == NULL) {
		return (size == 0) ? 0 : check_failed_add(name, size, room, records_kept, evictions_before);
	}
	if (check_against_model(name, key, evictions_before) != 0) {
		return 1;
	}
	if (!room) {
		return failf(name, "impossible add: %u bytes placed at offset %u, and no run without a kept texture holds them",
		    (unsigned)rounded, (unsigned)offset_of(e));
	}
	if (offset_of(e) != place) {
		return failf(name, "wrong place: %u bytes at offset %u, and the first run from the %s end puts them at %u",
		    (unsigned)rounded, (unsigned)offset_of(e), high ? "high" : "low", (unsigned)place);
	}
	/* check_against_model took the evicted textures out of the model. No texture may be left where the new one is, which
	 * check_layout sees, so the right number of evictions is the right textures. */
	const uint32_t evicted = g_evictions - evictions_before;
	if (evicted != (in_the_way + (for_record ? 1 : 0))) {
		return failf(name, "needless eviction: %u evicted, and %u lay where the texture goes, with %s record free",
		    (unsigned)evicted, (unsigned)in_the_way, had_record ? "a" : "no");
	}
	if (for_record) {
		uint32_t left = 0;
		for (uint32_t i = 0; i < g_held_count; i++) {
			left += (g_held[i].used_at == oldest_at) ? 1 : 0;
		}
		if (left != (oldest_count - 1)) {
			return failf(name, "evicted for its record: not one of the oldest, last used at %u", (unsigned)oldest_at);
		}
	}
	if (check_entry(name, e, key, rounded) != 0) {
		return 1;
	}
	held_add(key, place, rounded, g_frame);

	g_end_paths.placed[high ? 1 : 0]++;
	g_end_paths.past += ((high ? (g_region_units * UNIT - rounded) : 0) != place) ? 1 : 0;
	g_end_paths.in_the_way += in_the_way;
	g_end_paths.for_record += for_record ? 1 : 0;
	return 0;
}

/* The random workloads: RANDOM_SEEDS seeds, each a region, a record count, kept frames and a universe of keys whose
 * sizes are fixed and whose window slides with the frame. The first half's textures are up to a sixth of the region,
 * so the cache holds a dozen and fails often; the second half's up to a sixtieth, so it holds a hundred or more and
 * the gaps between them are many. */
#define RANDOM_SEEDS 48
#define RANDOM_FRAMES 400
#define RANDOM_WINDOW 60
#define RANDOM_STEP 3
#define RANDOM_DRAWS 40

static uint32_t g_key_size[KEYS_MAX];

/* Seeds the random numbers, and sets the cache and the keys' sizes for this seed. */
static void random_workload(uint32_t seed) {
	static const uint32_t region_sizes[] = { 4096, 16384, 65536, 442336 };
	static const uint32_t record_sizes[] = { 8, 64, 512 };

	g_rng = seed * 2654435761u;
	const uint32_t region_bytes = region_sizes[seed % 4];
	const uint32_t share = (seed <= (RANDOM_SEEDS / 2)) ? 6 : 60;
	cache_reset(region_bytes, record_sizes[(seed / 4) % 3], seed % 3 + 1);
	for (uint32_t i = 0; i < KEYS_MAX; i++) {
		uint32_t sz = 8 + rng_next(region_bytes / share);
		if ((i % 4) == 0) {
			sz |= 3;
		}
		g_key_size[i] = sz;
	}
	/* One key in 50 is sized larger than the region, so its add must always fail. */
	for (uint32_t i = 0; i < (KEYS_MAX / 50); i++) {
		const uint32_t idx = rng_next(KEYS_MAX);
		g_key_size[idx] = region_bytes + 1 + rng_next(64);
	}
}

/* The key a frame draws next: one of the window's. */
static uint32_t random_draw(uint32_t frame) {
	return (frame * RANDOM_STEP + rng_next(RANDOM_WINDOW)) % KEYS_MAX;
}

/* The key a frame draws next when there are two kinds: one draw in two is of a kind that stays, 16 keys that change by
 * one every 16 frames, and the others go by as random_draw's do. The first are the even keys, the others the odd. */
#define KIND_WINDOW 16
#define KIND_FRAMES 16
#define KIND_KEYS (KEYS_MAX / 2)

static uint32_t kinds_draw(uint32_t frame) {
	if (rng_next(2) == 0) {
		return 2 * ((frame / KIND_FRAMES + rng_next(KIND_WINDOW)) % KIND_KEYS);
	}
	return 2 * ((frame * RANDOM_STEP + rng_next(RANDOM_WINDOW)) % KIND_KEYS) + 1;
}

/* The add of a missed key: texture_cache_add, or with two kinds texture_cache_add_end, the kind that stays from the
 * low end and the other from the high one. In half of those seeds (each twelve have every region, record count and
 * kept frames) one add in four is a texture_cache_add, as a program may mix them. */
static int random_add(const char *name, bool kinds, uint32_t seed, uint32_t ki, const uint32_t *key) {
	const bool mixed = ((seed / 12) % 2) != 0;
	if (!kinds || (mixed && (rng_next(4) == 0))) {
		return do_add(name, key[0], key[1], key[2], g_key_size[ki]);
	}
	return do_add_end(name, key[0], key[1], key[2], g_key_size[ki],
	    ((ki % 2) == 0) ? TEXTURE_CACHE_END_LOW : TEXTURE_CACHE_END_HIGH);
}

/* RANDOM_FRAMES frames of finds and adds of each random workload, everything checked after every call. One frame in 25
 * drops a held texture; one frame in 150 clears the cache. At the end every path must have been exercised. */
static int random_run(const char *name, bool kinds) {
	/* Every seed's counts added up, so the run says how often each path was taken. */
	uint32_t hits = 0;
	uint32_t misses = 0;
	uint32_t evictions = 0;
	uint32_t room_failures = 0;
	uint32_t record_failures = 0;

	for (uint32_t seed = 1; seed <= RANDOM_SEEDS; seed++) {
		random_workload(seed);

		for (uint32_t frame = 0; frame < RANDOM_FRAMES; frame++) {
			texture_cache_frame_next(&g_cache);
			g_frame++;

			if (check_state(name) != 0) {
				return 1;
			}

			/* One frame in 25 drops a held texture, its record found by walking the textures held in VRAM order (not
			 * by find, which would count a hit; not among all the records, as a free one keeps an old key). */
			if (((frame % 25) == 0) && (g_held_count > 0)) {
				const uint32_t pick = rng_next(g_held_count);
				const held_t *h = &g_held[pick];
				texture_cache_entry_t *victim = NULL;
				for (uint16_t ri = g_cache.lowest; ri != NO_RECORD; ri = g_records[ri].higher) {
					if ((g_records[ri].key[0] == h->key[0]) && (g_records[ri].key[1] == h->key[1]) &&
					    (g_records[ri].key[2] == h->key[2])) {
						victim = &g_records[ri];
						break;
					}
				}
				if (victim == NULL) {
					return failf(name, "seed %u frame %u: a held texture is not among the cache's",
					    (unsigned)seed, (unsigned)frame);
				}
				texture_cache_remove(&g_cache, victim);
				held_remove_at(pick);
				if (check_state(name) != 0) {
					return 1;
				}
			}

			/* One frame in 150 clears the cache, as a new level or race would. */
			if ((frame % 150) == 0) {
				texture_cache_clear(&g_cache);
				g_held_count = 0;
				if (check_state(name) != 0) {
					return 1;
				}
			}

			const uint32_t draws = 1 + rng_next(RANDOM_DRAWS);
			for (uint32_t d = 0; d < draws; d++) {
				const uint32_t ki = kinds ? kinds_draw(frame) : random_draw(frame);
				const uint32_t key[3] = { ki * 7 + 1, (ki % 5) * 0x10000, (seed % 2 == 0) ? 0 : (ki % 3) };

				if ((do_find(name, key[0], key[1], key[2]) != 0) || (check_state(name) != 0)) {
					return 1;
				}
				if ((held_find(key) == NULL) &&
				    ((random_add(name, kinds, seed, ki, key) != 0) || (check_state(name) != 0))) {
					return 1;
				}
			}
		}

		hits += g_hits;
		misses += g_misses;
		evictions += g_evictions;
		room_failures += g_failures - g_record_failures;
		record_failures += g_record_failures;
	}

	printf("     %u hits, %u misses, %u evictions, %u failures for room, %u for records\n", (unsigned)hits,
	    (unsigned)misses, (unsigned)evictions, (unsigned)room_failures, (unsigned)record_failures);
	if ((hits == 0) || (evictions == 0) || (room_failures == 0) || (record_failures == 0)) {
		return failf(name, "the workloads left a path untried: every one needs a hit, an eviction, a failure "
		    "for room and one for records");
	}
	return 0;
}

static int check_random(void) {
	return (random_run("random", false) != 0) ? 1 : ok("random");
}

/* The same with textures of two kinds, each added from its own end (#988). */
static int check_random_ends(void) {
	const char *name = "random_ends";
	memset(&g_end_paths, 0, sizeof(g_end_paths));
	if (random_run(name, true) != 0) {
		return 1;
	}
	const end_paths_t *p = &g_end_paths;
	printf("     %u placed from the low end and %u from the high one, %u of them past a kept texture; %u evicted for "
	    "their place, %u for a record\n", (unsigned)p->placed[0], (unsigned)p->placed[1], (unsigned)p->past,
	    (unsigned)p->in_the_way, (unsigned)p->for_record);
	if ((p->placed[0] == 0) || (p->placed[1] == 0) || (p->past == 0) || (p->in_the_way == 0) || (p->for_record == 0)) {
		return failf(name, "the workloads left a path of texture_cache_add_end untried");
	}
	return ok(name);
}

/* The placement before #968, as texture_cache.c 0.1.0 did it: the smallest gap that fits, the lowest of equals; the
 * oldest evictable textures evicted one by one until a gap fits; nothing evicted when that couldn't make the room.
 * Written apart from the cache, over an array of the textures held in VRAM order, for the comparison below. */
#define FIT_KEYS_MAX 6000

typedef struct fit_texture {
	uint32_t start;
	uint32_t units;
	uint32_t used_at;
	/* The use's number, counted over the run: the smallest is the oldest. */
	uint32_t use;
	bool held;
} fit_texture_t;

static fit_texture_t g_fit[FIT_KEYS_MAX];
/* The keys held, in VRAM order. */
static uint32_t g_fit_up[RECORDS_MAX];
static uint32_t g_fit_count;
static uint32_t g_fit_use;
static uint32_t g_fit_misses;
static uint32_t g_fit_evictions;
static uint32_t g_fit_failures;

static void fit_reset(void) {
	memset(g_fit, 0, sizeof(g_fit));
	g_fit_count = 0;
	g_fit_use = 0;
	g_fit_misses = 0;
	g_fit_evictions = 0;
	g_fit_failures = 0;
}

/* The best gap for units: the unit it starts at and its place among the textures. False when none fits; *reachable is
 * then the largest gap that evicting every evictable texture would leave. */
static bool fit_gap(uint32_t units, uint32_t *start, uint32_t *place, uint32_t *reachable) {
	uint32_t best = UINT32_MAX;
	uint32_t end = 0;
	uint32_t run = 0;
	*reachable = 0;
	for (uint32_t i = 0; i <= g_fit_count; i++) {
		const fit_texture_t *t = (i < g_fit_count) ? &g_fit[g_fit_up[i]] : NULL;
		const uint32_t gap = ((t != NULL) ? t->start : g_region_units) - end;
		if ((gap >= units) && (gap < best)) {
			best = gap;
			*start = end;
			*place = i;
		}
		run += gap;
		if ((t == NULL) || is_kept(t->used_at)) {
			*reachable = (run > *reachable) ? run : *reachable;
			run = 0;
		} else {
			run += t->units;
		}
		if (t != NULL) {
			end = t->start + t->units;
		}
	}
	return best != UINT32_MAX;
}

/* The oldest texture's place among the textures held, of which there is one at least. */
static uint32_t fit_oldest(void) {
	uint32_t oldest = 0;
	for (uint32_t i = 1; i < g_fit_count; i++) {
		if (g_fit[g_fit_up[i]].use < g_fit[g_fit_up[oldest]].use) {
			oldest = i;
		}
	}
	return oldest;
}

static void fit_evict(uint32_t place) {
	g_fit[g_fit_up[place]].held = false;
	g_fit_count--;
	memmove(&g_fit_up[place], &g_fit_up[place + 1], (g_fit_count - place) * sizeof(g_fit_up[0]));
	g_fit_evictions++;
}

static void fit_add(uint32_t key, uint32_t units) {
	uint32_t start = 0;
	uint32_t place = 0;
	uint32_t reachable = 0;
	bool fits = (units <= g_region_units) && fit_gap(units, &start, &place, &reachable);
	if (!fits && (reachable < units)) {
		g_fit_failures++;
		return;
	}
	if (g_fit_count == g_record_count) {
		const uint32_t oldest = fit_oldest();
		if (is_kept(g_fit[g_fit_up[oldest]].used_at)) {
			g_fit_failures++;
			return;
		}
		fit_evict(oldest);
		fits = fit_gap(units, &start, &place, &reachable);
	}
	while (!fits) {
		fit_evict(fit_oldest());
		fits = fit_gap(units, &start, &place, &reachable);
	}
	memmove(&g_fit_up[place + 1], &g_fit_up[place], (g_fit_count - place) * sizeof(g_fit_up[0]));
	g_fit_up[place] = key;
	g_fit_count++;
	g_fit[key].start = start;
	g_fit[key].units = units;
	g_fit[key].held = true;
}

/* A draw of a key of size bytes, by the cache and by the best fit: a find, and an add on a miss. */
static void compare_draw(uint32_t key, uint32_t size) {
	if (texture_cache_find(&g_cache, key + 1, 0, 0) == NULL) {
		(void)texture_cache_add(&g_cache, key + 1, 0, 0, size);
	}
	if (!g_fit[key].held) {
		g_fit_misses++;
		fit_add(key, round_up(size) / UNIT);
	}
	if (g_fit[key].held) {
		g_fit[key].used_at = g_frame;
		g_fit[key].use = g_fit_use++;
	}
}

/* What the cache may do over the best fit's evictions and failures, in percent, and the few more a workload with next
 * to none of them may differ by. The placement is a good fit, within 1/16 of the best one's gap while its own list has
 * one, so a fragmentation that costs a tenth more of either is worse in practice, not another order of the same. */
#define COMPARE_PERCENT 10
#define COMPARE_FEW 20

static int compare_count(const char *workload, const char *what, uint32_t cache, uint32_t fit) {
	if (cache > (fit + (fit * COMPARE_PERCENT / 100) + COMPARE_FEW)) {
		return failf("compare", "%s: %u %s, and a best fit makes %u: over %u%% more", workload, (unsigned)cache, what,
		    (unsigned)fit, (unsigned)COMPARE_PERCENT);
	}
	return 0;
}

static int compare_report(const char *workload, const uint32_t cache[3], const uint32_t fit[3]) {
	printf("     %-8s cache %7u misses %7u evictions %6u failures; best fit %7u %7u %6u\n", workload,
	    (unsigned)cache[0], (unsigned)cache[1], (unsigned)cache[2], (unsigned)fit[0], (unsigned)fit[1],
	    (unsigned)fit[2]);
	if (fit[1] == 0) {
		return failf("compare", "%s: the best fit evicted nothing, so the workload compares nothing", workload);
	}
	const int evictions = compare_count(workload, "evictions", cache[1], fit[1]);
	const int failures = compare_count(workload, "failures", cache[2], fit[2]);
	return ((evictions != 0) || (failures != 0)) ? 1 : 0;
}

/* The counts of the run just made, added to the workload's. */
static void compare_counts_add(uint32_t cache[3], uint32_t fit[3]) {
	texture_cache_stats_t stats;
	texture_cache_stats_get(&g_cache, &stats);
	cache[0] += stats.misses;
	cache[1] += stats.evictions;
	cache[2] += stats.failures;
	fit[0] += g_fit_misses;
	fit[1] += g_fit_evictions;
	fit[2] += g_fit_failures;
}

/* A game that streams its pictures: sizes as a sprite set's, 128 bytes to 3 KB, 1.1 KB on average, and a window of keys
 * that moves on through a world larger than the region. */
typedef struct stream_workload {
	const char *name;
	uint32_t region_bytes;
	uint32_t records;
	uint32_t kept;
	uint32_t window;
	uint32_t step;
	uint32_t draws;
	uint32_t frames;
} stream_workload_t;

static const stream_workload_t g_streams[] = {
	/* The whole texture partition of VDP1 VRAM with three frames kept, as OutRunners' sprites: about 250 textures of
	 * the last three frames, 280 KB of its 432 KB, and the older ones in what is left. */
	{ "vram", 442336, 512, 3, 320, 4, 160, 1500 },
	/* That port's store in the RAM cartridge, read ahead of what is drawn: full, and next to nothing of it kept. */
	{ "store", 1640 * 1024, 1400, 1, 300, 8, 40, 3000 },
};

/* The random workloads and two streams, each through the cache and through the best fit: the cache may not evict nor
 * fail over COMPARE_PERCENT more. Its layout and its books are checked after every frame. */
static int check_compare(void) {
	uint32_t cache[3] = { 0, 0, 0 };
	uint32_t fit[3] = { 0, 0, 0 };
	int failed = 0;

	for (uint32_t seed = 1; seed <= RANDOM_SEEDS; seed++) {
		random_workload(seed);
		fit_reset();
		for (uint32_t frame = 0; frame < RANDOM_FRAMES; frame++) {
			texture_cache_frame_next(&g_cache);
			g_frame++;
			const uint32_t draws = 1 + rng_next(RANDOM_DRAWS);
			for (uint32_t d = 0; d < draws; d++) {
				const uint32_t key = random_draw(frame);
				compare_draw(key, g_key_size[key]);
			}
			if ((check_layout("compare") != 0) || (check_books("compare") != 0)) {
				return 1;
			}
		}
		compare_counts_add(cache, fit);
	}
	failed |= compare_report("random", cache, fit);
	if (fit[2] == 0) {
		failed |= failf("compare", "random: the best fit never failed, so the failures compare nothing");
	}

	for (size_t w = 0; w < sizeof(g_streams) / sizeof(g_streams[0]); w++) {
		const stream_workload_t *s = &g_streams[w];
		static uint32_t sizes[FIT_KEYS_MAX];

		memset(cache, 0, sizeof(cache));
		memset(fit, 0, sizeof(fit));
		g_rng = (uint32_t)(w + 1) * 2654435761u;
		cache_reset(s->region_bytes, s->records, s->kept);
		fit_reset();
		for (uint32_t i = 0; i < FIT_KEYS_MAX; i++) {
			const uint32_t units = 4 + rng_next(32) + ((rng_next(2) != 0) ? rng_next(64) : 0);
			sizes[i] = units * UNIT - rng_next(UNIT);
		}
		for (uint32_t frame = 0; frame < s->frames; frame++) {
			texture_cache_frame_next(&g_cache);
			g_frame++;
			for (uint32_t d = 0; d < s->draws; d++) {
				const uint32_t key = (frame * s->step + rng_next(s->window)) % FIT_KEYS_MAX;
				compare_draw(key, sizes[key]);
			}
			if ((check_layout("compare") != 0) || (check_books("compare") != 0)) {
				return 1;
			}
		}
		compare_counts_add(cache, fit);
		failed |= compare_report(s->name, cache, fit);
	}
	return (failed != 0) ? 1 : ok("compare");
}

/* The init's rejections: a base off UNIT, a region that holds no unit, no records, too many records, kept_frames 0,
 * NULL records; and an add of 0 bytes that places nothing and counts nothing. */
static int check_init(void) {
	texture_cache_entry_t recs[1];
	texture_cache_t c;

	if (texture_cache_init(&c, (void *)(uintptr_t)(REGION_BASE + 4), 4096, recs, 1, 2) != -1) {
		return failf("init", "a base of REGION_BASE + 4 was accepted");
	}
	if (texture_cache_init(&c, (void *)(uintptr_t)(REGION_BASE + 8), 4096, recs, 1, 2) != -1) {
		return failf("init", "a base of REGION_BASE + 8 was accepted");
	}
	if (texture_cache_init(&c, (void *)(uintptr_t)REGION_BASE, UNIT - 1, recs, 1, 2) != -1) {
		return failf("init", "a region of %u bytes was accepted", (unsigned)(UNIT - 1));
	}
	if (texture_cache_init(&c, (void *)(uintptr_t)REGION_BASE, 4096, recs, 0, 2) != -1) {
		return failf("init", "0 records were accepted");
	}
	if (texture_cache_init(&c, (void *)(uintptr_t)REGION_BASE, 4096, recs, 65536, 2) != -1) {
		return failf("init", "65536 records were accepted");
	}
	if (texture_cache_init(&c, (void *)(uintptr_t)REGION_BASE, 4096, recs, 1, 0) != -1) {
		return failf("init", "kept_frames 0 was accepted");
	}
	if (texture_cache_init(&c, (void *)(uintptr_t)REGION_BASE, 4096, NULL, 1, 2) != -1) {
		return failf("init", "NULL records were accepted");
	}

	cache_reset(UNIT, 1, 2);
	texture_cache_stats_t before;
	texture_cache_stats_get(&g_cache, &before);
	if (texture_cache_add(&g_cache, 1, 2, 3, 0) != NULL) {
		return failf("init", "an add of 0 bytes returned an entry");
	}
	texture_cache_stats_t after;
	texture_cache_stats_get(&g_cache, &after);
	if ((after.hits != before.hits) || (after.misses != before.misses) ||
	    (after.evictions != before.evictions) || (after.failures != before.failures) ||
	    (after.record_failures != before.record_failures)) {
		return failf("init", "an add of 0 bytes changed the counts");
	}

	if (texture_cache_init(&c, (void *)(uintptr_t)REGION_BASE, UNIT, recs, 1, 2) != 0) {
		return failf("init", "a region of %u bytes with 1 record was rejected", (unsigned)UNIT);
	}

	return ok("init");
}

/* The test's frame and the cache's, one step. */
static void next_frame(void) {
	texture_cache_frame_next(&g_cache);
	g_frame++;
}

/* The held texture of this key's first word (the others 0), or NULL. */
static const held_t *held_of(uint32_t k0) {
	const uint32_t key[3] = { k0, 0, 0 };
	return held_find(key);
}

/* With kept_frames 2, a region of two textures: frame 1 adds A and B; frame 2 finds A, and adding C must fail, A
 * being used by frame 2 and B by frame 1; frame 3 adds C at B's place, B's last use being two frames back, and A
 * is still found. */
static int check_two_frames(void) {
	const char *name = "two_frames";
	cache_reset(2 * UNIT, 8, 2);
	next_frame();
	if ((do_add(name, 1, 0, 0, UNIT) != 0) || (do_add(name, 2, 0, 0, UNIT) != 0)) {
		return 1;
	}
	if ((held_of(1) == NULL) || (held_of(2) == NULL)) {
		return failf(name, "frame 1: A and B in an empty region of two were not both placed");
	}
	const uint32_t offset_b = held_of(2)->offset;
	next_frame();
	if (do_find(name, 1, 0, 0) != 0) {
		return 1;
	}
	if (do_add(name, 3, 0, 0, UNIT) != 0) {
		return 1;
	}
	if (held_of(3) != NULL) {
		return failf(name, "frame 2: C was placed while A (frame 2) and B (frame 1) are both kept");
	}
	next_frame();
	if (do_add(name, 3, 0, 0, UNIT) != 0) {
		return 1;
	}
	if ((held_of(3) == NULL) || (held_of(3)->offset != offset_b) || (held_of(2) != NULL)) {
		return failf(name, "frame 3: C did not take B's place %u (B's last use, frame 1, is two frames back)",
		    (unsigned)offset_b);
	}
	if ((do_find(name, 1, 0, 0) != 0) || (check_state(name) != 0)) {
		return 1;
	}
	return ok(name);
}

/* With kept_frames 2, a region of three textures: frame 1 adds A, B and C; frame 3 finds C; a texture of two units
 * must take A's and B's places joined, both evicted, the lowest first, with C where it was. */
static int check_merge(void) {
	const char *name = "merge";
	cache_reset(3 * UNIT, 8, 2);
	next_frame();
	if ((do_add(name, 10, 0, 0, UNIT) != 0) || (do_add(name, 20, 0, 0, UNIT) != 0) ||
	    (do_add(name, 30, 0, 0, UNIT) != 0)) {
		return 1;
	}
	if ((held_of(10) == NULL) || (held_of(20) == NULL) || (held_of(30) == NULL) ||
	    (held_of(10)->offset != 0) || (held_of(20)->offset != UNIT) || (held_of(30)->offset != (2 * UNIT))) {
		return failf(name, "frame 1: A, B and C not placed at 0, %u and %u", (unsigned)UNIT, (unsigned)(2 * UNIT));
	}
	next_frame();
	next_frame();
	if (do_find(name, 30, 0, 0) != 0) {
		return 1;
	}
	const uint32_t evictions_before = g_evictions;
	if (do_add(name, 40, 0, 0, 2 * UNIT) != 0) {
		return 1;
	}
	if ((held_of(40) == NULL) || (held_of(40)->offset != 0)) {
		return failf(name, "frame 3: D of two units not placed at 0, where A and B were");
	}
	if ((g_evictions - evictions_before) != 2) {
		return failf(name, "frame 3: %u evictions for D, A and B make 2", (unsigned)(g_evictions - evictions_before));
	}
	if ((do_find(name, 30, 0, 0) != 0) || (held_of(30)->offset != (2 * UNIT)) || (check_state(name) != 0)) {
		return 1;
	}
	return ok(name);
}

/* A gap one unit short, with a record free: A of one unit, a gap of SHORT_UNITS and C of one unit, all in one frame, so
 * nothing can be evicted. A texture of one unit more than the gap must fail, and one of the gap's size goes in it. The
 * two sizes share a list of gaps (32 and 33 units, TEXTURE_CACHE_GAP_LISTS), so it is the gap's own size the cache has
 * to compare, not its list. A cache that takes the short gap puts the texture over C, or past the region's end when the
 * gap is the last thing in it. */
#define SHORT_UNITS 32

static int check_short_gap(void) {
	const char *name = "short_gap";
	enum { A = 1, B, C, D, E };

	cache_reset((SHORT_UNITS + 2) * UNIT, 8, 2);
	next_frame();
	if ((do_add(name, A, 0, 0, UNIT) != 0) || (do_add(name, B, 0, 0, SHORT_UNITS * UNIT) != 0) ||
	    (do_add(name, C, 0, 0, UNIT) != 0) || (check_state(name) != 0)) {
		return 1;
	}
	if ((held_of(A) == NULL) || (held_of(B) == NULL) || (held_of(C) == NULL) || (held_of(A)->offset != 0) ||
	    (held_of(B)->offset != UNIT) || (held_of(C)->offset != ((SHORT_UNITS + 1) * UNIT))) {
		return failf(name, "A, B and C not placed at units 0, 1 and %u", (unsigned)(SHORT_UNITS + 1));
	}
	/* B taken out leaves the gap; the find that gives its record counts a hit. */
	texture_cache_entry_t *b = texture_cache_find(&g_cache, B, 0, 0);
	if (b == NULL) {
		return failf(name, "B is not found");
	}
	g_hits++;
	texture_cache_remove(&g_cache, b);
	held_remove_at((uint32_t)(held_of(B) - g_held));
	if (check_state(name) != 0) {
		return 1;
	}
	if ((do_add(name, D, 0, 0, (SHORT_UNITS + 1) * UNIT) != 0) || (check_state(name) != 0)) {
		return 1;
	}
	if ((held_of(D) != NULL) || (g_failures != 1)) {
		return failf(name, "a texture of %u units did not fail with a gap of %u", (unsigned)(SHORT_UNITS + 1),
		    (unsigned)SHORT_UNITS);
	}
	if ((do_add(name, E, 0, 0, SHORT_UNITS * UNIT) != 0) || (check_state(name) != 0)) {
		return 1;
	}
	if ((held_of(E) == NULL) || (held_of(E)->offset != UNIT)) {
		return failf(name, "a texture of the gap's %u units did not go in it", (unsigned)SHORT_UNITS);
	}

	/* The same gap at the region's end. */
	cache_reset((SHORT_UNITS + 1) * UNIT, 8, 2);
	next_frame();
	if ((do_add(name, A, 0, 0, UNIT) != 0) || (do_add(name, D, 0, 0, (SHORT_UNITS + 1) * UNIT) != 0) ||
	    (check_state(name) != 0)) {
		return 1;
	}
	if ((held_of(D) != NULL) || (g_failures != 1)) {
		return failf(name, "a texture of %u units did not fail with a gap of %u at the region's end",
		    (unsigned)(SHORT_UNITS + 1), (unsigned)SHORT_UNITS);
	}
	return ok(name);
}

/* The texture of this key must be held at this unit of the region. */
static int check_at(const char *name, const char *when, uint32_t k0, uint32_t unit) {
	const held_t *h = held_of(k0);
	if (h == NULL) {
		return failf(name, "%s: texture %u is not held", when, (unsigned)k0);
	}
	if (h->offset != (unit * UNIT)) {
		return failf(name, "%s: texture %u is at unit %u, and it goes at %u", when, (unsigned)k0,
		    (unsigned)(h->offset / UNIT), (unsigned)unit);
	}
	return 0;
}

static int check_gone(const char *name, const char *when, uint32_t k0) {
	return (held_of(k0) == NULL) ? 0 : failf(name, "%s: texture %u is still held", when, (unsigned)k0);
}

/* An add from an end that must land at this unit. */
static int end_add_at(const char *name, const char *when, uint32_t k0, uint32_t units, texture_cache_end_t end,
    uint32_t unit) {
	return ((do_add_end(name, k0, 0, 0, units * UNIT, end) != 0) || (check_at(name, when, k0, unit) != 0) ||
	    (check_state(name) != 0)) ? 1 : 0;
}

/* texture_cache_add_end by hand, with kept_frames 2, in a region of eight units:
 *
 *   unit      0  1  2  3  4  5  6  7
 *   frame 1   A  B  C  D  D  .  F  E    A, B, C and D from the low end, E and F from the high one
 *   frame 3   A  b  C  d  d  .  F  e    A, C and F found; b, d and e can go
 *             A  b  C  G  G  .  F  e    G, two units from the low end: past b's unit, which is short, over d
 *             A  b  C  G  G  .  F  H    H, one from the high end: over e, which is nearer that end than the gap
 *             A  b  C  G  G  .  F  H    I, two units: no run holds them, and nothing goes
 *             A  J  C  G  G  K  F  H    J from the low end over b, K from the high one in the gap
 *
 * Then the records: with every one taken and no texture in the way, the oldest goes for its record, also when it was
 * the texture just below the gap taken from the high end. */
static int check_ends(void) {
	const char *name = "ends";
	const char *when = "frame 1";
	const texture_cache_end_t low = TEXTURE_CACHE_END_LOW;
	const texture_cache_end_t high = TEXTURE_CACHE_END_HIGH;
	enum { A = 1, B, C, D, E, F, G, H, I, J, K, L };

	cache_reset(8 * UNIT, 16, 2);
	next_frame();
	if ((end_add_at(name, when, A, 1, low, 0) != 0) || (end_add_at(name, when, B, 1, low, 1) != 0) ||
	    (end_add_at(name, when, C, 1, low, 2) != 0) || (end_add_at(name, when, D, 2, low, 3) != 0) ||
	    (end_add_at(name, when, E, 1, high, 7) != 0) || (end_add_at(name, when, F, 1, high, 6) != 0)) {
		return 1;
	}
	next_frame();
	next_frame();
	when = "frame 3";
	if ((do_find(name, A, 0, 0) != 0) || (do_find(name, C, 0, 0) != 0) || (do_find(name, F, 0, 0) != 0)) {
		return 1;
	}
	if ((end_add_at(name, when, G, 2, low, 3) != 0) || (check_gone(name, when, D) != 0) ||
	    (check_at(name, when, B, 1) != 0) || (check_at(name, when, E, 7) != 0)) {
		return 1;
	}
	if ((end_add_at(name, when, H, 1, high, 7) != 0) || (check_gone(name, when, E) != 0) ||
	    (check_at(name, when, B, 1) != 0)) {
		return 1;
	}
	if ((do_add_end(name, I, 0, 0, 2 * UNIT, low) != 0) || (do_add_end(name, I, 0, 0, 2 * UNIT, high) != 0) ||
	    (check_gone(name, when, I) != 0) || (check_at(name, when, B, 1) != 0) || (check_state(name) != 0)) {
		return 1;
	}
	if ((end_add_at(name, when, J, 1, low, 1) != 0) || (check_gone(name, when, B) != 0) ||
	    (end_add_at(name, when, K, 1, high, 5) != 0)) {
		return 1;
	}
	if ((do_add_end(name, L, 0, 0, UNIT, high) != 0) || (check_gone(name, when, L) != 0) || (check_state(name) != 0)) {
		return 1;
	}
	if ((texture_cache_add_end(&g_cache, L, 0, 0, 0, low) != NULL) || (check_state(name) != 0)) {
		return failf(name, "an add of 0 bytes placed a texture or was counted");
	}

	/* Two records. A at the low end and B at the high one hold both: C has room, and no record while both are kept. */
	when = "two records, B the oldest";
	cache_reset(8 * UNIT, 2, 2);
	next_frame();
	if ((end_add_at(name, when, A, 1, low, 0) != 0) || (end_add_at(name, when, B, 1, high, 7) != 0) ||
	    (do_add_end(name, C, 0, 0, UNIT, low) != 0) || (check_gone(name, when, C) != 0) || (g_record_failures != 1)) {
		return (g_failed != 0) ? 1 : failf(name, "%s: C was not a failure for its record", when);
	}
	next_frame();
	next_frame();
	if ((do_find(name, A, 0, 0) != 0) || (end_add_at(name, when, C, 1, low, 1) != 0) ||
	    (check_gone(name, when, B) != 0)) {
		return 1;
	}
	when = "two records, A the oldest";
	cache_reset(8 * UNIT, 2, 2);
	next_frame();
	if ((end_add_at(name, when, A, 1, low, 0) != 0) || (end_add_at(name, when, B, 1, high, 7) != 0)) {
		return 1;
	}
	next_frame();
	next_frame();
	if ((do_find(name, B, 0, 0) != 0) || (end_add_at(name, when, C, 1, high, 6) != 0) ||
	    (check_gone(name, when, A) != 0)) {
		return 1;
	}
	return ok(name);
}

/* What texture_cache_add_end is for (#988). Four textures that last (l) and four that don't (s), added in turn, fill
 * a region of sixteen units; two frames later the four that last are drawn still, and the others' eleven units can go:
 *
 *   unit                    0  1  2  3  4  5  6  7  8  9 10 11 12 13 14 15
 *   texture_cache_add       s1 s1 s1 l1 s2 s2 s2 l2 s3 s3 l3 l3 s4 s4 s4 l4
 *   texture_cache_add_end   l1 l2 l3 l3 l4 s4 s4 s4 s3 s3 s2 s2 s2 s1 s1 s1
 *
 * A texture of six units fails in the first, whose longest run is of three. In the second it takes the six at the high
 * end, s1's and s2's, and s3, which ends where it starts, stays. Then one more that lasts, of two units, goes on from
 * l4 over s4. */
#define KINDS_EACH 4
#define KINDS_LARGE 100
#define KINDS_LASTING 200

static int kinds_fill(const char *name, bool ends) {
	static const uint32_t short_units[KINDS_EACH] = { 3, 3, 2, 3 };
	static const uint32_t long_units[KINDS_EACH] = { 1, 1, 2, 1 };

	cache_reset(16 * UNIT, 16, 2);
	next_frame();
	for (uint32_t i = 0; i < KINDS_EACH; i++) {
		const uint32_t s = 10 + i;
		const uint32_t l = 20 + i;
		const bool failed = ends ?
		    ((do_add_end(name, s, 0, 0, short_units[i] * UNIT, TEXTURE_CACHE_END_HIGH) != 0) ||
			(do_add_end(name, l, 0, 0, long_units[i] * UNIT, TEXTURE_CACHE_END_LOW) != 0)) :
		    ((do_add(name, s, 0, 0, short_units[i] * UNIT) != 0) || (do_add(name, l, 0, 0, long_units[i] * UNIT) != 0));
		if (failed || (check_state(name) != 0)) {
			return 1;
		}
		if ((held_of(s) == NULL) || (held_of(l) == NULL)) {
			return failf(name, "the textures that fill the region were not all placed");
		}
	}
	for (uint32_t frame = 0; frame < 2; frame++) {
		next_frame();
		for (uint32_t i = 0; i < KINDS_EACH; i++) {
			if (do_find(name, 20 + i, 0, 0) != 0) {
				return 1;
			}
		}
	}
	return 0;
}

static int check_kinds(void) {
	const char *name = "kinds";
	const char *when = "with texture_cache_add_end";

	if ((kinds_fill(name, false) != 0) || (do_add(name, KINDS_LARGE, 0, 0, 6 * UNIT) != 0) ||
	    (check_state(name) != 0)) {
		return 1;
	}
	if ((held_of(KINDS_LARGE) != NULL) || (g_failures != 1)) {
		return failf(name, "texture_cache_add placed the large texture: the case no longer shows what the other is for");
	}

	if (kinds_fill(name, true) != 0) {
		return 1;
	}
	const uint32_t evictions_before = g_evictions;
	if ((end_add_at(name, when, KINDS_LARGE, 6, TEXTURE_CACHE_END_HIGH, 10) != 0) ||
	    (check_gone(name, when, 10) != 0) || (check_gone(name, when, 11) != 0) ||
	    (check_at(name, when, 12, 8) != 0) || (check_at(name, when, 13, 5) != 0)) {
		return 1;
	}
	if ((g_evictions - evictions_before) != 2) {
		return failf(name, "%s: %u evictions, s1 and s2 make 2", when, (unsigned)(g_evictions - evictions_before));
	}
	if ((end_add_at(name, when, KINDS_LASTING, 2, TEXTURE_CACHE_END_LOW, 5) != 0) ||
	    (check_gone(name, when, 13) != 0) || (check_at(name, when, 12, 8) != 0)) {
		return 1;
	}
	/* The ones that last, drawn all along, where they were. */
	if ((do_find(name, 20, 0, 0) != 0) || (check_at(name, when, 20, 0) != 0) || (do_find(name, 21, 0, 0) != 0) ||
	    (check_at(name, when, 21, 1) != 0) || (do_find(name, 22, 0, 0) != 0) || (check_at(name, when, 22, 2) != 0) ||
	    (do_find(name, 23, 0, 0) != 0) || (check_at(name, when, 23, 4) != 0) || (check_state(name) != 0)) {
		return 1;
	}
	return ok(name);
}

typedef struct test {
	const char *name;
	int (*run)(void);
} test_t;

static const test_t g_tests[] = {
	{ "random", check_random },
	{ "init", check_init },
	{ "two_frames", check_two_frames },
	{ "merge", check_merge },
	{ "short_gap", check_short_gap },
	{ "compare", check_compare },
	{ "random_ends", check_random_ends },
	{ "ends", check_ends },
	{ "kinds", check_kinds },
};

// With no argument every test runs; with one, the test of that name alone.
int main(int argc, char **argv) {
	setvbuf(stdout, NULL, _IONBF, 0);
	int ran = 0;
	for (size_t i = 0; i < sizeof(g_tests) / sizeof(g_tests[0]); i++) {
		if ((argc < 2) || (strcmp(argv[1], g_tests[i].name) == 0)) {
			g_tests[i].run();
			ran++;
		}
	}
	if (ran == 0) {
		printf("FAIL no test named %s\n", argv[1]);
		return 1;
	}
	return g_failed;
}
