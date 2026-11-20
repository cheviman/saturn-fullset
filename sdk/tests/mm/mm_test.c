/**
 *    Name:         mm_test.c
 *    Description:  Host-side tests for Janus's arena and memb allocators: checks that every block lies inside
 *                  its buffer, is 16-byte aligned (arena), and no two live blocks overlap.
 *    Version:      0.1.0
 *    Created:      19-11-2026
 *    Modified:     19-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdbool.h>

#include "arena.h"
#include "memb.h"
#include "memb-internal.h"

// The arena: blocks start on 16-byte boundaries (arena.c's alignment, uint32_pow2_round(x, 4) before
// #75), so 16-byte blocks fill a 256-byte arena in exactly 16 and a 100-byte one in 6.
#define ARENA_ALIGN		16
#define ARENA_SIZE		256
#define ARENA_ODD_SIZE		100
#define ARENA_BLOCK		16
// Every "alloc until NULL" loop stops here, so a broken allocator that never says it is full can't
// hang the test.
#define ALLOC_CAP		64
// The memb pool: 8 blocks of 16 bytes, small enough to set every pattern of free and used blocks by hand.
#define MEMB_BLOCK_SIZE		16
#define MEMB_BLOCK_COUNT	8

// Stubs required by the link: memb.c calls memalign and the __memb_memb_request_* pair.
// The test never exercises dynamic or set pools, so returning NULL / -1 is correct.
void *memalign(size_t alignment, size_t size) {
	(void)alignment;
	(void)size;
	return NULL;
}

int __memb_memb_request_init(memb_t *memb, void *pool, const memb_request_t *request) {
	(void)memb;
	(void)pool;
	(void)request;
	return -1;
}

int __memb_memb_request_alloc(memb_t *memb, const memb_request_t *request) {
	(void)memb;
	(void)request;
	return -1;
}

// Global failure flag: main returns 1 if any check set it.
static int g_failed = 0;

// Print "ok   <name>" and return 0.
static int ok(const char *name) {
	printf("ok   %s\n", name);
	return 0;
}

// Print "FAIL <name>: <formatted detail>", set g_failed and return 1.
// The format attribute lets the compiler check the format string against the arguments.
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

// Compute a 32-bit offset from base. The unfixed arena.c rounds pointers in uint32_t
// and truncates them on a 64-bit host; the Saturn's addresses are 32-bit.
static uint32_t off_of(const void *base, const void *p) {
	return (uint32_t)(uintptr_t)p - (uint32_t)(uintptr_t)base;
}

// Check that a block at offset off with size n is inside a buffer of B bytes.
// Returns 0 if in bounds, 1 if not.
static int arena_in_bounds(uint32_t off, uint32_t n, uint32_t B) {
	// off <= B and n <= B - off avoids wraparound for huge off.
	if (off > B) return 1;
	if (n > B - off) return 1;
	return 0;
}

// Check that two blocks [a, a+n) and [b, b+m) do not overlap.
// Returns 0 if disjoint, 1 if they overlap.
static int arena_overlap(uint32_t a, uint32_t n, uint32_t b, uint32_t m) {
	return (a < b + m) && (b < a + n);
}

// Arena buffer: ARENA_SIZE + ARENA_ALIGN bytes so we can align the base to 16.
static unsigned char arena_buf[ARENA_SIZE + ARENA_ALIGN];

// Get the 16-aligned base address of arena_buf.
static unsigned char *arena_base(void) {
	uintptr_t addr = (uintptr_t)arena_buf;
	return arena_buf + ((ARENA_ALIGN - (addr & (ARENA_ALIGN - 1))) & (ARENA_ALIGN - 1));
}

// Validate a block allocated by the arena.
// Checks for NULL, bounds, alignment, and overlap with previous blocks.
// Returns 0 on success (writing the offset to *off_out), or 1 on failure.
static int arena_check_block(const char *name, const unsigned char *base, const void *p, uint32_t size, uint32_t buffer_size, const uint32_t *offsets, const uint32_t *sizes, int count, uint32_t *off_out) {
	if (p == NULL) {
		return failf(name, "alloc returned NULL");
	}
	uint32_t off = off_of(base, p);
	if (arena_in_bounds(off, size, buffer_size)) {
		return failf(name, "block at offset %u size %u out of bounds", off, size);
	}
	if (off % ARENA_ALIGN != 0) {
		return failf(name, "block at offset %u not %d-aligned", off, ARENA_ALIGN);
	}
	for (int i = 0; i < count; i++) {
		if (arena_overlap(off, size, offsets[i], sizes[i])) {
			return failf(name, "block at offset %u (size %u) overlaps block at offset %u (size %u)", off, size, offsets[i], sizes[i]);
		}
	}
	*off_out = off;
	return 0;
}

// --- Arena checks ---

static int check_arena_single(void) {
	arena_t arena;
	unsigned char *base = arena_base();
	arena_init(&arena, base, ARENA_SIZE);

	uint32_t offsets[1] = {0};
	uint32_t sizes[1] = {0};
	int count = 0;
	uint32_t off = 0;

	void *p = arena_alloc(&arena, ARENA_BLOCK);
	if (arena_check_block("arena-single", base, p, ARENA_BLOCK, ARENA_SIZE, offsets, sizes, count, &off)) {
		return 1;
	}
	offsets[count] = off;
	sizes[count] = ARENA_BLOCK;
	count++;

	return ok("arena-single");
}

static int check_arena_small_aligned(void) {
	arena_t arena;
	unsigned char *base = arena_base();
	arena_init(&arena, base, ARENA_SIZE);

	uint32_t offsets[2] = {0};
	uint32_t sizes[2] = {0};
	int count = 0;
	uint32_t off = 0;

	void *p1 = arena_alloc(&arena, 1);
	if (arena_check_block("arena-small-aligned", base, p1, 1, ARENA_SIZE, offsets, sizes, count, &off)) {
		return 1;
	}
	offsets[count] = off;
	sizes[count] = 1;
	count++;

	void *p2 = arena_alloc(&arena, 1);
	if (arena_check_block("arena-small-aligned", base, p2, 1, ARENA_SIZE, offsets, sizes, count, &off)) {
		return 1;
	}
	offsets[count] = off;
	sizes[count] = 1;
	count++;

	return ok("arena-small-aligned");
}

static int check_arena_no_overlap(void) {
	arena_t arena;
	unsigned char *base = arena_base();
	arena_init(&arena, base, ARENA_SIZE);

	uint32_t offsets[2] = {0};
	uint32_t sizes[2] = {0};
	int count = 0;
	uint32_t off = 0;

	void *a = arena_alloc(&arena, 64);
	if (arena_check_block("arena-no-overlap", base, a, 64, ARENA_SIZE, offsets, sizes, count, &off)) {
		return 1;
	}
	offsets[count] = off;
	sizes[count] = ALLOC_CAP;
	count++;

	void *b = arena_alloc(&arena, ARENA_BLOCK);
	if (arena_check_block("arena-no-overlap", base, b, ARENA_BLOCK, ARENA_SIZE, offsets, sizes, count, &off)) {
		return 1;
	}
	offsets[count] = off;
	sizes[count] = ARENA_BLOCK;
	count++;

	return ok("arena-no-overlap");
}

static int check_arena_fill(void) {
	arena_t arena;
	unsigned char *base = arena_base();
	arena_init(&arena, base, ARENA_SIZE);

	uint32_t offsets[1] = {0};
	uint32_t sizes[1] = {0};
	int count = 0;
	uint32_t off = 0;

	void *p = arena_alloc(&arena, ARENA_SIZE);
	if (arena_check_block("arena-fill", base, p, ARENA_SIZE, ARENA_SIZE, offsets, sizes, count, &off)) {
		return 1;
	}
	if (off != 0) {
		return failf("arena-fill", "block at offset %u, expected 0", off);
	}
	return ok("arena-fill");
}

static int check_arena_bounds(void) {
	arena_t arena;
	unsigned char *base = arena_base();
	arena_init(&arena, base, ARENA_SIZE);

	uint32_t offsets[ALLOC_CAP] = {0};
	uint32_t sizes[ALLOC_CAP] = {0};
	int count = 0;

	for (int i = 0; i < ALLOC_CAP; i++) {
		void *p = arena_alloc(&arena, ARENA_BLOCK);
		// NULL is how the arena says it is full: the end of the loop, not a bad block.
		if (p == NULL) break;
		uint32_t off = 0;
		if (arena_check_block("arena-bounds", base, p, ARENA_BLOCK, ARENA_SIZE, offsets, sizes, count, &off)) {
			return 1;
		}
		offsets[count] = off;
		sizes[count] = ARENA_BLOCK;
		count++;
	}

	if (count != ARENA_SIZE / ARENA_BLOCK) {
		return failf("arena-bounds", "expected %d blocks, got %d", ARENA_SIZE / ARENA_BLOCK, count);
	}
	return ok("arena-bounds");
}

static int check_arena_unaligned_size(void) {
	arena_t arena;
	unsigned char *base = arena_base();
	arena_init(&arena, base, ARENA_ODD_SIZE);

	uint32_t offsets[ALLOC_CAP] = {0};
	uint32_t sizes[ALLOC_CAP] = {0};
	int count = 0;

	for (int i = 0; i < ALLOC_CAP; i++) {
		void *p = arena_alloc(&arena, ARENA_BLOCK);
		// NULL is how the arena says it is full: the end of the loop, not a bad block.
		if (p == NULL) break;
		uint32_t off = 0;
		if (arena_check_block("arena-unaligned-size", base, p, ARENA_BLOCK, ARENA_ODD_SIZE, offsets, sizes, count, &off)) {
			return 1;
		}
		offsets[count] = off;
		sizes[count] = ARENA_BLOCK;
		count++;
	}

	if (count != ARENA_ODD_SIZE / ARENA_BLOCK) {
		return failf("arena-unaligned-size", "expected %d blocks, got %d", ARENA_ODD_SIZE / ARENA_BLOCK, count);
	}
	return ok("arena-unaligned-size");
}

static int check_arena_reset(void) {
	arena_t arena;
	unsigned char *base = arena_base();
	arena_init(&arena, base, ARENA_SIZE);

	for (int i = 0; i < ALLOC_CAP; i++) {
		void *p = arena_alloc(&arena, ARENA_BLOCK);
		if (p == NULL) break;
	}

	arena_reset(&arena);

	uint32_t offsets[1] = {0};
	uint32_t sizes[1] = {0};
	int count = 0;
	uint32_t off = 0;

	void *p = arena_alloc(&arena, ARENA_SIZE);
	if (arena_check_block("arena-reset", base, p, ARENA_SIZE, ARENA_SIZE, offsets, sizes, count, &off)) {
		return 1;
	}
	if (off != 0) {
		return failf("arena-reset", "block at offset %u after reset, expected 0", off);
	}
	return ok("arena-reset");
}

// --- Memb checks ---

static memb_ref_t memb_refs[MEMB_BLOCK_COUNT];
static unsigned char memb_pool[MEMB_BLOCK_SIZE * MEMB_BLOCK_COUNT];

// Build a fresh memb_t for the static pool.
static void memb_setup(memb_t *memb) {
	memb->type = MEMB_TYPE_STATIC;
	memb->size = MEMB_BLOCK_SIZE;
	memb->count = MEMB_BLOCK_COUNT;
	memb->refs = memb_refs;
	memb->next_index = 0;
	memb->alloc_count = 0;
	memb->pool = memb_pool;
	memb->free = NULL;
	memb_init(memb);
}

// Validate a pointer returned by a memb allocation.
// Checks for NULL, pool bounds, alignment, and index range.
// Returns 0 on success (writing the block index to *index_out), or 1 on failure.
static int memb_validate_ptr(const char *name, const void *p, int *index_out) {
	if (p == NULL) {
		return failf(name, "allocation returned NULL");
	}
	uintptr_t p_addr = (uintptr_t)p;
	uintptr_t pool_start = (uintptr_t)memb_pool;
	uintptr_t pool_end = (uintptr_t)(memb_pool + sizeof memb_pool);

	if (p_addr < pool_start || p_addr >= pool_end) {
		return failf(name, "pointer outside pool bounds");
	}

	uintptr_t diff = p_addr - pool_start;
	if (diff % MEMB_BLOCK_SIZE != 0) {
		return failf(name, "pointer not aligned to block boundary");
	}

	int idx = (int)(diff / MEMB_BLOCK_SIZE);
	*index_out = idx;
	return 0;
}

// Take a block (or contiguous run) from the pool model.
// Checks the pointer, marks the blocks as used in the model, and returns 0 on success.
static int memb_take(const char *name, bool *used, const void *p, int blocks, int *index_out) {
	int idx = 0;
	if (memb_validate_ptr(name, p, &idx)) {
		return 1;
	}

	if (idx + blocks > MEMB_BLOCK_COUNT) {
		return failf(name, "blocks %d-%d exceed pool capacity", idx, idx + blocks - 1);
	}

	for (int i = 0; i < blocks; i++) {
		if (used[idx + i]) {
			return failf(name, "block %d already in use", idx + i);
		}
	}

	for (int i = 0; i < blocks; i++) {
		used[idx + i] = true;
	}

	*index_out = idx;
	return 0;
}

// Give a single block back to the pool and the model.
static void memb_give(memb_t *memb, bool *used, int index) {
	memb_free(memb, (void *)(memb_pool + MEMB_BLOCK_SIZE * index));
	used[index] = false;
}

static int check_memb_single(void) {
	memb_t memb;
	memb_setup(&memb);
	bool used[MEMB_BLOCK_COUNT] = {false};

	void *p = memb_alloc(&memb);
	int idx = 0;
	if (memb_take("memb-single", used, p, 1, &idx)) {
		return 1;
	}
	if (idx != 0) {
		return failf("memb-single", "expected block 0, got block %d", idx);
	}
	return ok("memb-single");
}

static int check_memb_contiguous_fresh(void) {
	memb_t memb;
	memb_setup(&memb);
	bool used[MEMB_BLOCK_COUNT] = {false};

	void *p = memb_contiguous_alloc(&memb, 3);
	int idx = 0;
	if (memb_take("memb-contiguous-fresh", used, p, 3, &idx)) {
		return 1;
	}
	if (idx != 0) {
		return failf("memb-contiguous-fresh", "expected blocks 0-2, got starting at block %d", idx);
	}
	return ok("memb-contiguous-fresh");
}

static int check_memb_no_run(void) {
	memb_t memb;
	memb_setup(&memb);
	bool used[MEMB_BLOCK_COUNT] = {false};

	for (int i = 0; i < MEMB_BLOCK_COUNT; i++) {
		void *p = memb_alloc(&memb);
		int idx = 0;
		if (memb_take("memb-no-run", used, p, 1, &idx)) {
			return 1;
		}
	}

	memb_give(&memb, used, 1);
	memb_give(&memb, used, 3);
	memb_give(&memb, used, 5);

	void *p = memb_contiguous_alloc(&memb, 2);
	if (p != NULL) {
		return failf("memb-no-run", "memb_contiguous_alloc(2) returned non-NULL but no run of 2 free blocks exists");
	}
	return ok("memb-no-run");
}

static int check_memb_free_contiguous(void) {
	memb_t memb;
	memb_setup(&memb);
	bool used[MEMB_BLOCK_COUNT] = {false};

	void *p = memb_contiguous_alloc(&memb, 3);
	int idx = 0;
	if (memb_take("memb-free-contiguous", used, p, 3, &idx)) {
		return 1;
	}

	// memb_free on the head of a run releases the whole run: it reads the run's length from the
	// head's ref.
	memb_free(&memb, p);
	for (int i = 0; i < 3; i++) {
		used[idx + i] = false;
	}

	void *q = memb_contiguous_alloc(&memb, MEMB_BLOCK_COUNT);
	int qidx = 0;
	if (memb_take("memb-free-contiguous", used, q, MEMB_BLOCK_COUNT, &qidx)) {
		return 1;
	}
	if (qidx != 0) {
		return failf("memb-free-contiguous", "expected blocks 0-7, got starting at block %d", qidx);
	}
	return ok("memb-free-contiguous");
}

static int check_memb_skip_used(void) {
	memb_t memb;
	memb_setup(&memb);
	bool used[MEMB_BLOCK_COUNT] = {false};

	for (int i = 0; i < 3; i++) {
		void *p = memb_alloc(&memb);
		int idx = 0;
		if (memb_take("memb-skip-used", used, p, 1, &idx)) {
			return 1;
		}
	}

	memb_give(&memb, used, 1);

	void *p = memb_contiguous_alloc(&memb, 2);
	int idx = 0;
	if (memb_take("memb-skip-used", used, p, 2, &idx)) {
		return 1;
	}
	return ok("memb-skip-used");
}

static int check_memb_run_before_next(void) {
	memb_t memb;
	memb_setup(&memb);
	bool used[MEMB_BLOCK_COUNT] = {false};

	for (int i = 0; i < MEMB_BLOCK_COUNT; i++) {
		void *p = memb_alloc(&memb);
		int idx = 0;
		if (memb_take("memb-run-before-next", used, p, 1, &idx)) {
			return 1;
		}
	}

	memb_give(&memb, used, 1);
	memb_give(&memb, used, 2);
	memb_give(&memb, used, 5);

	void *p = memb_contiguous_alloc(&memb, 2);
	int idx = 0;
	if (memb_take("memb-run-before-next", used, p, 2, &idx)) {
		return 1;
	}
	if (idx != 1) {
		return failf("memb-run-before-next", "expected blocks 1-2, got starting at block %d", idx);
	}
	return ok("memb-run-before-next");
}

// --- memb_free inside a run (#87) ---

#define MEMB_GUARD_COUNT	4
#define MEMB_GUARD		0x5A5A

static memb_ref_t memb_refs_guarded[MEMB_BLOCK_COUNT + MEMB_GUARD_COUNT];

// refs[] lives in a bigger array, so memb.c writing past its MEMB_BLOCK_COUNT entries lands on the
// guards instead of on other memory.
static void memb_setup_guarded(memb_t *memb) {
	memb->type = MEMB_TYPE_STATIC;
	memb->size = MEMB_BLOCK_SIZE;
	memb->count = MEMB_BLOCK_COUNT;
	memb->refs = memb_refs_guarded;
	memb->next_index = 0;
	memb->alloc_count = 0;
	memb->pool = memb_pool;
	memb->free = NULL;
	memb_init(memb);
	for (int i = 0; i < MEMB_GUARD_COUNT; i++) {
		memb_refs_guarded[MEMB_BLOCK_COUNT + i].count = MEMB_GUARD;
	}
}

static int memb_guards_intact(const char *name) {
	for (int i = 0; i < MEMB_GUARD_COUNT; i++) {
		if (memb_refs_guarded[MEMB_BLOCK_COUNT + i].count != MEMB_GUARD) {
			return failf(name, "refs[%d] past the pool was written (0x%04X)", MEMB_BLOCK_COUNT + i, (unsigned)memb_refs_guarded[MEMB_BLOCK_COUNT + i].count);
		}
	}
	return 0;
}

static int memb_expect_count(const char *name, const memb_t *memb, uint32_t expected) {
	if (memb_allocated_count_get(memb) != expected) {
		return failf(name, "memb_allocated_count_get is %u, expected %u", memb_allocated_count_get(memb), expected);
	}
	return 0;
}

static int check_memb_free_head(void) {
	memb_t memb;
	memb_setup_guarded(&memb);
	bool used[MEMB_BLOCK_COUNT] = {false};

	void *p = memb_contiguous_alloc(&memb, 3);
	int idx = 0;
	if (memb_take("memb-free-head", used, p, 3, &idx)) {
		return 1;
	}
	if (idx != 0) {
		return failf("memb-free-head", "expected run at blocks 0-2, got starting at block %d", idx);
	}

	void *q = memb_alloc(&memb);
	int qidx = 0;
	if (memb_take("memb-free-head", used, q, 1, &qidx)) {
		return 1;
	}
	if (qidx != 3) {
		return failf("memb-free-head", "expected block 3, got block %d", qidx);
	}

	int rc = memb_free(&memb, p);
	if (rc != 0) {
		return failf("memb-free-head", "memb_free on run head returned %d, expected 0", rc);
	}
	for (int i = 0; i < 3; i++) {
		used[i] = false;
	}
	if (memb_expect_count("memb-free-head", &memb, 1)) {
		return 1;
	}
	if (memb_guards_intact("memb-free-head")) {
		return 1;
	}

	void *r = memb_contiguous_alloc(&memb, 3);
	int ridx = 0;
	if (memb_take("memb-free-head", used, r, 3, &ridx)) {
		return 1;
	}
	if (ridx != 0) {
		return failf("memb-free-head", "expected freed run at blocks 0-2, got starting at block %d", ridx);
	}
	return ok("memb-free-head");
}

static int check_memb_free_inside_run(void) {
	memb_t memb;
	memb_setup_guarded(&memb);
	bool used[MEMB_BLOCK_COUNT] = {false};

	void *p = memb_contiguous_alloc(&memb, 3);
	int idx = 0;
	if (memb_take("memb-free-inside-run", used, p, 3, &idx)) {
		return 1;
	}
	if (idx != 0) {
		return failf("memb-free-inside-run", "expected run at blocks 0-2, got starting at block %d", idx);
	}

	void *q = memb_alloc(&memb);
	int qidx = 0;
	if (memb_take("memb-free-inside-run", used, q, 1, &qidx)) {
		return 1;
	}
	if (qidx != 3) {
		return failf("memb-free-inside-run", "expected block 3, got block %d", qidx);
	}

	int rc = memb_free(&memb, (void *)(memb_pool + MEMB_BLOCK_SIZE * 1));
	if (rc != -1) {
		return failf("memb-free-inside-run", "memb_free on block 1, inside the run 0-2, returned %d, expected -1", rc);
	}
	if (memb_expect_count("memb-free-inside-run", &memb, 4)) {
		return 1;
	}
	if (memb_guards_intact("memb-free-inside-run")) {
		return 1;
	}

	int count = 0;
	for (int i = 0; i < MEMB_BLOCK_COUNT; i++) {
		void *ptr = memb_alloc(&memb);
		if (ptr == NULL) break;
		int tidx = 0;
		if (memb_take("memb-free-inside-run", used, ptr, 1, &tidx)) {
			return 1;
		}
		count++;
	}
	if (count != 4) {
		return failf("memb-free-inside-run", "expected 4 free blocks, got %d", count);
	}
	return ok("memb-free-inside-run");
}

static int check_memb_free_run_end(void) {
	memb_t memb;
	memb_setup_guarded(&memb);
	bool used[MEMB_BLOCK_COUNT] = {false};

	for (int i = 0; i < 5; i++) {
		void *ptr = memb_alloc(&memb);
		int idx = 0;
		if (memb_take("memb-free-run-end", used, ptr, 1, &idx)) {
			return 1;
		}
	}

	void *p = memb_contiguous_alloc(&memb, 3);
	int idx = 0;
	if (memb_take("memb-free-run-end", used, p, 3, &idx)) {
		return 1;
	}
	if (idx != 5) {
		return failf("memb-free-run-end", "expected run at blocks 5-7, got starting at block %d", idx);
	}

	int rc = memb_free(&memb, (void *)(memb_pool + MEMB_BLOCK_SIZE * 7));
	if (rc != -1) {
		return failf("memb-free-run-end", "memb_free on block 7, inside the run 5-7, returned %d, expected -1", rc);
	}
	if (memb_expect_count("memb-free-run-end", &memb, 8)) {
		return 1;
	}
	if (memb_guards_intact("memb-free-run-end")) {
		return 1;
	}
	return ok("memb-free-run-end");
}

static int check_memb_free_adjacent_runs(void) {
	memb_t memb;
	memb_setup_guarded(&memb);
	bool used[MEMB_BLOCK_COUNT] = {false};

	void *p1 = memb_contiguous_alloc(&memb, 2);
	int idx1 = 0;
	if (memb_take("memb-free-adjacent-runs", used, p1, 2, &idx1)) {
		return 1;
	}
	if (idx1 != 0) {
		return failf("memb-free-adjacent-runs", "expected first run at blocks 0-1, got starting at block %d", idx1);
	}

	void *p2 = memb_contiguous_alloc(&memb, 2);
	int idx2 = 0;
	if (memb_take("memb-free-adjacent-runs", used, p2, 2, &idx2)) {
		return 1;
	}
	if (idx2 != 2) {
		return failf("memb-free-adjacent-runs", "expected second run at blocks 2-3, got starting at block %d", idx2);
	}

	int rc = memb_free(&memb, (void *)(memb_pool + MEMB_BLOCK_SIZE * 1));
	if (rc != -1) {
		return failf("memb-free-adjacent-runs", "memb_free on block 1, inside the run 0-1, returned %d, expected -1", rc);
	}
	if (memb_expect_count("memb-free-adjacent-runs", &memb, 4)) {
		return 1;
	}
	if (memb_guards_intact("memb-free-adjacent-runs")) {
		return 1;
	}

	rc = memb_free(&memb, (void *)(memb_pool + MEMB_BLOCK_SIZE * 2));
	if (rc != 0) {
		return failf("memb-free-adjacent-runs", "memb_free on block 2, head of run 2-3, returned %d, expected 0", rc);
	}
	used[2] = false;
	used[3] = false;
	if (memb_expect_count("memb-free-adjacent-runs", &memb, 2)) {
		return 1;
	}
	if (memb_guards_intact("memb-free-adjacent-runs")) {
		return 1;
	}
	return ok("memb-free-adjacent-runs");
}

int main(void) {
	check_arena_single();
	check_arena_small_aligned();
	check_arena_no_overlap();
	check_arena_fill();
	check_arena_bounds();
	check_arena_unaligned_size();
	check_arena_reset();

	check_memb_single();
	check_memb_contiguous_fresh();
	check_memb_no_run();
	check_memb_free_contiguous();
	check_memb_skip_used();
	check_memb_run_before_next();

	check_memb_free_head();
	check_memb_free_inside_run();
	check_memb_free_run_end();
	check_memb_free_adjacent_runs();

	return g_failed;
}
