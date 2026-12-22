/**
 *    Name:         tlsf_test.c
 *    Description:  Janus's allocator (kernel/mm/tlsf.c) on the PC (#930): the list each size goes in and is looked for
 *                  in, against the arithmetic of Matthew Conte's tlsf 3.1, written here as it is there; and the
 *                  address each request of a long random sequence gets, against the ones that version gave.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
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

// The sequence: blocks alive at once, steps, and the pool, too small for all of them so that requests fail too.
#define SLOTS			200
#define STEPS			400000
#define POOL_SIZE		0x50000
// Where the pool starts: a multiple of the largest alignment the sequence asks for (8 << 7). tlsf_memalign looks at the
// address itself, so a pool wherever the PC's malloc puts it gives other blocks in each program.
#define POOL_ALIGN		1024
// The heap's own check (tlsf_check, tlsf_pool_check) runs every so many steps.
#define CHECK_STEPS		4096

// FNV-1a (32 bits) over the offsets in the pool, 0 for no block. With tlsf.c as it was at bdeb3613, the reference's
// lists and order, this same sequence gave this value and this count of steps with no block (21-12-2026, a 64-bit
// build: the header, and so each address, is another on a 32-bit one).
#define FNV_BASIS		0x811C9DC5u
#define FNV_PRIME		0x01000193u
#define REFERENCE_HASH		0xE0E1E7D5u
#define REFERENCE_NULLS		156621u

static uint32_t _random_state = 12345;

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

static uint32_t
_sequence_run(uint8_t *pool, uint32_t shift, uint32_t *nulls, uint32_t *broken)
{
	static void *slots[SLOTS];
	tlsf_t heap = tlsf_pool_create(pool, POOL_SIZE);
	uint32_t hash = FNV_BASIS;

	for (uint32_t n = 0; n < STEPS; n++) {
		void ** const slot = &slots[_random() % SLOTS];
		const uint32_t what = _random() & 15;
		const uint32_t size = _size();
		const uint32_t align = 8u << (_random() & 7);

		if (*slot != NULL && what < 10) {
			tlsf_free(heap, *slot);
			*slot = NULL;
		} else if (*slot != NULL) {
			void * const moved = tlsf_realloc(heap, *slot, size);

			if (moved != NULL || size == 0) {
				*slot = moved;
			}
		} else if (what < 13) {
			*slot = tlsf_malloc(heap, size);
		} else {
			*slot = tlsf_memalign(heap, align, size);
		}

		uint32_t at = (*slot != NULL) ? (uint32_t)((uint8_t *)*slot - pool) : 0;

		*nulls += at == 0;
		at += (n == STEPS / 2) ? shift : 0;
		hash = (hash ^ at) * FNV_PRIME;
		if (n % CHECK_STEPS == 0) {
			*broken += tlsf_check(heap) != 0 || tlsf_pool_check(tlsf_pool_get(heap)) != 0;
		}
	}
	return hash;
}

int
main(int argc, char **argv)
{
	const char * const control = (argc == 3 && strcmp(argv[1], "--control") == 0) ? argv[2] : "";
	const uint32_t lists = _lists_check(strcmp(control, "list") == 0);
	uint32_t nulls = 0;
	uint32_t broken = 0;
	uint8_t * const memory = malloc(POOL_SIZE + POOL_ALIGN);

	if (memory == NULL) {
		printf("FAILED: no memory for the pool\n");
		return 1;
	}

	uint8_t * const pool = memory + (POOL_ALIGN - (uintptr_t)memory % POOL_ALIGN) % POOL_ALIGN;
	const uint32_t hash = _sequence_run(pool, strcmp(control, "address") == 0, &nulls, &broken);

	free(memory);
	printf("lists: %u wrong\nsequence: %u steps, %u with no block, %u broken heaps, addresses %08X (reference %u, %08X)\n",
	    (unsigned)lists, (unsigned)STEPS, (unsigned)nulls, (unsigned)broken, (unsigned)hash, (unsigned)REFERENCE_NULLS,
	    (unsigned)REFERENCE_HASH);
	if (lists != 0 || broken != 0 || nulls != REFERENCE_NULLS || hash != REFERENCE_HASH) {
		printf("FAILED\n");
		return 1;
	}
	printf("ok\n");
	return 0;
}
