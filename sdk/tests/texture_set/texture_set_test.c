/**
 *    Name:         texture_set_test.c
 *    Description:  Host-side test of libmic3d's texture sets (#700): the memory a set writes stands for VDP1 VRAM, and
 *                  after every frame each texture drawn is read from where the list says and compared with its own
 *                  dots, or with its small version worked out here, for this frame's list and for the last one's, which
 *                  the VDP1 still draws. The loads are written at once, the worst the hardware can do to the last list.
 *                  On top of that: what is evicted and in what order, the cap a frame, which textures give their places
 *                  when the frame doesn't fit, that a scene that stays the same stops loading, and a full DMA queue.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     31-12-2026 (0.2.0: loads that wait in the DMA queue, #1264)
 *    Author:       Sebastian Toyos
 */

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mic3d/texture_set.h"
#include "texture_set_queue.h"

/* CMDSRCA's 16 bits reach 512 KB, so the region is on 512 KB for its indices to be offsets, as VDP1 VRAM is. */
#define VRAM_SIZE 0x80000u
#define TEXTURES_MAX 256
#define UNIT TEXTURE_CACHE_UNIT

static uint8_t g_memory[2 * VRAM_SIZE];
static uint8_t *g_vram;
/* 504 x 255 dots of 16 bits is the largest; none here passes 64 x 64. */
static uint8_t g_data[TEXTURES_MAX][64 * 64 * 2];

static texture_set_t g_set;
static texture_t g_list[TEXTURES_MAX];
static texture_source_t g_sources[TEXTURES_MAX];
static texture_set_entry_t g_entries[TEXTURES_MAX];
static texture_cache_entry_t g_records[TEXTURES_MAX];
static uint16_t g_sizes[TEXTURES_MAX];
static uint32_t g_bits[TEXTURES_MAX];
static uint32_t g_count;

static texture_t g_last_list[TEXTURES_MAX];
static bool g_last_needed[TEXTURES_MAX];
static uint32_t g_dots[TEXTURES_MAX];
static bool g_needed[TEXTURES_MAX];

/* The loads of the last frame, in order, and after how many the queue says it is full. */
static uint32_t g_loaded[TEXTURES_MAX];
static uint32_t g_loads;
static uint32_t g_queue;

/* With g_late, a load waits in a queue of its own until vblank(), as in Janus's (#1264). */
static bool g_late;
static uint32_t g_sent;
static uint32_t g_pending;
static struct { void *dst; const void *src; uint32_t size; } g_waiting[TEXTURES_MAX];

static int g_failed;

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

static int ok(const char *name) {
	printf("ok   %s\n", name);
	return 0;
}

/* xorshift32: the same numbers on every PC. */
static uint32_t g_random = 1;
static uint32_t rnd(uint32_t below) {
	g_random ^= g_random << 13;
	g_random ^= g_random >> 17;
	g_random ^= g_random << 5;
	return g_random % below;
}

/* The set asks for this one when its config names none. */
bool texture_set_load(void *dst, const void *src, uint32_t size) {
	if (g_loads == g_queue) {
		return false;
	}
	g_loaded[g_loads++] = (uint32_t)(((const uint8_t *)src - &g_data[0][0]) / sizeof(g_data[0]));
	if (g_late) {
		g_waiting[g_pending].dst = dst;
		g_waiting[g_pending].src = src;
		g_waiting[g_pending++].size = size;
		return true;
	}
	memcpy(dst, src, size);
	return true;
}

static void vblank(void) {
	for (uint32_t w = 0; w < g_pending; w++) {
		memcpy(g_waiting[w].dst, g_waiting[w].src, g_waiting[w].size);
	}
	g_pending = 0;
	g_sent++;
}

/* texture_set_queue.h's, over that queue; texture_need.c has the Saturn's. */
texture_set_queue_mark_t __texture_set_queue_mark(void) {
	return (texture_set_queue_mark_t){ .sent = g_sent, .count = g_pending };
}

uint32_t __texture_set_queue_ticket(texture_set_queue_mark_t mark) {
	return (g_pending > mark.count) ? ((g_sent << 1) | 1) : 0;
}

bool __texture_set_queue_sent(uint32_t ticket) {
	return ticket != ((g_sent << 1) | 1);
}

static uint32_t width_of(uint32_t t) {
	return (uint32_t)(g_sizes[t] >> 8) * 8u;
}

static uint32_t bytes_of(uint32_t t) {
	return (width_of(t) * (g_sizes[t] & 255u) * g_bits[t]) / 8u;
}

static uint32_t units_of(uint32_t t) {
	return ((bytes_of(t) + UNIT - 1u) / UNIT) * UNIT;
}

static void texture_fill(uint32_t t, uint32_t width, uint32_t height, uint32_t bits) {
	g_sizes[t] = (uint16_t)(((width / 8u) << 8) | height);
	g_bits[t] = bits;
	for (uint32_t b = 0; b < bytes_of(t); b++) {
		g_data[t][b] = (uint8_t)rnd(256);
	}
	g_sources[t].data = g_data[t];
	g_sources[t].size = bytes_of(t);
	g_list[t].size = g_sizes[t];
	g_list[t].vram_index = 0xDEAD;
}

/* A set over the region's first bytes, the small versions included. */
static int set_make(uint32_t count, uint32_t room, uint32_t upload_max, uint32_t kept) {
	const texture_set_config_t config = {
		.vram = g_vram, .vram_size = room + (count * TEXTURE_SET_SMALL_BYTES),
		.textures = g_list, .sources = g_sources, .entries = g_entries, .records = g_records,
		.count = (uint16_t)count, .kept_frames = (uint8_t)kept, .upload_max = upload_max
	};
	g_count = count;
	g_loads = 0;
	g_queue = UINT32_MAX;
	memset(g_last_needed, 0, sizeof(g_last_needed));
	memset(g_needed, 0, sizeof(g_needed));
	memset(g_vram, 0x55, VRAM_SIZE);
	return texture_set_init(&g_set, &config);
}

/* A dot of a texture's character, by the VDP1's packing: the high bits first. */
static uint32_t dot_of(const uint8_t *character, uint32_t width, uint32_t bits, uint32_t x, uint32_t y) {
	const uint32_t at = (y * width) + x;
	if (bits == 4) {
		return (at & 1u) ? (character[at / 2] & 15u) : (uint32_t)(character[at / 2] >> 4);
	}
	return (bits == 8) ? character[at] : (uint32_t)((character[2 * at] << 8) | character[(2 * at) + 1]);
}

static bool is_whole(const texture_t *drawn, uint32_t t) {
	return ((uint32_t)drawn->vram_index * 8u) >= (g_count * TEXTURE_SET_SMALL_BYTES) && drawn->size == g_sizes[t];
}

/* What a list draws for a texture is the texture, whole or small. */
static const char *drawn_wrong(const texture_t *drawn, uint32_t t) {
	const uint8_t *at = &g_vram[(uint32_t)drawn->vram_index * 8u];
	if (is_whole(drawn, t)) {
		return memcmp(at, g_data[t], bytes_of(t)) ? "another texture's dots" : NULL;
	}
	const uint32_t rows = 32u / g_bits[t];
	const uint32_t width = width_of(t), height = g_sizes[t] & 255u;
	if (drawn->size != ((1u << 8) | rows)) {
		return "neither size";
	}
	for (uint32_t y = 0; y < rows; y++) {
		for (uint32_t x = 0; x < 8; x++) {
			const uint32_t from_x = (x * width / 8u) + (width / 16u), from_y = ((2u * y + 1u) * height) / (2u * rows);
			if (dot_of(at, 8, g_bits[t], x, y) != dot_of(g_data[t], width, g_bits[t], from_x, from_y)) {
				return "a small version that isn't its own";
			}
		}
	}
	return NULL;
}

static void frame_start(void) {
	memcpy(g_last_list, g_list, sizeof(g_list));
	memcpy(g_last_needed, g_needed, sizeof(g_needed));
	memset(g_needed, 0, sizeof(g_needed));
	memset(g_dots, 0, sizeof(g_dots));
	g_loads = 0;
	texture_set_frame_begin(&g_set);
}

static void need(uint32_t t, uint32_t dots) {
	g_needed[t] = true;
	g_dots[t] += dots;
	texture_set_need(&g_set, (texture_slot_t)t, dots);
}

/* The frame's choice, and everything that must hold whatever it is. */
static int frame_end(const char *name) {
	const char *wrong;
	texture_set_frame_load(&g_set);
	const texture_set_stats_t *stats = texture_set_stats_get(&g_set);
	uint32_t needed = 0, whole = 0, bytes = 0;
	for (uint32_t t = 0; t < g_count; t++) {
		if (g_last_needed[t] && (wrong = drawn_wrong(&g_last_list[t], t)) != NULL) {
			return failf(name, "the last list's texture %u is %s", t, wrong);
		}
		if ((wrong = drawn_wrong(&g_list[t], t)) != NULL) {
			return failf(name, "texture %u is %s", t, wrong);
		}
		if (!g_needed[t] && is_whole(&g_list[t], t)) {
			return failf(name, "texture %u is whole and nothing keeps it", t);
		}
		needed += g_needed[t];
		whole += g_needed[t] && is_whole(&g_list[t], t);
	}
	for (uint32_t l = 0; l < g_loads; l++) {
		bytes += bytes_of(g_loaded[l]);
	}
	if (stats->needed != needed || stats->small != needed - whole || stats->loaded != g_loads ||
	    stats->loaded_bytes != bytes || stats->resident != whole - g_loads) {
		return failf(name, "the stats are %u needed, %u resident, %u loaded, %u small, and it is %u, %u, %u, %u",
		    stats->needed, stats->resident, stats->loaded, stats->small, needed, whole - g_loads,
		    g_loads, needed - whole);
	}
	return 0;
}

static bool whole_now(uint32_t t) {
	return is_whole(&g_list[t], t);
}

/* Every colour mode's small version, before and after a load, and a source the program places itself. */
static int test_small(void) {
	static const uint32_t bits[] = { 4, 8, 16 };
	uint32_t t = 0;
	for (uint32_t b = 0; b < 3; b++) {
		for (uint32_t w = 8; w <= 64; w *= 2) {
			texture_fill(t++, w, w, bits[b]);
			texture_fill(t++, w, 24, bits[b]);
		}
	}
	texture_fill(t, 8, 8, 16);
	g_sources[t].data = NULL;
	if (set_make(t + 1, 0x40000, 0, 0) != 0) {
		return failf("small", "init says no");
	}
	if (g_list[t].vram_index != 0xDEAD || g_list[t].size != g_sizes[t]) {
		return failf("small", "a texture the program places was written");
	}
	g_count = t;	/* the checks read the set's own ones; the small versions' place is count + 1 */
	for (uint32_t i = 0; i < t; i++) {
		const char *wrong = drawn_wrong(&g_list[i], i);
		if (wrong != NULL || is_whole(&g_list[i], i)) {
			return failf("small", "texture %u at the start: %s", i, wrong ? wrong : "whole");
		}
	}
	if (texture_set_init(&g_set, &(texture_set_config_t){ .vram = g_vram, .vram_size = 4 * UNIT, .textures = g_list,
	    .sources = g_sources, .entries = g_entries, .records = g_records, .count = 4 }) != -1) {
		return failf("small", "a region with room for the small versions alone was taken");
	}
	return ok("small");
}

static void same_size_make(uint32_t count) {
	for (uint32_t t = 0; t < count; t++) {
		texture_fill(t, 32, 32, 16);
	}
}
#define SAME_BYTES 2048u

/* The texture whose place another now has, by the place it had. */
static int test_evict(void) {
	uint32_t places[8];
	static const uint32_t dots[4] = { 100, 400, 50, 200 };
	static const uint32_t order[4] = { 2, 0, 3, 1 };	/* from the least dots up */
	same_size_make(16);
	if (set_make(16, 4 * SAME_BYTES, 0, 0) != 0) {
		return failf("evict", "init says no");
	}
	frame_start();
	for (uint32_t t = 0; t < 4; t++) {
		need(t, dots[t]);
	}
	if (frame_end("evict")) {
		return 1;
	}
	for (uint32_t t = 0; t < 4; t++) {
		places[t] = g_list[t].vram_index;
		if (!whole_now(t)) {
			return failf("evict", "texture %u isn't whole with room for it", t);
		}
	}
	/* Nothing is evicted while the last list may read it */
	frame_start();
	need(4, 1000);
	if (frame_end("evict")) {
		return 1;
	}
	if (whole_now(4)) {
		return failf("evict", "a texture of the last list was evicted");
	}
	/* One a frame, each over the least of the four, kept from then on */
	for (uint32_t n = 0; n < 4; n++) {
		frame_start();
		for (uint32_t k = 0; k <= n; k++) {
			need(4 + k, 1000);
		}
		if (frame_end("evict")) {
			return 1;
		}
		if (!whole_now(4 + n) || g_list[4 + n].vram_index != places[order[n]]) {
			return failf("evict", "eviction %u wasn't of the least covering of the oldest", n);
		}
	}
	/* Age first: 1 covers least, and was used a frame later than 0. The set wrote the list's sizes, so they are filled
	 * in again */
	same_size_make(16);
	if (set_make(16, 2 * SAME_BYTES, 0, 0) != 0) {
		return failf("evict", "init says no");
	}
	frame_start();
	need(0, 5000);
	(void)frame_end("evict");
	places[0] = g_list[0].vram_index;
	frame_start();
	need(1, 1);
	(void)frame_end("evict");
	frame_start();
	(void)frame_end("evict");
	frame_start();
	need(2, 10);
	if (frame_end("evict")) {
		return 1;
	}
	if (g_list[2].vram_index != places[0]) {
		return failf("evict", "the oldest one wasn't the first");
	}
	return ok("evict");
}

/* upload_max: the most dots first, what fits after them, and one larger than it by itself. */
static int test_cap(void) {
	same_size_make(8);
	texture_fill(7, 64, 64, 16);
	if (set_make(8, 0x40000, 5 * SAME_BYTES / 2, 0) != 0) {
		return failf("cap", "init says no");
	}
	static const uint32_t expected[3][2] = { { 3, 1 }, { 4, 0 }, { 2, 0 } };
	for (uint32_t frame = 0; frame < 4; frame++) {
		frame_start();
		need(0, 20);
		need(1, 300);
		need(2, 10);
		need(3, 4000);
		need(4, 150);
		if (frame_end("cap")) {
			return 1;
		}
		const uint32_t loads = (frame < 2) ? 2 : (frame == 2) ? 1 : 0;
		if (g_loads != loads) {
			return failf("cap", "frame %u loaded %u textures, not %u", frame, g_loads, loads);
		}
		for (uint32_t l = 0; l < loads; l++) {
			if (g_loaded[l] != expected[frame][l]) {
				return failf("cap", "frame %u's load %u is texture %u, not %u", frame, l, g_loaded[l],
				    expected[frame][l]);
			}
		}
		if (texture_set_stats_get(&g_set)->delayed != ((frame == 0) ? 3u : (frame == 1) ? 1u : 0u)) {
			return failf("cap", "frame %u's delayed count", frame);
		}
	}
	/* 8 KB over a cap of 5: alone in its frame, and the small one waits */
	frame_start();
	need(7, 9000);
	need(5, 20);
	if (frame_end("cap")) {
		return 1;
	}
	if (g_loads != 1 || g_loaded[0] != 7) {
		return failf("cap", "the one larger than the cap wasn't loaded alone");
	}
	return ok("cap");
}

/* Eight textures of one size where four fit. */
static int test_take(void) {
	uint32_t dots[8] = { 800, 700, 600, 500, 400, 300, 200, 100 };
	same_size_make(8);
	if (set_make(8, 4 * SAME_BYTES, 0, 0) != 0) {
		return failf("take", "init says no");
	}
	for (uint32_t frame = 0; frame < 20; frame++) {
		if (frame == 6) {
			dots[4] = 700;	/* 1.4 times the least of the four: no margin, so nothing moves */
		}
		if (frame == 12) {
			dots[6] = 5000;
		}
		frame_start();
		for (uint32_t t = 0; t < 8; t++) {
			need(t, dots[t]);
		}
		if (frame_end("take")) {
			return 1;
		}
		/* Frame 12 asks, 13 draws the least one small, and 14 has the new one there */
		for (uint32_t t = 0; t < 8; t++) {
			bool whole = t < 4;
			if (t == 3 && frame > 12) {
				whole = false;
			}
			if (t == 6 && frame >= 14) {
				whole = true;
			}
			if (whole_now(t) != whole) {
				return failf("take", "frame %u: texture %u is %s", frame, t, whole ? "small" : "whole");
			}
		}
		if (g_loads != ((frame == 0) ? 4u : (frame == 14) ? 1u : 0u)) {
			return failf("take", "frame %u loaded %u", frame, g_loads);
		}
	}
	return ok("take");
}

static void random_make(uint32_t count) {
	static const uint32_t bits[] = { 4, 8, 16 };
	for (uint32_t t = 0; t < count; t++) {
		texture_fill(t, 8u << rnd(4), 8u + (8u * rnd(8)), bits[rnd(3)]);
	}
}

/* Needs that don't change, of every size, over a region they don't fit: the loads stop, and then no texture drawn small
 * covers twice what the ones in a run of VRAM long enough for it do, by a search of every run. */
static int test_settle(void) {
	for (uint32_t seed = 1; seed <= 60; seed++) {
		g_random = seed * 7919u;
		const uint32_t count = 20 + rnd(60);
		random_make(count);
		uint32_t total = 0;
		uint32_t dots[TEXTURES_MAX];
		for (uint32_t t = 0; t < count; t++) {
			total += units_of(t);
			dots[t] = 1 + rnd(1u << (2 + rnd(16)));
		}
		uint32_t room = ((total / UNIT) * (30 + rnd(60)) / 100) * UNIT;
		if (set_make(count, room, 0, 1 + rnd(3)) != 0) {
			return failf("settle", "init says no");
		}
		for (uint32_t frame = 0; frame < 400; frame++) {
			frame_start();
			for (uint32_t t = 0; t < count; t++) {
				need(t, dots[t]);
			}
			if (frame_end("settle")) {
				return 1;
			}
			if (frame >= 300 && g_loads != 0) {
				return failf("settle", "seed %u still loads %u in frame %u", seed, g_loads, frame);
			}
		}
		const uint32_t start = count * TEXTURE_SET_SMALL_BYTES;
		for (uint32_t t = 0; t < count; t++) {
			if (whole_now(t)) {
				continue;
			}
			for (uint32_t at = start; at + units_of(t) <= start + room; at += UNIT) {
				uint32_t cost = 0;
				for (uint32_t o = 0; o < count; o++) {
					const uint32_t place = (uint32_t)g_list[o].vram_index * 8u;
					if (whole_now(o) && place < at + units_of(t) && place + units_of(o) > at) {
						cost += dots[o];
					}
				}
				if (2 * cost < dots[t]) {
					return failf("settle", "seed %u: texture %u, %u dots, is small where %u dots are", seed, t,
					    dots[t], cost);
				}
			}
		}
	}
	return ok("settle");
}

/* Needs that come and go, a full queue now and then, and every frame's lists read back. */
static int test_random(void) {
	uint32_t whole = 0, small = 0;
	for (uint32_t seed = 1; seed <= 40; seed++) {
		g_random = seed * 104729u;
		const uint32_t count = 30 + rnd(120);
		random_make(count);
		if (set_make(count, 0x2000 + (rnd(0x1000) * UNIT), (rnd(2) == 0) ? 0 : 1 + rnd(20000), 2 + rnd(2)) != 0) {
			return failf("random", "init says no");
		}
		uint32_t first = 0;
		for (uint32_t frame = 0; frame < 300; frame++) {
			g_queue = (rnd(8) == 0) ? rnd(4) : UINT32_MAX;
			first += rnd(3);
			const uint32_t seen = 1 + rnd(count);
			frame_start();
			for (uint32_t n = 0; n < seen; n++) {
				need((first + rnd(1 + (count / 2))) % count, rnd(1u << rnd(20)));
			}
			if (frame_end("random")) {
				return 1;
			}
			const uint32_t max = g_set.upload_max;
			const texture_set_stats_t *stats = texture_set_stats_get(&g_set);
			if (stats->loaded_bytes > max && stats->loaded != 1) {
				return failf("random", "%u bytes loaded over a cap of %u", stats->loaded_bytes, max);
			}
			whole += stats->resident + stats->loaded;
			small += stats->small;
		}
	}
	/* The workloads must have had both, or they tell nothing */
	if (whole < 1000 || small < 1000) {
		return failf("random", "%u whole and %u small: the workload is no test", whole, small);
	}
	return ok("random");
}

/* Loads that wait in the queue (#1264): drawn small until they have been sent, and whole from then on. */
static int test_queued(void) {
	same_size_make(4);
	if (set_make(4, 4 * SAME_BYTES, 0, 0) != 0) {
		return failf("queued", "init says no");
	}
	g_late = true;
	/* Two frames before the VBLANK-IN and two after it */
	for (uint32_t frame = 0; frame < 4; frame++) {
		if (frame == 2) {
			vblank();
		}
		frame_start();
		need(0, 4000);
		need(1, 3000);
		texture_set_frame_load(&g_set);
		for (uint32_t t = 0; t < 2; t++) {
			const char * const wrong = drawn_wrong(&g_list[t], t);
			if (wrong != NULL) {
				return failf("queued", "frame %u: texture %u is %s", frame, t, wrong);
			}
			if (whole_now(t) != (frame >= 2)) {
				return failf("queued", "frame %u: texture %u is %s", frame, t, whole_now(t) ? "whole" : "small");
			}
		}
		const texture_set_stats_t * const stats = texture_set_stats_get(&g_set);
		if (stats->loaded != ((frame == 0) ? 2u : 0u) || stats->resident != ((frame >= 2) ? 2u : 0u) ||
		    stats->small != ((frame >= 2) ? 0u : 2u)) {
			return failf("queued", "frame %u: %u loaded, %u resident, %u small", frame, stats->loaded,
			    stats->resident, stats->small);
		}
	}
	g_late = false;
	return ok("queued");
}

int main(int argc, char **argv) {
	static const struct {
		const char *name;
		int (*run)(void);
	} tests[] = {
		{ "small", test_small }, { "evict", test_evict }, { "cap", test_cap }, { "take", test_take },
		{ "settle", test_settle }, { "random", test_random }, { "queued", test_queued }
	};
	const uintptr_t at = (uintptr_t)g_memory;
	g_vram = &g_memory[(VRAM_SIZE - (at % VRAM_SIZE)) % VRAM_SIZE];
	for (size_t t = 0; t < sizeof(tests) / sizeof(tests[0]); t++) {
		if (argc < 2 || strcmp(argv[1], tests[t].name) == 0) {
			g_random = 1;
			(void)tests[t].run();
		}
	}
	return g_failed;
}
