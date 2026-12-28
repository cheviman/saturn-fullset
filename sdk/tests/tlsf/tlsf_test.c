/**
 *    Name:         tlsf_test.c
 *    Description:  Janus's allocator (kernel/mm/tlsf.c) on the PC: the list each size goes in and is looked for in,
 *                  against the arithmetic of Matthew Conte's tlsf 3.1, written here as it is there (#930); the address
 *                  each request of a long random sequence gets from a pool that refuses none, against the ones that
 *                  version gave; and that nothing is refused while a free block holds it (#1118): at every refusal of
 *                  the same sequence over a small pool, and for one free block of 514,420 bytes asked 514,360.
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     28-12-2026 (0.2.0: #1118; the reference's addresses are from a pool that refuses none)
 *    Author:       Sebastian Toyos
 *
 *    tlsf_test [--control list|address]: the controls change one list or one address, and the test must fail.
 */

// The library keeps its asserts in Release (LIBJANUS_DEBUG_RELEASE), and so does this test.
#undef NDEBUG

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tlsf.c"

// The sequence: blocks alive at once and steps. It runs over two pools: one too small for all the blocks, so that
// requests are refused, and one that holds the worst case (200 blocks of 60,000 bytes and their alignment, under 13 MB)
// and refuses none, where the search from the next class up always finds a block, so the addresses are the reference's.
#define SLOTS			200
#define STEPS			400000
#define SMALL_POOL_SIZE		0x50000
#define LARGE_POOL_SIZE		0x1000000
// Where the pool starts: a multiple of the largest alignment the sequence asks for (8 << 7). tlsf_memalign looks at the
// address itself, so a pool wherever the PC's malloc puts it gives other blocks in each program.
#define POOL_ALIGN		1024
// The heap's own check (tlsf_check, tlsf_pool_check) runs every so many steps.
#define CHECK_STEPS		4096

// The issue's case (#1118): the one free block's bytes, rounded down to the PC's alignment (the SH-2's 4 takes the
// number as it is, a 64-bit PC's 8 gives 514,416; the request rounds up to the class of 516,096 in both), and the bytes
// asked.
#define ISSUE_FREE		514420
#define ISSUE_REQUEST		514360

// FNV-1a (32 bits) over the offsets in the pool, 0 for no block, over the large pool. REFERENCE_HASH is what this
// sequence gave with tlsf.c as it was before #1118, at ddf28f00, whose blocks are the reference's (28-12-2026, a 64-bit
// build: the header, and so each address, is another on a 32-bit one).
#define FNV_BASIS		0x811C9DC5u
#define FNV_PRIME		0x01000193u
#define REFERENCE_HASH		0xE17E44D5u

#define RANDOM_SEED		12345

static uint32_t _random_state;

static uint32_t
_random(void)
{
	_random_state = _random_state * 1103515245u + 12345u;
	return _random_state >> 8;
}

// Most requests are small, a few large, as a program's are.
static uint32_t
_size(void)
{
	const uint32_t r = _random();
	const uint32_t v = r >> 4;

	switch (r & 15) {
	case 0:
		return v % 60000;
	case 1:
	case 2:
		return v % 8000;
	case 3:
	case 4:
	case 5:
		return v % 900;
	default:
		return v % 200;
	}
}

// The reference's mapping_insert and mapping_search: the highest bit, and a shift by a count.
static uint32_t
_reference_insert(size_t size)
{
	uint32_t fl = 0;

	if (size < SMALL_BLOCK_SIZE) {
		return (uint32_t)(size / (SMALL_BLOCK_SIZE / SL_INDEX_COUNT));
	}
	while ((size >> fl) > 1) {
		fl++;
	}

	const uint32_t sl = (uint32_t)(size >> (fl - SL_INDEX_COUNT_LOG2)) ^ (1u << SL_INDEX_COUNT_LOG2);

	return (fl - (FL_INDEX_SHIFT - 1)) * SL_INDEX_COUNT + sl;
}

static uint32_t
_reference_search(size_t size)
{
	if (size >= SMALL_BLOCK_SIZE) {
		uint32_t fl = 0;

		while ((size >> fl) > 1) {
			fl++;
		}
		size += ((size_t)1 << (fl - SL_INDEX_COUNT_LOG2)) - 1;
	}
	return _reference_insert(size);
}

static uint32_t
_lists_check(uint32_t shift)
{
	uint32_t bad = 0;

	// Every size up to 8 MB, twice the largest zone's (the RAM cartridge's 4 MB), then around each power of two.
	for (size_t size = ALIGN_SIZE; size < 0x800000; size += ALIGN_SIZE) {
		bad += mapping_insert(size) + shift != _reference_insert(size);
		bad += mapping_search(size) != _reference_search(size);
	}
	for (size_t power = 0x800000; power < block_size_max; power <<= 1) {
		for (size_t size = power - 64 * ALIGN_SIZE; size <= power + 64 * ALIGN_SIZE; size += ALIGN_SIZE) {
			bad += mapping_insert(size) != _reference_insert(size);
			bad += mapping_search(size) != _reference_search(size);
		}
	}
	for (uint32_t i = 0; i < 32; i++) {
		bad += _bit[i] != (uint32_t)1 << i;
		bad += lowest_bit_get(_bit[i]) != i;
		bad += lowest_bit_get(~(uint32_t)0 << i) != i;
	}
	return bad;
}

// The largest free block of a walk.
static void
_free_walker(void *ptr, size_t size, int used, void *user)
{
	size_t * const largest = user;

	(void)ptr;
	if (!used && size > *largest) {
		*largest = size;
	}
}

static size_t
_largest_free(tlsf_t heap)
{
	size_t largest = 0;

	tlsf_pool_walk(tlsf_pool_get(heap), _free_walker, &largest);
	return largest;
}

// What tlsf_memalign looks for, as it computes it: over the base alignment, room for a leading free block too.
static size_t
_memalign_need(size_t align, size_t size)
{
	const size_t adjust = adjust_request_size(size, ALIGN_SIZE);

	if (adjust == 0 || align <= ALIGN_SIZE) {
		return adjust;
	}
	return adjust_request_size(adjust + align + sizeof(block_header_t), align);
}

typedef struct {
	uint32_t hash;		// Of each step's address
	uint32_t refused;	// Requests of 1 byte or more that gave no block
	uint32_t held;		// Of those, with a free block that holds what was looked for
	uint32_t broken;	// Heap checks that failed
} run_t;

static run_t
_sequence_run(uint8_t *pool, size_t pool_size, uint32_t shift)
{
	static void *slots[SLOTS];
	tlsf_t heap = tlsf_pool_create(pool, pool_size);
	run_t run = { FNV_BASIS, 0, 0, 0 };

	memset(slots, 0, sizeof(slots));
	_random_state = RANDOM_SEED;
	for (uint32_t n = 0; n < STEPS; n++) {
		void ** const slot = &slots[_random() % SLOTS];
		const uint32_t what = _random() & 15;
		const uint32_t size = _size();
		const uint32_t align = 8u << (_random() & 7);
		size_t need = 0;	// What a refused request looked for, 0 when nothing was refused

		if (*slot != NULL && what < 10) {
			tlsf_free(heap, *slot);
			*slot = NULL;
		} else if (*slot != NULL) {
			void * const moved = tlsf_realloc(heap, *slot, size);

			if (moved != NULL || size == 0) {
				*slot = moved;
			} else {
				need = adjust_request_size(size, ALIGN_SIZE);
			}
		} else if (what < 13) {
			*slot = tlsf_malloc(heap, size);
			need = (*slot == NULL) ? adjust_request_size(size, ALIGN_SIZE) : 0;
		} else {
			*slot = tlsf_memalign(heap, align, size);
			need = (*slot == NULL) ? _memalign_need(align, size) : 0;
		}

		if (need != 0) {
			run.refused++;
			run.held += _largest_free(heap) >= need;
		}

		uint32_t at = (*slot != NULL) ? (uint32_t)((uint8_t *)*slot - pool) : 0;

		at += (n == STEPS / 2) ? shift : 0;
		run.hash = (run.hash ^ at) * FNV_PRIME;
		if (n % CHECK_STEPS == 0) {
			run.broken += tlsf_check(heap) != 0 || tlsf_pool_check(tlsf_pool_get(heap)) != 0;
		}
	}
	return run;
}

// A pool whose one free block has the issue's bytes gives the issue's request.
static int
_issue_case(void)
{
	const size_t free_bytes = align_down(ISSUE_FREE, ALIGN_SIZE);
	const size_t pool_size = tlsf_size() + tlsf_pool_overhead() + free_bytes;
	void * const memory = malloc(pool_size);

	if (memory == NULL) {
		printf("issue: no memory for the pool\n");
		return 0;
	}

	tlsf_t heap = tlsf_pool_create(memory, pool_size);
	const size_t largest = _largest_free(heap);
	const int given = tlsf_malloc(heap, ISSUE_REQUEST) != NULL;
	const int sound = tlsf_check(heap) == 0 && tlsf_pool_check(tlsf_pool_get(heap)) == 0;

	printf("issue: one free block of %zu bytes, %u asked: %s, heap %s\n", largest, (unsigned)ISSUE_REQUEST,
	    given ? "given" : "NULL", sound ? "sound" : "broken");
	free(memory);
	return largest == free_bytes && given && sound;
}

int
main(int argc, char **argv)
{
	const char * const control = (argc == 3 && strcmp(argv[1], "--control") == 0) ? argv[2] : "";
	const uint32_t lists = _lists_check(strcmp(control, "list") == 0);
	uint8_t * const memory = malloc(LARGE_POOL_SIZE + POOL_ALIGN);

	if (memory == NULL) {
		printf("FAILED: no memory for the pool\n");
		return 1;
	}

	uint8_t * const pool = memory + (POOL_ALIGN - (uintptr_t)memory % POOL_ALIGN) % POOL_ALIGN;
	const run_t large = _sequence_run(pool, LARGE_POOL_SIZE, strcmp(control, "address") == 0);
	const run_t small = _sequence_run(pool, SMALL_POOL_SIZE, 0);

	free(memory);
	printf("lists: %u wrong\n", (unsigned)lists);
	printf("large pool: %u steps, %u refused, %u broken heaps, addresses %08X (reference %08X)\n", (unsigned)STEPS,
	    (unsigned)large.refused, (unsigned)large.broken, (unsigned)large.hash, (unsigned)REFERENCE_HASH);
	printf("small pool: %u steps, %u refused, %u of them with a free block that holds it, %u broken heaps\n",
	    (unsigned)STEPS, (unsigned)small.refused, (unsigned)small.held, (unsigned)small.broken);

	const int issue = _issue_case();

	// A small pool that refused nothing would have checked nothing.
	if (lists != 0 || large.refused != 0 || large.broken != 0 || large.hash != REFERENCE_HASH || small.refused == 0 ||
	    small.held != 0 || small.broken != 0 || !issue) {
		printf("FAILED\n");
		return 1;
	}
	printf("ok\n");
	return 0;
}
