/**
 *    Name:         dram_cart_heap.c
 *    Description:  The RAM cartridge's allocator (#388): a TLSF pool over the cartridge dram_cart_init found, made
 *                  on the first call; see mm/dram_cart_heap.h.
 *    Version:      0.2.1
 *    Created:      02-12-2026
 *    Modified:     30-12-2026 (0.2.1: errno ENOMEM with no heap, #1231), 26-12-2026 (0.2.0: made over a wider area when dram_cart_heap_saroo.c gives one, #1062); 02-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <dram-cart.h>

#include <mm/dram_cart_heap.h>
#include <mm/mm_stats.h>
#include <mm/tlsf.h>

#include "dram_cart_heap-internal.h"

// The pool is made on the first call after dram_cart_init found a cartridge, as lwram.c's is: a program that never
// calls dram_cart_malloc and the rest doesn't link this file, and its binary stays as it was (#388's Done when).
// Before a cartridge is found the calls give NULL and the pool stays unmade, so a dram_cart_init after them still
// gets its heap.
static bool _made = false;
static tlsf_t _mm_dram_cart_tlsf;
// The pool's first byte and its size: dram_cart_area_get's and dram_cart_size_get's when it was made. A 1 MB
// cartridge's area is the last of DRAM #0's mirrors, right before DRAM #1 (dram-cart.h's map), so both are one
// range of the size. With the SAROO's 8 MB asked for (#1062), dram_cart_heap_saroo.c's.
static uintptr_t _base;
static size_t _size;

static mm_stats_walker_t _walker;
static mm_stats_walk_entry_t _entry;

bool
__dram_cart_heap_made(void)
{
	return _made;
}

void
__dram_cart_heap_make(void *area, size_t size)
{
	_base = (uintptr_t)area;
	_size = size;
	_mm_dram_cart_tlsf = tlsf_pool_create(area, _size);
	_made = true;
}

static tlsf_t
_heap(void)
{
	if (!_made) {
		const size_t size = dram_cart_size_get();

		if (size == 0) {
			return NULL;
		}

		__dram_cart_heap_make(dram_cart_area_get(), size);
	}

	return _mm_dram_cart_tlsf;
}

void *
dram_cart_malloc(size_t n)
{
	tlsf_t const heap = _heap();

	return (heap != NULL) ? tlsf_malloc(heap, n) : tlsf_no_memory(n);
}

void *
dram_cart_memalign(size_t align, size_t n)
{
	tlsf_t const heap = _heap();

	return (heap != NULL) ? tlsf_memalign(heap, align, n) : tlsf_no_memory(n);
}

void *
dram_cart_realloc(void *old, size_t n)
{
	tlsf_t const heap = _heap();

	return (heap != NULL) ? tlsf_realloc(heap, old, n) : tlsf_no_memory(n);
}

void
dram_cart_free(void *addr)
{
	tlsf_t const heap = _heap();

	if ((heap != NULL) && (addr != NULL)) {
		tlsf_free(heap, addr);
	}
}

bool
dram_cart_heap_present(void)
{
	return (_heap() != NULL);
}

static void
_tlsf_walker(void *ptr, size_t size, int used, void *user __unused)
{
	_entry.address = (uintptr_t)ptr;
	_entry.size = size;
	_entry.used = (used != 0);

	_walker(&_entry);
}

// mm_stats_walk's part for the cartridge. Walking doesn't make the heap: making it writes TLSF's headers over the
// cartridge, which a program that places its data there by address may be using.
void
__mm_stats_dram_cart_walk(mm_stats_walker_t walker, void *work)
{
	if (!_made || (walker == NULL)) {
		return;
	}

	_walker = walker;
	_entry.pool_type = MM_STATS_TYPE_DRAM_CART;
	_entry.pool_address = _base;
	_entry.pool_size = _size;
	_entry.work = work;

	tlsf_pool_walk(tlsf_pool_get(_mm_dram_cart_tlsf), _tlsf_walker, NULL);
}
