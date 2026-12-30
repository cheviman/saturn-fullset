/**
 *    Name:         main.c
 *    Description:  errno after the allocator's NULLs (#1231): every function of malloc's family, the heaps of low
 *                  work RAM and the cartridge, fopen() with the heap full at each of its two allocations, the slave's
 *                  failure beside the master's errno, and, built with MALLOC_ERRNO_RULE, the same with a rule over
 *                  several memories (#1202). Prints a line per case, which malloc_errno.py judges.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    errno is set to SENTINEL before each call, so a line tells a call that set it from one that left it. A line is
 *    "case <name> <NULL|block> <errno>", or "check <name> <0|1>" for what the cases stand on. Nothing is printed
 *    while the heap is full.
 */

#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <janus.h>
#include <mm/dram_cart_heap.h>
#include <mm/lwram.h>

#ifdef MALLOC_ERRNO_RULE
#include <mm/malloc_rule.h>
#endif /* MALLOC_ERRNO_RULE */

// What errno holds before each call: no errno of picolibc's.
#define SENTINEL		1234

// More than any memory of the console has in one block (high and low work RAM are 1 MB each).
#define TOO_BIG			0x200000
// Past TLSF's largest block, 1 GB (tlsf.c, FL_INDEX_MAX).
#define PAST_LARGEST		0x40000000

// A file's sector buffer (libc/sys/file.c): a hole of this size holds the buffer and nothing after it.
#define BUFFER_SIZE		CDFS_SECTOR_SIZE
#define FILE_PATH		"data/hello.txt"

#define KEPT_SIZE		64
#define NEXT_SIZE		32
#define FILL_BLOCKS_MAX		128
#define LINES_MAX		64

typedef struct {
	const char *name;
	bool is_case;
	uint32_t value; // case: 1 for a block; check: 0 or 1
	int error;
} line_t;

static line_t _lines[LINES_MAX];
static uint32_t _line_count;

static void *_filled[FILL_BLOCKS_MAX];
static uint32_t _filled_count;

// What a call gave, through a volatile so the compiler can't drop a malloc it sees no use of, nor the free.
static void * volatile _result;
// From volatiles: GCC warns at a size it can see no object has (-Walloc-size-larger-than).
static volatile size_t _too_big = TOO_BIG;
static volatile size_t _past_largest = PAST_LARGEST;
static volatile size_t _size_max = SIZE_MAX;
static volatile size_t _square = 0x10000;

static volatile bool _slave_done __uncached;
static volatile int _slave_errno __uncached;
static volatile uint32_t _slave_block __uncached;

static void
_line(const char *name, bool is_case, uint32_t value, int error)
{
	if (_line_count < LINES_MAX) {
		_lines[_line_count++] = (line_t){ name, is_case, value, error };
	}
}

// errno is read at once, and through a volatile pointer: nothing may stand between the call and the read.
static void
_case(const char *name, void *block)
{
	const int error = *(volatile int *)&errno;

	_line(name, true, block != NULL, error);
}

#ifdef MALLOC_ERRNO_CONTROL
// The control: errno is put back after each call, as an allocator that says nothing leaves it, so every case that
// wants ENOMEM must fail.
#define CASE(name, call)	do { errno = SENTINEL; _result = (call); errno = SENTINEL; _case(name, _result); } while (0)
#else
#define CASE(name, call)	do { errno = SENTINEL; _result = (call); _case(name, _result); } while (0)
#endif /* MALLOC_ERRNO_CONTROL */

static void
_check(const char *name, bool ok)
{
	_line(name, false, ok, 0);
}

// Takes all of malloc's heap: blocks of each size halved until it is refused.
static void
_fill(void)
{
	_filled_count = 0;

	for (size_t size = TOO_BIG; size >= sizeof(uint32_t); size >>= 1) {
		void *block;

		while ((_filled_count < FILL_BLOCKS_MAX) && ((block = malloc(size)) != NULL)) {
			_filled[_filled_count++] = block;
		}
	}
}

static void
_empty(void)
{
	for (uint32_t i = 0; i < _filled_count; i++) {
		free(_filled[i]);
	}

	_filled_count = 0;
}

static void *
_fopen(void)
{
	return fopen(FILE_PATH, "rb");
}

static void
_family(void)
{
	CASE("malloc_big", malloc(_too_big));
	CASE("malloc_past_largest", malloc(_past_largest));
	CASE("malloc_size_max", malloc(_size_max));
	CASE("calloc_big", calloc(1, _too_big));
	CASE("calloc_overflow", calloc(_square, _square));
	CASE("memalign_big", memalign(16, _too_big));
	CASE("memalign_past_largest", memalign(16, _past_largest));
	CASE("aligned_alloc_2_31", aligned_alloc(0x80000000UL, NEXT_SIZE));
	CASE("lwram_malloc_big", lwram_malloc(_too_big));
	CASE("lwram_memalign_big", lwram_memalign(16, _too_big));
	// No dram_cart_init: the cartridge's heap isn't there.
	CASE("dram_cart_malloc_none", dram_cart_malloc(NEXT_SIZE));
	CASE("dram_cart_memalign_none", dram_cart_memalign(16, NEXT_SIZE));
	CASE("dram_cart_realloc_none", dram_cart_realloc(NULL, NEXT_SIZE));

	// Nothing is asked for, or the call succeeds: errno stays.
	CASE("malloc_zero", malloc(_too_big - TOO_BIG));
	CASE("calloc_zero", calloc(_too_big - TOO_BIG, 4));
	CASE("memalign_zero", memalign(16, _too_big - TOO_BIG));
	CASE("lwram_malloc_zero", lwram_malloc(_too_big - TOO_BIG));
	CASE("aligned_alloc_bad", aligned_alloc(3, 9));
	CASE("malloc_ok", malloc(NEXT_SIZE));
	free(_result);
	CASE("calloc_ok", calloc(2, NEXT_SIZE));
	free(_result);
	CASE("memalign_ok", memalign(16, NEXT_SIZE));
	free(_result);
	CASE("lwram_malloc_ok", lwram_malloc(NEXT_SIZE));
	lwram_free(_result);

	// Volatile: GCC would take a realloc that is refused as having freed the block (-Wuse-after-free).
	uint8_t * volatile kept = malloc(KEPT_SIZE);

	(void)memset(kept, 0x5A, KEPT_SIZE);
	CASE("realloc_big", realloc(kept, _too_big));
	CASE("realloc_past_largest", realloc(kept, _past_largest));

	// The block must still be the program's: a block given now is apart from it, and it holds its bytes.
	uint8_t * const next = malloc(NEXT_SIZE);

	_check("kept_block", (next != NULL) && ((next + NEXT_SIZE <= kept) || (next >= kept + KEPT_SIZE)) &&
	    (kept[0] == 0x5A) && (kept[KEPT_SIZE - 1] == 0x5A));
	free(next);
	CASE("realloc_free", realloc(kept, 0));

	uint8_t * const held = lwram_malloc(KEPT_SIZE);

	CASE("lwram_realloc_big", lwram_realloc(held, _too_big));
	lwram_free(held);
}

static void
_full_heap(void)
{
	// The first allocation fails, open()'s buffer.
	_fill();
	CASE("full_malloc", malloc(NEXT_SIZE));
	CASE("full_calloc", calloc(1, NEXT_SIZE));
	CASE("full_strdup", strdup("strdup"));
	CASE("fopen_no_buffer", _fopen());
	_empty();

	// The second fails, the FILE: the heap has a hole that only the buffer fits. Volatile: GCC drops a malloc and its
	// free with nothing of the block used between, and the hole with them.
	void * volatile hole = malloc(BUFFER_SIZE);

	_fill();
	free(hole);

	const int fd = open(FILE_PATH, O_RDONLY);

	_check("buffer_fits", fd >= 0);
	if (fd >= 0) {
		(void)close(fd);
	}
	CASE("fopen_no_file", _fopen());

	void * const again = malloc(BUFFER_SIZE);

	_check("buffer_freed", again != NULL);
	free(again);
	_empty();

	CASE("fopen_ok", _fopen());
	if (_result != NULL) {
		(void)fclose(_result);
	}
}

static void
_slave_entry(void)
{
	cpu_cache_purge();

	errno = SENTINEL;
	void * const block = malloc(_too_big);

	_slave_block = (uint32_t)(uintptr_t)block;
	_slave_errno = *(volatile int *)&errno;
	_slave_done = true;
}

// The master waits: the allocator takes no lock.
static void
_slave(void)
{
	errno = SENTINEL;
	_slave_done = false;
	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();
	while (!_slave_done) {
	}
	cpu_cache_purge();

	const int master = *(volatile int *)&errno;

	_line("slave_malloc_big", true, _slave_block != 0, _slave_errno);
	_check("master_errno_kept", master == SENTINEL);
}

#ifdef MALLOC_ERRNO_RULE
static const mm_malloc_rule_t _high_only[] = { { 0, { MM_ZONE_HWRAM } } };
static const mm_malloc_rule_t _then_low[] = { { 0, { MM_ZONE_HWRAM, MM_ZONE_LWRAM } } };
static const mm_malloc_rule_t _low_only[] = { { 0, { MM_ZONE_LWRAM } } };
static const mm_malloc_rule_t _cart_only[] = { { 0, { MM_ZONE_DRAM_CART } } };
static const mm_malloc_rule_t _nowhere[] = { { 0, { MM_ZONE_END } } };

static void
_rules(void)
{
	// A memory that is full and one after it that isn't: the call succeeds, and what errno holds says nothing.
	_fill();
	mm_malloc_rule_set(_then_low, 1);
	CASE("rule_next_memory", malloc(NEXT_SIZE));
	free(_result);
	mm_malloc_rule_set(_high_only, 1);
	_empty();

	void * volatile kept = malloc(KEPT_SIZE);

	mm_malloc_rule_set(_low_only, 1);
	CASE("rule_low_big", malloc(_too_big));
	mm_malloc_rule_set(_cart_only, 1);
	CASE("rule_cart_none", malloc(NEXT_SIZE));
	CASE("rule_cart_realloc_none", realloc(kept, TOO_BIG));
	mm_malloc_rule_set(_nowhere, 1);
	CASE("rule_nowhere", malloc(NEXT_SIZE));
	CASE("rule_nowhere_zero", malloc(_too_big - TOO_BIG));
	CASE("rule_nowhere_calloc", calloc(1, NEXT_SIZE));
	CASE("rule_nowhere_realloc", realloc(kept, KEPT_SIZE * 4));
	mm_malloc_rule_set(_high_only, 1);
	free(kept);
}
#endif /* MALLOC_ERRNO_RULE */

void
main(void)
{
#ifdef MALLOC_ERRNO_RULE
	// Set before anything: every case then runs through the rule's malloc, realloc and free.
	mm_malloc_rule_set(_high_only, 1);
#endif /* MALLOC_ERRNO_RULE */

	_family();
	_full_heap();
	_slave();
#ifdef MALLOC_ERRNO_RULE
	_rules();
#endif /* MALLOC_ERRNO_RULE */

	for (uint32_t i = 0; i < _line_count; i++) {
		const line_t * const line = &_lines[i];

		if (line->is_case) {
			printf("case %s %s %d\n", line->name, (line->value != 0) ? "block" : "NULL", line->error);
		} else {
			printf("check %s %lu\n", line->name, (unsigned long)line->value);
		}
	}

	printf("malloc_errno: done\n");

	while (true) {
	}
}
