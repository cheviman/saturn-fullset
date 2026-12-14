/**
 *    Name:         sprite_vram_test.c
 *    Description:  Host-side test of the 2D layer's VDP1 VRAM placement (#121): characters, lookup tables
 *                  and Gouraud tables placed and freed in random order, each checked against the hardware's
 *                  rules (aligned as its command table field counts it, inside its region, over no other),
 *                  out of room saying what was asked and what is free, and loads queued for VBLANK-IN.
 *    Version:      0.1.1
 *    Created:      21-11-2026
 *    Modified:     14-12-2026 (0.1.1: vdp_dma_capacity_get, the queue's capacity, #788)
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "sprite_vram.h"
#include "vdp.h"
#include "vdp1/vram.h"
#include "sys/dma-queue.h"

// The hardware's figure, the test's own and not the layer's: CMDSRCA, CMDCOLR in colour mode 1 and CMDGRDA
// hold the VDP1 VRAM address divided by 8 (VDP1 User's Manual ST-013-R3, command table, as #119's rules.py
// reads CMDSRCA; the emulator shifts them back by 3, emu/src/vdp1/vdp1.cpp:913, 966, 968).
#define MANUAL_ALIGN		8

// VDP1 VRAM, and the regions vdp1_vram_partitions_set cuts with Janus's defaults (vdp1/vram.h:18-21,
// vdp1_vram.c): one command table reserved at 0, then 2048 tables of 0x20 bytes, the textures, 1024 Gouraud
// tables of 8 bytes and 256 lookup tables of 32 bytes, in that order.
#define VDP1_VRAM_BYTES		0x80000
#define CMDT_BYTES		0x20
#define DEFAULT_CMDT_COUNT	2048
#define DEFAULT_TEXTURE_SIZE	0x6BFE0
#define DEFAULT_GOURAUD_SIZE	(1024 * 8)
#define DEFAULT_LUT_SIZE	(256 * 32)
#define DEFAULT_TEXTURE_BASE	(CMDT_BYTES + DEFAULT_CMDT_COUNT * CMDT_BYTES)
#define DEFAULT_GOURAUD_BASE	(DEFAULT_TEXTURE_BASE + DEFAULT_TEXTURE_SIZE)
#define DEFAULT_LUT_BASE	(DEFAULT_GOURAUD_BASE + DEFAULT_GOURAUD_SIZE)

// Every placement the test holds at once is in this list: as many as the default texture region has blocks
// of the least size the hardware addresses, the most any test can hold.
#define LIVE_MAX		(DEFAULT_TEXTURE_SIZE / MANUAL_ALIGN)

// Stubs required by the link: memb-internal.c names Janus's __malloc, __free and __memalign, and memb.c's
// memb_memb_alloc calls memalign. The layer only sets pools over memory it is given (memb_memb_init, which
// takes the host's malloc and free), so the aligned ones are never called.
void *__malloc(size_t n) {
	return malloc(n);
}

void __free(void *p) {
	free(p);
}

void *__memalign(size_t align, size_t n) {
	(void)align;
	(void)n;
	return NULL;
}

void *memalign(size_t alignment, size_t size) {
	(void)alignment;
	(void)size;
	return NULL;
}

// VDP1 VRAM: 64-bit words, so its start is aligned past MANUAL_ALIGN on any host.
static uint64_t g_vram_words[VDP1_VRAM_BYTES / sizeof(uint64_t)];
#define VRAM ((unsigned char *)g_vram_words)

// What vdp1_vram_partitions_get gives the layer: Janus's defaults unless a test sets others.
static vdp1_vram_partitions_t g_partitions;

void vdp1_vram_partitions_get(vdp1_vram_partitions_t *vram_partitions) {
	*vram_partitions = g_partitions;
}

static void partitions_default(void) {
	memset(&g_partitions, 0, sizeof(g_partitions));
	g_partitions.cmdt_base = VRAM + CMDT_BYTES;
	g_partitions.cmdt_size = DEFAULT_CMDT_COUNT * CMDT_BYTES;
	g_partitions.texture_base = VRAM + DEFAULT_TEXTURE_BASE;
	g_partitions.texture_size = DEFAULT_TEXTURE_SIZE;
	g_partitions.gouraud_base = VRAM + DEFAULT_GOURAUD_BASE;
	g_partitions.gouraud_size = DEFAULT_GOURAUD_SIZE;
	g_partitions.clut_base = VRAM + DEFAULT_LUT_BASE;
	g_partitions.clut_size = DEFAULT_LUT_SIZE;
}

// Janus's DMA queue as vdp_sync.c keeps it: DMA_QUEUE_REQUESTS_MAX_COUNT requests, run at VBLANK-IN.
// A request past them is dropped by dma_queue_enqueue, and vdp_dma_enqueue doesn't say so: g_dma_dropped
// counts them, and the layer must never cause one.
typedef struct dma_request {
	void *dst;
	const void *src;
	size_t len;
} dma_request_t;

static dma_request_t g_dma_queue[DMA_QUEUE_REQUESTS_MAX_COUNT];
static uint32_t g_dma_count;
static uint32_t g_dma_dropped;

void vdp_dma_enqueue(void *dst, const void *src, size_t len) {
	if (g_dma_count == DMA_QUEUE_REQUESTS_MAX_COUNT) {
		g_dma_dropped++;
		return;
	}
	g_dma_queue[g_dma_count].dst = dst;
	g_dma_queue[g_dma_count].src = src;
	g_dma_queue[g_dma_count].len = len;
	g_dma_count++;
}

uint32_t vdp_dma_count_get(void) {
	return g_dma_count;
}

// The queue's capacity: this queue's, Janus's first one (#788).
uint32_t vdp_dma_capacity_get(void) {
	return DMA_QUEUE_REQUESTS_MAX_COUNT;
}

// VBLANK-IN: the queue's copies are made, in order, and the queue is emptied.
static void vblank_in(void) {
	for (uint32_t i = 0; i < g_dma_count; i++) {
		memcpy(g_dma_queue[i].dst, g_dma_queue[i].src, g_dma_queue[i].len);
	}
	g_dma_count = 0;
}

static void dma_reset(void) {
	g_dma_count = 0;
	g_dma_dropped = 0;
}

// Global failure flag: main returns 1 if any check set it.
static int g_failed = 0;

// Print "ok   <name>" and return 0.
static int ok(const char *name) {
	printf("ok   %s\n", name);
	return 0;
}

// Print "FAIL <name>: <formatted detail>", set g_failed and return 1.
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

// The regions of the partitions in force, as offsets in VRAM.
static uint32_t region_base(sprite_vram_kind_t kind) {
	const void *base = (kind == SPRITE_VRAM_CHAR) ? g_partitions.texture_base :
	    (kind == SPRITE_VRAM_LUT) ? g_partitions.clut_base : g_partitions.gouraud_base;
	return (uint32_t)((const unsigned char *)base - VRAM);
}

static uint32_t region_size(sprite_vram_kind_t kind) {
	return (kind == SPRITE_VRAM_CHAR) ? g_partitions.texture_size :
	    (kind == SPRITE_VRAM_LUT) ? g_partitions.clut_size : g_partitions.gouraud_size;
}

static const char *kind_name(sprite_vram_kind_t kind) {
	return (kind == SPRITE_VRAM_CHAR) ? "character" : (kind == SPRITE_VRAM_LUT) ? "lookup table" :
	    "Gouraud table";
}

// The block of each kind: the characters' is what the test passed to sprite_vram_init (g_char_block),
// the tables' one table each (sprite_vram.h). The layer's choice, used only for the test's own count of
// what is free; alignment is checked against MANUAL_ALIGN.
static uint32_t g_char_block;

static uint32_t block_of(sprite_vram_kind_t kind) {
	return (kind == SPRITE_VRAM_CHAR) ? g_char_block :
	    (kind == SPRITE_VRAM_LUT) ? SPRITE_VRAM_LUT_SIZE : SPRITE_VRAM_GOURAUD_SIZE;
}

static uint32_t round_up(uint32_t size, uint32_t block) {
	return ((size + block - 1) / block) * block;
}

// The placements the test holds: kind, offset in VRAM and the size asked (not rounded: the bytes the
// program will write there).
typedef struct live {
	sprite_vram_kind_t kind;
	uint32_t offset;
	uint32_t size;
} live_t;

static live_t g_live[LIVE_MAX];
static int g_live_count;

static int live_add(const char *name, sprite_vram_kind_t kind, uint32_t offset, uint32_t size) {
	if (g_live_count == LIVE_MAX) {
		return failf(name, "the test's list is full at %d placements", LIVE_MAX);
	}
	g_live[g_live_count].kind = kind;
	g_live[g_live_count].offset = offset;
	g_live[g_live_count].size = size;
	g_live_count++;
	return 0;
}

static void live_remove(int index) {
	g_live[index] = g_live[g_live_count - 1];
	g_live_count--;
}

// Bytes a region has free by the test's own count: its whole blocks less the blocks of what it holds.
static uint32_t expected_free(sprite_vram_kind_t kind) {
	const uint32_t block = block_of(kind);
	uint32_t used = 0;
	for (int i = 0; i < g_live_count; i++) {
		if (g_live[i].kind == kind) {
			used += round_up(g_live[i].size, block);
		}
	}
	return (region_size(kind) / block) * block - used;
}

// Checks a placement of size bytes of a kind at p against the hardware's rules and the list: aligned on
// MANUAL_ALIGN, inside its region, over none of the placements held. Returns 0 when it keeps them all;
// otherwise 1, and when report is true, a FAIL line under name.
static int check_placement(const char *name, sprite_vram_kind_t kind, const void *p, uint32_t size,
    bool report) {
	const unsigned char *at = (const unsigned char *)p;
	if ((at < VRAM) || (at >= VRAM + VDP1_VRAM_BYTES)) {
		return report ? failf(name, "%s at %p is outside VDP1 VRAM", kind_name(kind), p) : 1;
	}
	const uint32_t offset = (uint32_t)(at - VRAM);
	if ((offset % MANUAL_ALIGN) != 0) {
		return report ? failf(name, "%s at 0x%05X is not on %d bytes", kind_name(kind),
		    (unsigned)offset, MANUAL_ALIGN) : 1;
	}
	const uint32_t base = region_base(kind);
	const uint32_t end = base + region_size(kind);
	if ((offset < base) || (offset + size > end)) {
		return report ? failf(name, "%s at 0x%05X, 0x%X bytes, leaves its region 0x%05X-0x%05X",
		    kind_name(kind), (unsigned)offset, (unsigned)size, (unsigned)base, (unsigned)end) : 1;
	}
	for (int i = 0; i < g_live_count; i++) {
		const uint32_t o = g_live[i].offset;
		const uint32_t s = g_live[i].size;
		if ((offset < o + s) && (o < offset + size)) {
			return report ? failf(name, "%s at 0x%05X, 0x%X bytes, is over a %s at 0x%05X, 0x%X bytes",
			    kind_name(kind), (unsigned)offset, (unsigned)size, kind_name(g_live[i].kind),
			    (unsigned)o, (unsigned)s) : 1;
		}
	}
	return 0;
}

// Places size bytes of a kind through the layer, checks the placement and adds it to the list. Returns
// the placement, or NULL when the layer gave none or the check failed (reported under name).
static void *place(const char *name, sprite_vram_kind_t kind, uint32_t size, vram_pool_fail_t *fail) {
	void * const p = sprite_vram_alloc(kind, size, fail);
	if (p == NULL) {
		return NULL;
	}
	if (check_placement(name, kind, p, size, true) != 0) {
		return NULL;
	}
	if (live_add(name, kind, (uint32_t)((unsigned char *)p - VRAM), size) != 0) {
		return NULL;
	}
	return p;
}

// A fresh start for each test: Janus's default partitions, the characters' block given, an empty queue
// and list, VRAM cleared.
static int setup(const char *name, uint32_t char_block) {
	memset(g_vram_words, 0, sizeof(g_vram_words));
	partitions_default();
	dma_reset();
	g_live_count = 0;
	g_char_block = char_block;
	if (sprite_vram_init(char_block) != 0) {
		return failf(name, "sprite_vram_init(%u) refused Janus's default partitions", (unsigned)char_block);
	}
	return 0;
}

// The test's own random numbers (a 32-bit LCG, Numerical Recipes' constants), so a seed gives the same
// sequence on every host.
static uint32_t g_rng;

static uint32_t rng_next(uint32_t bound) {
	g_rng = g_rng * 1664525u + 1013904223u;
	return (g_rng >> 8) % bound;
}

// TESTS

// TEST check_random
static int check_random(void) {
	const char *name = "random";
	uint32_t out_of_room = 0;
	for (uint32_t seed = 1; seed <= 8; seed++) {
		if (setup(name, SPRITE_VRAM_CHAR_BLOCK_DEFAULT) != 0) {
			return 1;
		}
		g_rng = seed;
		for (uint32_t step = 0; step < 3000; step++) {
			// Four steps in ten free one of what is held, when anything is.
			if ((g_live_count > 0) && (rng_next(10) < 4)) {
				const int i = (int)rng_next((uint32_t)g_live_count);
				if (sprite_vram_free(g_live[i].kind, VRAM + g_live[i].offset) != 0) {
					return failf(name,
					    "seed %u step %u: freeing the %s at 0x%05X, 0x%X bytes, did not return 0",
					    (unsigned)seed, (unsigned)step, kind_name(g_live[i].kind),
					    (unsigned)g_live[i].offset, (unsigned)g_live[i].size);
				}
				live_remove(i);
				continue;
			}
			// The test holds no more than LIVE_MAX at once; a program would drop the placement, and so
			// does the step, rather than grow the test's own list.
			if (g_live_count == LIVE_MAX) {
				continue;
			}
			const sprite_vram_kind_t kind = (sprite_vram_kind_t)rng_next(3);
			uint32_t size;
			if (kind == SPRITE_VRAM_CHAR) {
				size = 1 + rng_next(8192);
			} else if (kind == SPRITE_VRAM_LUT) {
				size = SPRITE_VRAM_LUT_SIZE * (1 + rng_next(4));
			} else {
				size = SPRITE_VRAM_GOURAUD_SIZE * (1 + rng_next(8));
			}
			// The test's own count of the kind's free bytes before the placement, to compare with what
			// the layer says when it refuses.
			const uint32_t before = expected_free(kind);
			vram_pool_fail_t fail = { 0, 0, 0 };
			const int failed_before = g_failed;
			if (place(name, kind, size, &fail) == NULL) {
				// place() reports its own check failures: those are already a FAIL line, and the test
				// must not add a second one over the same placement.
				if (g_failed != failed_before) {
					return 1;
				}
				// Out of room: the layer must say what was asked, what is free and the longest run.
				if (fail.asked != size) {
					return failf(name,
					    "seed %u step %u: a %s of 0x%X bytes was refused, saying 0x%X was asked",
					    (unsigned)seed, (unsigned)step, kind_name(kind), (unsigned)size,
					    (unsigned)fail.asked);
				}
				if (fail.free != before) {
					return failf(name,
					    "seed %u step %u: a %s of 0x%X bytes was refused, saying 0x%X free, the test counts 0x%X",
					    (unsigned)seed, (unsigned)step, kind_name(kind), (unsigned)size,
					    (unsigned)fail.free, (unsigned)before);
				}
				if (fail.largest > fail.free) {
					return failf(name,
					    "seed %u step %u: a %s of 0x%X bytes was refused, saying the longest run 0x%X is over 0x%X free",
					    (unsigned)seed, (unsigned)step, kind_name(kind), (unsigned)size,
					    (unsigned)fail.largest, (unsigned)fail.free);
				}
				// A run long enough for the rounded size is one the placement should have taken.
				if (fail.largest >= round_up(size, block_of(kind))) {
					return failf(name,
					    "seed %u step %u: a %s of 0x%X bytes was refused, saying the longest run 0x%X holds its 0x%X rounded bytes",
					    (unsigned)seed, (unsigned)step, kind_name(kind), (unsigned)size,
					    (unsigned)fail.largest, (unsigned)round_up(size, block_of(kind)));
				}
				out_of_room++;
			}
		}
		// The seed is done: everything held goes back, so each kind's region is empty for the next check.
		while (g_live_count > 0) {
			const int i = g_live_count - 1;
			if (sprite_vram_free(g_live[i].kind, VRAM + g_live[i].offset) != 0) {
				return failf(name, "seed %u: freeing the %s left at 0x%05X, 0x%X bytes, did not return 0",
				    (unsigned)seed, kind_name(g_live[i].kind), (unsigned)g_live[i].offset,
				    (unsigned)g_live[i].size);
			}
			live_remove(i);
		}
		// An empty region must give its whole blocks, and at its start.
		for (int k = 0; k < (int)SPRITE_VRAM_KIND_COUNT; k++) {
			const sprite_vram_kind_t kind = (sprite_vram_kind_t)k;
			const uint32_t whole = (region_size(kind) / block_of(kind)) * block_of(kind);
			const int failed_before = g_failed;
			void * const p = place(name, kind, whole, NULL);
			if (p == NULL) {
				if (g_failed != failed_before) {
					return 1;
				}
				return failf(name, "seed %u: the empty %s region, 0x%X bytes, took nothing",
				    (unsigned)seed, kind_name(kind), (unsigned)whole);
			}
			const uint32_t offset = (uint32_t)((unsigned char *)p - VRAM);
			if (offset != region_base(kind)) {
				return failf(name,
				    "seed %u: the whole %s region, 0x%X bytes, was placed at 0x%05X, not its start 0x%05X",
				    (unsigned)seed, kind_name(kind), (unsigned)whole, (unsigned)offset,
				    (unsigned)region_base(kind));
			}
			if (sprite_vram_free(kind, p) != 0) {
				return failf(name, "seed %u: freeing the whole %s region at 0x%05X did not return 0",
				    (unsigned)seed, kind_name(kind), (unsigned)offset);
			}
			live_remove(g_live_count - 1);
		}
		sprite_vram_deinit();
	}
	// 8 seeds of 3000 steps: a run where no step ever found a region full has not exercised the
	// refusal path the out-of-room checks are there for.
	if (out_of_room == 0) {
		return failf(name, "no region was ever filled: none of the 24000 steps was out of room");
	}
	return ok(name);
}

// TEST check_fill_to_end
static int check_fill_to_end(void) {
	const char *name = "fill to end";
	for (int k = 0; k < (int)SPRITE_VRAM_KIND_COUNT; k++) {
		const sprite_vram_kind_t kind = (sprite_vram_kind_t)k;
		if (setup(name, SPRITE_VRAM_CHAR_BLOCK_DEFAULT) != 0) {
			return 1;
		}
		// One block at a time until the region says no: every block it has must be given, the last
		// one ending where the region's whole blocks end, and none past it.
		const uint32_t block = block_of(kind);
		const uint32_t blocks = region_size(kind) / block;
		uint32_t placed = 0;
		unsigned char *last = NULL;
		while (placed <= blocks) {
			const int failed_before = g_failed;
			unsigned char * const p = (unsigned char *)place(name, kind, block, NULL);
			if (p == NULL) {
				if (g_failed != failed_before) {
					return 1;	// place() already reported which rule the placement broke
				}
				break;
			}
			last = p;
			placed++;
		}
		if (placed != blocks) {
			return failf(name, "the %s region of %u blocks gave %u", kind_name(kind), (unsigned)blocks,
			    (unsigned)placed);
		}
		const uint32_t end = region_base(kind) + blocks * block;
		if ((uint32_t)(last - VRAM) + block != end) {
			return failf(name, "the last %s ends at 0x%05X, not at the region's 0x%05X", kind_name(kind),
			    (unsigned)((uint32_t)(last - VRAM) + block), (unsigned)end);
		}
		sprite_vram_deinit();
	}
	return ok(name);
}

// TEST check_fragmented_fail
static int check_fragmented_fail(void) {
	const char *name = "fragmented fail";
	const uint32_t block = SPRITE_VRAM_CHAR_BLOCK_DEFAULT;
	if (setup(name, block) != 0) {
		return 1;
	}
	// A texture region of 8 blocks: cut again so the layer reads the smaller partitions (init forgets
	// what was placed before, which is nothing yet).
	g_partitions.texture_size = 8 * block;
	if (sprite_vram_init(block) != 0) {
		return failf(name, "sprite_vram_init(%u) refused a texture region of %u bytes",
		    (unsigned)block, (unsigned)(8 * block));
	}
	// Fill the region: every one of its 8 blocks is held.
	unsigned char *chars[8] = { NULL };
	for (int i = 0; i < 8; i++) {
		const int failed_before = g_failed;
		chars[i] = (unsigned char *)place(name, SPRITE_VRAM_CHAR, block, NULL);
		if (chars[i] == NULL) {
			if (g_failed != failed_before) {
				return 1;	// place() already reported which rule the placement broke
			}
			return failf(name, "character %d of %u bytes was not placed, 0x%X bytes free", i,
			    (unsigned)block, (unsigned)expected_free(SPRITE_VRAM_CHAR));
		}
	}
	// Every other block freed: four blocks free, none next to another.
	for (int i = 1; i < 8; i += 2) {
		const uint32_t offset = (uint32_t)(chars[i] - VRAM);
		if (sprite_vram_free(SPRITE_VRAM_CHAR, chars[i]) != 0) {
			return failf(name, "freeing the character at 0x%05X did not return 0", (unsigned)offset);
		}
		int index = -1;
		for (int j = 0; j < g_live_count; j++) {
			if ((g_live[j].kind == SPRITE_VRAM_CHAR) && (g_live[j].offset == offset)) {
				index = j;
				break;
			}
		}
		if (index < 0) {
			return failf(name, "the character at 0x%05X is not in the list of what is held",
			    (unsigned)offset);
		}
		live_remove(index);
	}
	// Two blocks less a byte: the region has the bytes free in all, but no single run holds its two
	// rounded blocks, so the refusal must say exactly that.
	vram_pool_fail_t fail = { 0, 0, 0 };
	if (sprite_vram_alloc(SPRITE_VRAM_CHAR, 2 * block - 3, &fail) != NULL) {
		return failf(name, "a character of %u bytes was placed, over the %u free in runs of %u",
		    (unsigned)(2 * block - 3), (unsigned)(4 * block), (unsigned)block);
	}
	if (fail.asked != 2 * block - 3) {
		return failf(name, "a character of %u bytes was refused, saying %u was asked",
		    (unsigned)(2 * block - 3), (unsigned)fail.asked);
	}
	if (fail.free != 4 * block) {
		return failf(name, "a character of %u bytes was refused, saying %u free, the test counts %u",
		    (unsigned)(2 * block - 3), (unsigned)fail.free, (unsigned)(4 * block));
	}
	if (fail.largest != block) {
		return failf(name, "a character of %u bytes was refused, saying the longest run %u, the test counts %u",
		    (unsigned)(2 * block - 3), (unsigned)fail.largest, (unsigned)block);
	}
	// More than the region has free: refused for room, not for fragmentation, and it must say so.
	fail.asked = 0;
	fail.free = 0;
	fail.largest = 0;
	if (sprite_vram_alloc(SPRITE_VRAM_CHAR, 4 * block + 1, &fail) != NULL) {
		return failf(name, "a character of %u bytes was placed, over the %u free",
		    (unsigned)(4 * block + 1), (unsigned)(4 * block));
	}
	if (fail.asked != 4 * block + 1) {
		return failf(name, "a character of %u bytes was refused, saying %u was asked",
		    (unsigned)(4 * block + 1), (unsigned)fail.asked);
	}
	if (fail.free != 4 * block) {
		return failf(name, "a character of %u bytes was refused, saying %u free, the test counts %u",
		    (unsigned)(4 * block + 1), (unsigned)fail.free, (unsigned)(4 * block));
	}
	if (fail.largest != block) {
		return failf(name, "a character of %u bytes was refused, saying the longest run %u, the test counts %u",
		    (unsigned)(4 * block + 1), (unsigned)fail.largest, (unsigned)block);
	}
	// One block fits one of the free runs: fragmentation must not refuse what a run holds.
	const int failed_before = g_failed;
	if (place(name, SPRITE_VRAM_CHAR, 1, NULL) == NULL) {
		if (g_failed != failed_before) {
			return 1;	// place() already reported which rule the placement broke
		}
		return failf(name, "a character of 1 byte was not placed, 0x%X bytes free",
		    (unsigned)expected_free(SPRITE_VRAM_CHAR));
	}
	sprite_vram_deinit();
	return ok(name);
}

// TEST check_block_sizes
static int check_block_sizes(void) {
	const char *name = "block sizes";
	// The block is the layer's choice, but the hardware addresses every character on 8 bytes: the
	// smallest block must be that, and any size must land on a whole block inside the region.
	if (setup(name, SPRITE_VRAM_ALIGN) != 0) {
		return 1;
	}
	static const uint32_t sizes[] = { 1, 8, 9, 24, 100 };
	for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
		const int failed_before = g_failed;
		if (place(name, SPRITE_VRAM_CHAR, sizes[i], NULL) == NULL) {
			if (g_failed != failed_before) {
				return 1;	// place() already reported which rule the placement broke
			}
			return failf(name, "a character of %u bytes was not placed, 0x%X bytes free",
			    (unsigned)sizes[i], (unsigned)expected_free(SPRITE_VRAM_CHAR));
		}
	}
	sprite_vram_deinit();
	// A block that is not a multiple of the hardware's 8 bytes cuts nothing: 12 and 4 are not, and 0
	// is no block at all.
	g_live_count = 0;
	static const uint32_t refused[] = { 12, 4, 0 };
	for (size_t i = 0; i < sizeof(refused) / sizeof(refused[0]); i++) {
		if (sprite_vram_init(refused[i]) != -1) {
			return failf(name, "sprite_vram_init(%u) was not refused", (unsigned)refused[i]);
		}
	}
	if (sprite_vram_init(64) != 0) {
		return failf(name, "sprite_vram_init(64) was refused");
	}
	g_char_block = 64;
	const int failed_before = g_failed;
	if (place(name, SPRITE_VRAM_CHAR, 65, NULL) == NULL) {
		if (g_failed != failed_before) {
			return 1;	// place() already reported which rule the placement broke
		}
		return failf(name, "a character of 65 bytes was not placed, 0x%X bytes free",
		    (unsigned)expected_free(SPRITE_VRAM_CHAR));
	}
	sprite_vram_deinit();
	return ok(name);
}

// TEST check_bad_free
static int check_bad_free(void) {
	const char *name = "bad free";
	const uint32_t block = SPRITE_VRAM_CHAR_BLOCK_DEFAULT;
	if (setup(name, block) != 0) {
		return 1;
	}
	// place() returns NULL both when nothing was placed and when its own check failed and reported;
	// g_failed tells them apart.
	int failed_before = g_failed;
	unsigned char * const a = (unsigned char *)place(name, SPRITE_VRAM_CHAR, 4 * block, NULL);
	if (a == NULL) {
		if (g_failed != failed_before) {
			return 1;
		}
		return failf(name, "the layer placed nothing for %u bytes", (unsigned)(4 * block));
	}
	// Inside the run but not its first block: memb_free's rule, so the pool must refuse it.
	int r = sprite_vram_free(SPRITE_VRAM_CHAR, a + block);
	if (r != -1) {
		return failf(name, "free of a character at +%u bytes returned %d, not -1", (unsigned)block, r);
	}
	// Inside the run's first block, not on its start: memb_free alone would free the run (#121's review).
	r = sprite_vram_free(SPRITE_VRAM_CHAR, a + 1);
	if (r != -1) {
		return failf(name, "free of a character at +1 byte returned %d, not -1", r);
	}
	// The command table at VRAM is reserved, outside every region the layer cut.
	r = sprite_vram_free(SPRITE_VRAM_CHAR, VRAM);
	if (r != -1) {
		return failf(name, "free of the reserved command table returned %d, not -1", r);
	}
	// A character's address is not a lookup table's: the kind must match.
	r = sprite_vram_free(SPRITE_VRAM_LUT, a);
	if (r != -1) {
		return failf(name, "free of 0x%05X as a lookup table returned %d, not -1",
		    (unsigned)((uint32_t)(a - VRAM)), r);
	}
	// The refused frees left the run as it was, so the right one frees all of it.
	r = sprite_vram_free(SPRITE_VRAM_CHAR, a);
	if (r != 0) {
		return failf(name, "free of the character at 0x%05X returned %d, not 0",
		    (unsigned)((uint32_t)(a - VRAM)), r);
	}
	live_remove(0);
	// Freed, so the same request must get the same address back: none of the run was lost.
	failed_before = g_failed;
	unsigned char * const b = (unsigned char *)place(name, SPRITE_VRAM_CHAR, 4 * block, NULL);
	if (b == NULL) {
		if (g_failed != failed_before) {
			return 1;
		}
		return failf(name, "after freeing 0x%05X, %u bytes were not placed again",
		    (unsigned)((uint32_t)(a - VRAM)), (unsigned)(4 * block));
	}
	if (b != a) {
		return failf(name, "the character came back at 0x%05X, not 0x%05X",
		    (unsigned)((uint32_t)(b - VRAM)), (unsigned)((uint32_t)(a - VRAM)));
	}
	sprite_vram_deinit();
	return ok(name);
}

// TEST check_load
static int check_load(void) {
	const char *name = "load";
	if (setup(name, SPRITE_VRAM_CHAR_BLOCK_DEFAULT) != 0) {
		return 1;
	}
	// The bytes the layer will copy: static, because VBLANK-IN reads them later, not at the load.
	static unsigned char src[512];
	for (size_t i = 0; i < sizeof(src); i++) {
		src[i] = (unsigned char)((i * 7 + 1) & 0xFF);
	}
	int failed_before = g_failed;
	unsigned char * const p = (unsigned char *)place(name, SPRITE_VRAM_CHAR, 512, NULL);
	if (p == NULL) {
		if (g_failed != failed_before) {
			return 1;	// place() already reported which rule the placement broke
		}
		return failf(name, "a character of 512 bytes was not placed, 0x%X bytes free",
		    (unsigned)expected_free(SPRITE_VRAM_CHAR));
	}
	// The copy is the SCU DMA's, at VBLANK-IN: now the load may only be queued, and the destination
	// must not be written yet.
	if (!sprite_vram_load(p, src, 512)) {
		return failf(name, "loading 512 bytes into the character at 0x%05X returned false",
		    (unsigned)((uint32_t)(p - VRAM)));
	}
	if (g_dma_count != 1) {
		return failf(name, "after one load the queue holds %u requests, not 1", (unsigned)g_dma_count);
	}
	for (uint32_t i = 0; i < 512u; i++) {
		if (p[i] != 0) {
			return failf(name, "byte %u at 0x%05X is 0x%02X before VBLANK-IN, not 0",
			    (unsigned)i, (unsigned)((uint32_t)(p - VRAM) + i), (unsigned)p[i]);
		}
	}
	vblank_in();
	if (memcmp(p, src, 512) != 0) {
		return failf(name, "the 512 bytes at 0x%05X are not src after VBLANK-IN",
		    (unsigned)((uint32_t)(p - VRAM)));
	}
	if (g_dma_count != 0) {
		return failf(name, "after VBLANK-IN the queue holds %u requests, not 0", (unsigned)g_dma_count);
	}
	// The queue's room: DMA_QUEUE_REQUESTS_MAX_COUNT requests a frame, and dma_queue_enqueue drops
	// silently past them, so the layer must refuse there itself and never drop one.
	void *gouraud[DMA_QUEUE_REQUESTS_MAX_COUNT + 1];
	for (uint32_t i = 0; i < DMA_QUEUE_REQUESTS_MAX_COUNT + 1; i++) {
		failed_before = g_failed;
		gouraud[i] = place(name, SPRITE_VRAM_GOURAUD, SPRITE_VRAM_GOURAUD_SIZE, NULL);
		if (gouraud[i] == NULL) {
			if (g_failed != failed_before) {
				return 1;	// place() already reported which rule the placement broke
			}
			return failf(name, "Gouraud table %u of %u was not placed",
			    (unsigned)i, (unsigned)(DMA_QUEUE_REQUESTS_MAX_COUNT + 1));
		}
	}
	for (uint32_t i = 0; i < DMA_QUEUE_REQUESTS_MAX_COUNT; i++) {
		if (!sprite_vram_load(gouraud[i], src, SPRITE_VRAM_GOURAUD_SIZE)) {
			return failf(name,
			    "loading into Gouraud table %u of %u returned false, the queue held %u requests",
			    (unsigned)i, (unsigned)DMA_QUEUE_REQUESTS_MAX_COUNT, (unsigned)g_dma_count);
		}
	}
	if (sprite_vram_load(gouraud[DMA_QUEUE_REQUESTS_MAX_COUNT], src, SPRITE_VRAM_GOURAUD_SIZE)) {
		return failf(name, "loading into the %u-th Gouraud table returned true, the queue was full",
		    (unsigned)(DMA_QUEUE_REQUESTS_MAX_COUNT + 1));
	}
	if (g_dma_count != DMA_QUEUE_REQUESTS_MAX_COUNT) {
		return failf(name, "the full queue holds %u requests, not %u",
		    (unsigned)g_dma_count, (unsigned)DMA_QUEUE_REQUESTS_MAX_COUNT);
	}
	if (g_dma_dropped != 0) {
		return failf(name, "the refused load dropped %u requests, not 0", (unsigned)g_dma_dropped);
	}
	// VBLANK-IN runs the queued copies and empties the queue, so the same load fits again.
	vblank_in();
	if (!sprite_vram_load(gouraud[DMA_QUEUE_REQUESTS_MAX_COUNT], src, SPRITE_VRAM_GOURAUD_SIZE)) {
		return failf(name,
		    "after VBLANK-IN the load into the %u-th Gouraud table returned false, the queue held %u requests",
		    (unsigned)(DMA_QUEUE_REQUESTS_MAX_COUNT + 1), (unsigned)g_dma_count);
	}
	sprite_vram_deinit();
	return ok(name);
}

// The control: placements forced over another, off the hardware's alignment and past their region's end
// must each be caught by check_placement, or none of the checks above can be trusted.
static int check_control(void) {
	const char *name = "control: forced overlap caught";
	if (setup(name, SPRITE_VRAM_CHAR_BLOCK_DEFAULT) != 0) {
		return 1;
	}
	const uint32_t size = 4 * MANUAL_ALIGN;
	unsigned char * const a = place(name, SPRITE_VRAM_CHAR, size, NULL);
	if (a == NULL) {
		return failf(name, "the layer placed nothing");
	}
	if (check_placement(name, SPRITE_VRAM_CHAR, a + MANUAL_ALIGN, size, false) == 0) {
		return failf(name, "a character over another passed");
	}
	if (check_placement(name, SPRITE_VRAM_CHAR, a + size + MANUAL_ALIGN / 2, size, false) == 0) {
		return failf(name, "a character off %d bytes passed", MANUAL_ALIGN);
	}
	unsigned char * const end = VRAM + region_base(SPRITE_VRAM_LUT) + region_size(SPRITE_VRAM_LUT);
	if (check_placement(name, SPRITE_VRAM_LUT, end - MANUAL_ALIGN, SPRITE_VRAM_LUT_SIZE, false) == 0) {
		return failf(name, "a lookup table past its region's end passed");
	}
	sprite_vram_deinit();
	return ok(name);
}

typedef struct test {
	const char *name;
	int (*run)(void);
} test_t;

static const test_t g_tests[] = {
	{ "random", check_random },
	{ "fill_to_end", check_fill_to_end },
	{ "fragmented_fail", check_fragmented_fail },
	{ "block_sizes", check_block_sizes },
	{ "bad_free", check_bad_free },
	{ "load", check_load },
	{ "control", check_control },
};

// With no argument every test runs; with one, the test of that name alone.
int main(int argc, char **argv) {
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
