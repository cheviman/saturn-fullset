/**
 *    Name:         vram_pool.c
 *    Description:  A region of video memory cut into blocks, placed and freed through Janus's memb (#121).
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>

#include "vram_pool.h"

// memb holds a run's length in a 16-bit reference and keeps its top value for the blocks after a run's
// first (MEMB_REF_TAIL, memb.c), so memb_contiguous_alloc asserts a run is shorter than that.
#define VRAM_POOL_RUN_MAX (UINT16_MAX - 1)

int
vram_pool_init(vram_pool_t *pool, void *base, uint32_t size, uint32_t block_size, uint32_t align)
{
	if ((align == 0) || (block_size == 0) || ((block_size % align) != 0) ||
	    (((uintptr_t)base % align) != 0)) {
		return -1;
	}

	const uint32_t block_count = size / block_size;

	if (block_count == 0) {
		return -1;
	}

	return memb_memb_init(&pool->memb, base, block_count, block_size);
}

void
vram_pool_deinit(vram_pool_t *pool)
{
	memb_memb_free(&pool->memb);
}

uint32_t
vram_pool_free_get(const vram_pool_t *pool)
{
	return (pool->memb.count - pool->memb.alloc_count) * (uint32_t)pool->memb.size;
}

uint32_t
vram_pool_largest_get(const vram_pool_t *pool)
{
	uint32_t largest = 0;
	uint32_t run = 0;

	for (uint32_t i = 0; i < pool->memb.count; i++) {
		if (pool->memb.refs[i].count == 0) {
			run++;
			if (run > largest) {
				largest = run;
			}
		} else {
			run = 0;
		}
	}

	return largest * (uint32_t)pool->memb.size;
}

void *
vram_pool_alloc(vram_pool_t *pool, uint32_t size, vram_pool_fail_t *fail)
{
	const uint32_t block_size = (uint32_t)pool->memb.size;
	const uint32_t blocks = (size / block_size) + (((size % block_size) != 0) ? 1 : 0);
	void *block = NULL;

	// memb's own checks come first: a run longer than its references hold asserts, and none fits anyway.
	if ((blocks != 0) && (blocks <= pool->memb.count) && (blocks <= VRAM_POOL_RUN_MAX)) {
		block = memb_contiguous_alloc(&pool->memb, blocks);
	}

	if ((block == NULL) && (fail != NULL)) {
		fail->asked = size;
		fail->free = vram_pool_free_get(pool);
		fail->largest = vram_pool_largest_get(pool);
	}

	return block;
}

int
vram_pool_free(vram_pool_t *pool, void *addr)
{
	// memb_free finds the block by dividing, so an address inside a run's first block would free the
	// run: only a block's start is something vram_pool_alloc gave.
	if (!memb_bounds(&pool->memb, addr) ||
	    ((((uintptr_t)addr - (uintptr_t)pool->memb.pool) % pool->memb.size) != 0)) {
		return -1;
	}

	return memb_free(&pool->memb, addr);
}
