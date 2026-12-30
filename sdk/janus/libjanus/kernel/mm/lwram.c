/**
 *    Name:         lwram.c
 *    Description:  Low work RAM's allocator (#39): a TLSF pool over the whole MB, or over the part below a stack
 *                  that is there (#218) and above the program's own sections there (#502), made on the first call;
 *                  see mm/lwram.h.
 *    Version:      0.3.1
 *    Created:      25-11-2026
 *    Modified:     30-12-2026 (0.3.1: errno ENOMEM with no heap, #1231), 07-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <cpu/dual.h>
#include <scu/map.h>

#include <mm/lwram.h>
#include <mm/lwram-internal.h>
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
static tlsf_t _mm_lwram_tlsf;
// The pool's start: LWRAM(0), or the end of the program's sections in low work RAM (#502).
static uintptr_t _start;
// The pool's bytes, from _start: up to the MB's end, or up to the lowest end of a stack in low work RAM (#218).
static size_t _size;

// janus.x's end of the program's sections in low work RAM, a multiple of 4 (TLSF's alignment on a 32-bit CPU), and
// LWRAM(0) when there are none (#502). Weak: a program linked with a script of its own that doesn't define it has
// none there, and the address is then 0.
extern uint8_t __lwram_end[] __weak;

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

// Where the heap ends: lowered to a stack's end, its lowest address (#194's IP_*_STACK_SIZE), when the stack's top
// is in low work RAM. What is above that stack is not the heap's: //? a stack near LWRAM(0) leaves the MB above it
// unused, which a second pool could take; no disc asks for it yet.
static uintptr_t
_heap_end_lower(uintptr_t end, const void *top, const void *stack_end)
{
	if (!_in_lwram(top)) {
		return end;
	}

	const uintptr_t address = (uintptr_t)stack_end & ~LWRAM_PARTITION_MASK;

	return (address < end) ? address : end;
}

static tlsf_t
_heap(void)
{
	if (_state == LWRAM_STATE_UNMADE) {
		uintptr_t end = LWRAM(LWRAM_SIZE);

		end = _heap_end_lower(end, cpu_dual_master_stack_get(), cpu_dual_master_stack_end_get());
		end = _heap_end_lower(end, cpu_dual_slave_stack_get(), cpu_dual_slave_stack_end_get());

		// gdb's stub over the PC link (#91), when it has started.
		if (__lwram_top_taken_get != NULL) {
			const uintptr_t taken = __lwram_top_taken_get();

			end = ((taken != 0) && (taken < end)) ? taken : end;
		}

		// After the program's own sections there: janus.x stops a link whose stack in low work RAM holds them, so
		// a stack's end is at or above this start.
		_start = LWRAM(0);

		if ((uintptr_t)__lwram_end > LWRAM(0)) {
			_start = (uintptr_t)__lwram_end;
		}

		// tlsf_pool_create doesn't check its size: the control, the pool's two headers and one block of TLSF's
		// smallest have to fit, or there is no heap (a stack's end at or below the start leaves nothing).
		const size_t least = tlsf_size() + tlsf_pool_overhead() + tlsf_block_size_min();

		if ((end > _start) && ((end - _start) >= least)) {
			_size = end - _start;
			_mm_lwram_tlsf = tlsf_pool_create((void *)_start, _size);
			_state = LWRAM_STATE_PRESENT;
		} else {
			_state = LWRAM_STATE_ABSENT;
		}
	}

	return (_state == LWRAM_STATE_PRESENT) ? _mm_lwram_tlsf : NULL;
}

// __used: the PC link names it as weak (lwram-internal.h), which LTO doesn't count as a use.
void __used
__lwram_heap_range_get(uint32_t *start, uint32_t *end)
{
	const bool present = (_state == LWRAM_STATE_PRESENT);

	*start = present ? (uint32_t)_start : 0;
	*end = present ? (uint32_t)(_start + _size) : 0;
}

void *
lwram_malloc(size_t n)
{
	tlsf_t const heap = _heap();

	return (heap != NULL) ? tlsf_malloc(heap, n) : tlsf_no_memory(n);
}

void *
lwram_memalign(size_t align, size_t n)
{
	tlsf_t const heap = _heap();

	return (heap != NULL) ? tlsf_memalign(heap, align, n) : tlsf_no_memory(n);
}

void *
lwram_realloc(void *old, size_t n)
{
	tlsf_t const heap = _heap();

	return (heap != NULL) ? tlsf_realloc(heap, old, n) : tlsf_no_memory(n);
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
	_entry.pool_address = _start;
	_entry.pool_size = _size;
	_entry.work = work;

	tlsf_pool_walk(tlsf_pool_get(_mm_lwram_tlsf), _tlsf_walker, NULL);
}
