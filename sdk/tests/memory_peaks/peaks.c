/**
 *    Name:         peaks.c
 *    Description:  A program's peak heap and its master stack's deepest use (#535), for sdk/tests/memory_peaks.py: a
 *                  source a disc adds and nothing else. It holds Janus's tlsf.c with each allocation counted, paints the
 *                  stack before main and, when the program ends, prints one line through the SCI.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The heap: this file defines every symbol of libjanus's tlsf.o, so ld takes it and not the library's, and the
 *    allocator's code is the same. A heap's use is the sum of its used blocks with their headers, and its peak the most
 *    that sum was, a realloc that moves a block counting both while it copies. The blocks' places aren't in it: a heap
 *    with holes needs more than its peak.
 *    The stack: every word below the constructor's own frame gets STACK_PAINT, down to the guard at the stack's end
 *    (cpu/ubc.h), whose write would stop the program. The deepest use is the lowest word painted over: a frame that
 *    leaves its lowest bytes unwritten reads that much shallower. An interrupt's frames are in it, as they are in the
 *    stack.
 *    The control, PEAKS_CONTROL: a block of PEAKS_CONTROL_HEAP bytes kept to the end, and a call PEAKS_CONTROL_STACK
 *    bytes deep, before main.
 */

#include <mm/tlsf.h>

// tlsf.h names Janus's allocator __janus_ by macros: these four take other names here, and the counted ones below
// their own. realloc's own calls to the others are inside, so nothing is counted twice.
#undef tlsf_malloc
#undef tlsf_memalign
#undef tlsf_realloc
#undef tlsf_free
#define tlsf_malloc	_malloc_real
#define tlsf_memalign	_memalign_real
#define tlsf_realloc	_realloc_real
#define tlsf_free	_free_real
static void *_malloc_real(tlsf_t tlsf, size_t bytes);
static void *_memalign_real(tlsf_t tlsf, size_t align, size_t bytes);
static void *_realloc_real(tlsf_t tlsf, void *ptr, size_t size);
static void _free_real(tlsf_t tlsf, void *ptr);
#include "../../janus/libjanus/kernel/mm/tlsf.c"
#undef tlsf_malloc
#undef tlsf_memalign
#undef tlsf_realloc
#undef tlsf_free
#define tlsf_malloc	__janus_tlsf_malloc
#define tlsf_memalign	__janus_tlsf_memalign
#define tlsf_realloc	__janus_tlsf_realloc
#define tlsf_free	__janus_tlsf_free

#include <cpu/ubc.h>
#include <scu/map.h>

#define STACK_PAINT		(0x5AA5C33CUL)
// What the painting itself may take below its own stack pointer.
#define STACK_PAINT_ROOM	(256)

// The control's (memory_peaks.py reads both). The stack's is deeper than any of the discs goes.
#define PEAKS_CONTROL_HEAP	(4096)
#define PEAKS_CONTROL_STACK	(0x18000)

// Janus's private heap, malloc's and low work RAM's.
#define HEAPS_MAX		(4)

typedef struct heap {
	tlsf_t tlsf;
	size_t used;
	size_t peak;
	uint32_t refused;
} heap_t;

extern uint8_t __end;
extern uint8_t __master_stack;
extern uint8_t __master_stack_end;

static heap_t _heaps[HEAPS_MAX];

static heap_t *
_heap_get(tlsf_t tlsf)
{
	for (uint32_t i = 0; i < HEAPS_MAX; i++) {
		if ((_heaps[i].tlsf == NULL) || (_heaps[i].tlsf == tlsf)) {
			_heaps[i].tlsf = tlsf;

			return &_heaps[i];
		}
	}

	abort();
}

static size_t
_block_bytes(void *ptr)
{
	return (ptr != NULL) ? (tlsf_block_size(ptr) + tlsf_alloc_overhead()) : 0;
}

static void
_taken(tlsf_t tlsf, void *ptr, size_t asked)
{
	heap_t * const heap = _heap_get(tlsf);

	heap->used += _block_bytes(ptr);
	if (heap->used > heap->peak) {
		heap->peak = heap->used;
	}
	if ((ptr == NULL) && (asked != 0)) {
		heap->refused++;
	}
}

void *
tlsf_malloc(tlsf_t tlsf, size_t bytes)
{
	void * const ptr = _malloc_real(tlsf, bytes);

	_taken(tlsf, ptr, bytes);

	return ptr;
}

void *
tlsf_memalign(tlsf_t tlsf, size_t align, size_t bytes)
{
	void * const ptr = _memalign_real(tlsf, align, bytes);

	_taken(tlsf, ptr, bytes);

	return ptr;
}

void *
tlsf_realloc(tlsf_t tlsf, void *ptr, size_t size)
{
	const size_t before = _block_bytes(ptr);
	void * const moved = _realloc_real(tlsf, ptr, size);

	if (moved == ptr) {
		_heap_get(tlsf)->used -= before;
		_taken(tlsf, moved, size);
	} else {
		// The old block is there until the new one has its bytes; a refused one stays.
		_taken(tlsf, moved, size);
		if ((moved != NULL) || (size == 0)) {
			_heap_get(tlsf)->used -= before;
		}
	}

	return moved;
}

void
tlsf_free(tlsf_t tlsf, void *ptr)
{
	_heap_get(tlsf)->used -= _block_bytes(ptr);
	_free_real(tlsf, ptr);
}

// malloc's heap is the one after the program (kernel/mm/internal.c's _user_pool_create), up to high work RAM's end.
static void
_report(void)
{
	const uint32_t * const bottom = (const uint32_t *)(&__master_stack_end + CPU_UBC_STACK_GUARD_SIZE);
	const uint32_t *word = bottom;
	heap_t heap = { 0 };

	while (*word == STACK_PAINT) {
		word++;
	}
	for (uint32_t i = 0; i < HEAPS_MAX; i++) {
		if (((uintptr_t)_heaps[i].tlsf >= (uintptr_t)&__end) && ((uintptr_t)_heaps[i].tlsf < HWRAM(HWRAM_SIZE))) {
			heap = _heaps[i];
		}
	}

	printf("MEMORY_PEAKS heap=%lu of=%lu refused=%lu stack=%lu of=%lu\n", (unsigned long)heap.peak,
		(unsigned long)(HWRAM(HWRAM_SIZE) - (uintptr_t)&__end), (unsigned long)heap.refused,
		(unsigned long)(&__master_stack - (const uint8_t *)word),
		(unsigned long)(&__master_stack - &__master_stack_end));
}

#ifdef PEAKS_CONTROL
// volatile: GCC drops a malloc whose pointer nothing reads.
static void * volatile _control_block;

static void __noinline
_control(void)
{
	volatile uint8_t deep[PEAKS_CONTROL_STACK];

	deep[0] = 1;
	_control_block = malloc(PEAKS_CONTROL_HEAP);
}
#endif

// Before main, and before any allocation that an exit handler of the program's frees: exit runs _report last.
static void __attribute__((constructor))
_paint(void)
{
	uint32_t sp;

	__asm__ volatile ("mov r15, %0" : "=r" (sp));

	for (volatile uint32_t *word = (volatile uint32_t *)(&__master_stack_end + CPU_UBC_STACK_GUARD_SIZE);
	    (uintptr_t)word < (sp - STACK_PAINT_ROOM); word++) {
		*word = STACK_PAINT;
	}

	if (atexit(_report) != 0) {
		abort();
	}

#ifdef PEAKS_CONTROL
	_control();
#endif
}
