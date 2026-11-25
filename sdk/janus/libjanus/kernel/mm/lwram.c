/**
 *    Name:         lwram.c
 *    Description:  Low work RAM's allocator (#39): a TLSF pool over the whole MB, made on the first call; see
 *                  mm/lwram.h.
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <cpu/dual.h>
#include <scu/map.h>

#include <mm/lwram.h>
#include <mm/mm_stats.h>
#include <mm/tlsf.h>

// The partition bits, A31-A29 (SH7604 hardware manual, p.216): masked off, an address in the cache-through or
// any other partition is the same memory as the cached one, so a stack top given in either is found.
#define LWRAM_PARTITION_MASK		0xE0000000UL

// The pool is made on the first call, not by __mm_init: a program that never calls lwram_* then doesn't link this
// file and its binary stays as it was, byte for byte (#39's Done when), and low work RAM stays untouched for the
// programs that place things there by address.
typedef enum lwram_state {
	LWRAM_STATE_UNMADE,
	LWRAM_STATE_PRESENT,
	LWRAM_STATE_ABSENT
} lwram_state_t;

static lwram_state_t _state = LWRAM_STATE_UNMADE;
static tlsf_t _tlsf;

static mm_stats_walker_t _walker;
static mm_stats_walk_entry_t _entry;

// A stack top is the address above the stack's first word, so a top at LWRAM(LWRAM_SIZE) is a stack in low work
// RAM, and one at LWRAM(0) is a stack below it.
static bool
_in_lwram(const void *top)
{
	const uintptr_t address = (uintptr_t)top & ~LWRAM_PARTITION_MASK;

	return (address > LWRAM(0)) && (address <= LWRAM(LWRAM_SIZE));
}

static tlsf_t
_heap(void)
{
	if (_state == LWRAM_STATE_UNMADE) {
		if (_in_lwram(cpu_dual_master_stack_get()) || _in_lwram(cpu_dual_slave_stack_get())) {
			_state = LWRAM_STATE_ABSENT;
		} else {
			_tlsf = tlsf_pool_create((void *)LWRAM(0), LWRAM_SIZE);
			_state = LWRAM_STATE_PRESENT;
		}
	}

	return (_state == LWRAM_STATE_PRESENT) ? _tlsf : NULL;
}

void *
lwram_malloc(size_t n)
{
	tlsf_t const heap = _heap();

	return (heap != NULL) ? tlsf_malloc(heap, n) : NULL;
}

void *
lwram_memalign(size_t align, size_t n)
{
	tlsf_t const heap = _heap();

	return (heap != NULL) ? tlsf_memalign(heap, align, n) : NULL;
}

void *
lwram_realloc(void *old, size_t n)
{
	tlsf_t const heap = _heap();

	return (heap != NULL) ? tlsf_realloc(heap, old, n) : NULL;
}

void
lwram_free(void *addr)
{
	tlsf_t const heap = _heap();

	if ((heap != NULL) && (addr != NULL)) {
		tlsf_free(heap, addr);
	}
}

bool
lwram_heap_present(void)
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

// mm_stats_walk's part for low work RAM. Walking doesn't make the heap: making it writes TLSF's headers over low
// work RAM, which a program that never asked for the heap may be using by address.
void
__mm_stats_lwram_walk(mm_stats_walker_t walker, void *work)
{
	if ((_state != LWRAM_STATE_PRESENT) || (walker == NULL)) {
		return;
	}

	_walker = walker;
	_entry.pool_type = MM_STATS_TYPE_LWRAM;
	_entry.pool_address = LWRAM(0);
	_entry.pool_size = LWRAM_SIZE;
	_entry.work = work;

	tlsf_pool_walk(tlsf_pool_get(_tlsf), _tlsf_walker, NULL);
}
