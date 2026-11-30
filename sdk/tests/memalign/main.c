/**
 *    Name:         main.c
 *    Description:  memalign and aligned_alloc from the headers a program includes (#334): no declaration of its
 *                  own, built with -Werror. Takes the blocks of memalign_test.h's cases, writes a pattern into all
 *                  of them, reads it back and prints a line per case through stdout (the master's SCI), which
 *                  memalign.py checks.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The program judges only the read back: whether each block's address is a multiple of its alignment, lies in
 *    high work RAM and overlaps no other is memalign.py's, from the address printed. Every block is written
 *    before any is read, so two blocks that overlap spoil each other's pattern too. The writes and reads are
 *    volatile: the compiler would otherwise know what each read gives.
 */

// memalign is <malloc.h>'s and aligned_alloc <stdlib.h>'s: neither is declared here.
#include <malloc.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "memalign_test.h"

#define FUNCTION_memalign	0
#define FUNCTION_aligned_alloc	1

// The pattern of block i's byte k: both in it, so a byte of one block found in another reads back wrong.
#define PATTERN_BLOCK_STEP	37
#define PATTERN_BYTE_STEP	13
#define PATTERN_BASE		1

#ifdef MEMALIGN_CONTROL
// The control (memalign.py --control shift): each block of a valid alignment is memalign's moved CONTROL_SHIFT
// bytes on, inside a block that many bytes longer, as an allocator that missed the alignment by that much would
// give it. Every alignment above CONTROL_SHIFT must then fail its check and every other check pass: the block
// still lies in the heap, overlaps nothing and reads back. 4 is TLSF's ALIGN_SIZE (tlsf.c), the alignment of
// every block malloc gives.
#define CONTROL_SHIFT		4

static void *
_shifted(size_t alignment, size_t size)
{
	uint8_t * const p = memalign(alignment, size + CONTROL_SHIFT);

	return (p != NULL) ? (p + CONTROL_SHIFT) : NULL;
}

#define IS_POWER_OF_TWO(a)	(((a) != 0) && (((a) & ((a) - 1)) == 0))
#define CALL_memalign(a, n)	_shifted(a, n)
#define CALL_aligned_alloc(a, n)	(IS_POWER_OF_TWO(a) ? _shifted(a, n) : aligned_alloc(a, n))
#define FREE_BLOCK(p)		free((uint8_t *)(p) - CONTROL_SHIFT)
#else
#define CALL_memalign(a, n)	memalign(a, n)
#define CALL_aligned_alloc(a, n)	aligned_alloc(a, n)
#define FREE_BLOCK(p)		free(p)
#endif /* MEMALIGN_CONTROL */

typedef struct {
	uint32_t function;
	const char *name;
	size_t alignment;
	size_t size;
} memalign_case_t;

#define MEMALIGN_CASE(f, a, n)	{ FUNCTION_##f, #f, (a), (n) },
static const memalign_case_t _cases[] = {
	MEMALIGN_CASES
};
#undef MEMALIGN_CASE

#define CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))

static uint8_t *_blocks[CASE_COUNT];

static uint8_t
_pattern(uint32_t i, uint32_t k)
{
	return (uint8_t)((i * PATTERN_BLOCK_STEP) + (k * PATTERN_BYTE_STEP) + PATTERN_BASE);
}

void
main(void)
{
	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const memalign_case_t * const c = &_cases[i];

		_blocks[i] = (c->function == FUNCTION_memalign) ? CALL_memalign(c->alignment, c->size) :
		    CALL_aligned_alloc(c->alignment, c->size);
	}

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		if (_blocks[i] == NULL) {
			continue;
		}

		volatile uint8_t * const b = _blocks[i];

		for (uint32_t k = 0; k < _cases[i].size; k++) {
			b[k] = _pattern(i, k);
		}
	}

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const memalign_case_t * const c = &_cases[i];

		if (_blocks[i] == NULL) {
			printf("%s %lu %lu NULL\n", c->name, (unsigned long)c->alignment, (unsigned long)c->size);
			continue;
		}

		const volatile uint8_t * const b = _blocks[i];
		uint32_t bad = 0;

		while ((bad < c->size) && (b[bad] == _pattern(i, bad))) {
			bad++;
		}

		if (bad == c->size) {
			printf("%s %lu %lu 0x%08lx ok\n", c->name, (unsigned long)c->alignment, (unsigned long)c->size,
			    (unsigned long)(uintptr_t)_blocks[i]);
		} else {
			printf("%s %lu %lu 0x%08lx bad %lu\n", c->name, (unsigned long)c->alignment,
			    (unsigned long)c->size, (unsigned long)(uintptr_t)_blocks[i], (unsigned long)bad);
		}
	}

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		if (_blocks[i] != NULL) {
			FREE_BLOCK(_blocks[i]);
		}
	}

	printf("memalign: %lu cases\n", (unsigned long)CASE_COUNT);

	while (true) {
	}
}
