/**
 *    Name:         draw_list_alloc.c
 *    Description:  draw_list_init() (draw_list.h): the draw list in the heap's memory. A file of its own, so that a
 *                  program that gives the list its memory (draw_list_memory_init()) takes no object of the library
 *                  that names malloc() or free(), and links no allocator for the list (#1152).
 *    Version:      0.1.1
 *    Created:      29-12-2026
 *    Modified:     29-12-2026 (0.1.1: the tables in high work RAM under a rule of malloc's, #1202); 29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdlib.h>

#include <vdp1/cmdt.h>

#include "draw_list.h"
#include "draw_list-internal.h"

// The tables, the depths, the order and the sort's scratch.
#define _BLOCK_COUNT	4

static void *_blocks[_BLOCK_COUNT];

// malloc's own heap, high work RAM's (kernel/mm/internal.c), whatever rule the program has set for malloc (#1202,
// mm/malloc_rule.h): the SCU's DMA reads the tables, and it doesn't reach low work RAM (#110).
extern void *__user_malloc(size_t n);

static void
_blocks_free(void)
{
	for (uint32_t i = 0; i < _BLOCK_COUNT; i++) {
		free(_blocks[i]);
		_blocks[i] = NULL;
	}
}

bool
draw_list_init(void)
{
	const uint32_t count = __draw_list_region_count_get();

	// The blocks of the call before are given back first: the new ones may only fit where they were.
	__draw_list_arrays_release();

	_blocks[0] = __user_malloc(count * sizeof(vdp1_cmdt_t));

	for (uint32_t i = 1; i < _BLOCK_COUNT; i++) {
		_blocks[i] = malloc(count * sizeof(uint16_t));
	}

	// The assert isn't the check: a Janus without asserts would write the list from address 0 (#1152).
	for (uint32_t i = 0; i < _BLOCK_COUNT; i++) {
		if (_blocks[i] == NULL) {
			_blocks_free();

			return __draw_list_arrays_set(NULL, NULL, NULL, NULL, 0, NULL);
		}
	}

	return __draw_list_arrays_set(_blocks[0], _blocks[1], _blocks[2], _blocks[3], count, _blocks_free);
}
