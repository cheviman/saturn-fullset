/**
 *    Name:         sprite_vram.c
 *    Description:  VDP1 VRAM for sprites (#121): one vram_pool for each region vdp1_vram_partitions_set
 *                  cuts for them, and the loads queued on Janus's VBLANK-IN DMA queue.
 *    Version:      0.2.2
 *    Created:      21-11-2026
 *    Modified:     14-12-2026 (0.2.1: the queue's room is its capacity, which a program sets, #788)
 *                  15-12-2026 (0.2.2: a transfer of the queue is up to 100000H, #796)
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>

#include <vdp.h>
#include <vdp1/vram.h>

#include "sprite_vram.h"

static vram_pool_t _pools[SPRITE_VRAM_KIND_COUNT];
static bool _cut[SPRITE_VRAM_KIND_COUNT];

int
sprite_vram_init(uint32_t char_block_size)
{
	if ((char_block_size == 0) || ((char_block_size % SPRITE_VRAM_ALIGN) != 0)) {
		return -1;
	}

	sprite_vram_deinit();

	vdp1_vram_partitions_t partitions;
	vdp1_vram_partitions_get(&partitions);

	// A region too small for one block (size 0 among them) is left uncut, and places nothing.
	_cut[SPRITE_VRAM_CHAR] = (vram_pool_init(&_pools[SPRITE_VRAM_CHAR], partitions.texture_base,
	    partitions.texture_size, char_block_size, SPRITE_VRAM_ALIGN) == 0);
	_cut[SPRITE_VRAM_LUT] = (vram_pool_init(&_pools[SPRITE_VRAM_LUT], partitions.clut_base,
	    partitions.clut_size, SPRITE_VRAM_LUT_SIZE, SPRITE_VRAM_ALIGN) == 0);
	_cut[SPRITE_VRAM_GOURAUD] = (vram_pool_init(&_pools[SPRITE_VRAM_GOURAUD],
	    partitions.gouraud_base, partitions.gouraud_size, SPRITE_VRAM_GOURAUD_SIZE,
	    SPRITE_VRAM_ALIGN) == 0);

	return 0;
}

void
sprite_vram_deinit(void)
{
	for (uint32_t kind = 0; kind < SPRITE_VRAM_KIND_COUNT; kind++) {
		if (_cut[kind]) {
			vram_pool_deinit(&_pools[kind]);
			_cut[kind] = false;
		}
	}
}

void *
sprite_vram_alloc(sprite_vram_kind_t kind, uint32_t size, vram_pool_fail_t *fail)
{
	if (((uint32_t)kind >= SPRITE_VRAM_KIND_COUNT) || !_cut[kind]) {
		if (fail != NULL) {
			fail->asked = size;
			fail->free = 0;
			fail->largest = 0;
		}

		return NULL;
	}

	return vram_pool_alloc(&_pools[kind], size, fail);
}

int
sprite_vram_free(sprite_vram_kind_t kind, void *addr)
{
	if (((uint32_t)kind >= SPRITE_VRAM_KIND_COUNT) || !_cut[kind]) {
		return -1;
	}

	return vram_pool_free(&_pools[kind], addr);
}

bool
sprite_vram_free_get(uint32_t *free)
{
	bool cut = false;

	*free = 0;
	for (uint32_t kind = 0; kind < SPRITE_VRAM_KIND_COUNT; kind++) {
		if (_cut[kind]) {
			*free += vram_pool_free_get(&_pools[kind]);
			cut = true;
		}
	}

	return cut;
}

bool
sprite_vram_load(void *dst, const void *src, uint32_t size)
{
	// vdp_dma_enqueue drops a request the queue has no room for without saying so (dma_queue_enqueue's -1
	// is not returned), so the room is asked first, for every transfer of at most VDP_DMA_XFER_MAX bytes
	// the copy becomes (vdp.h: 100000H since #796, 4 KB with #198). The VBLANK-IN handler only empties the queue,
	// so the room can't shrink between the two calls. The room is the queue's capacity, which a program may set
	// (vdp_dma_capacity_set, #788), not Janus's first one (DMA_QUEUE_REQUESTS_MAX_COUNT).
	if (vdp_dma_count_get() + VDP_DMA_XFER_COUNT(size) > vdp_dma_capacity_get()) {
		return false;
	}

	// Janus runs the queue at every VBLANK-IN, after the command list's own transfer (vdp_sync.c,
	// _vblank_in_handler).
	//? When the CPU or a DMA may write VDP1 VRAM while the VDP1 draws is the VDP1 manual's (ST-013-R3),
	//? not read for this code: whether a load at VBLANK-IN can land under a frame still being drawn is
	//? not known here. The emulators can't tell, they draw a frame's list at once with Draw End at the
	//? instant the list is read (emu/src/vdp1/vdp1.cpp:704-711); the console decides (#1-#3). Until then,
	//? a character the list being drawn still uses is not freed and placed over in the same frame.
	//? What the SCU DMA reads from (which memories) and how src, dst and size must be aligned is the SCU
	//? manual's; vdp_dma_enqueue passes them on as given.
	vdp_dma_enqueue(dst, src, size);

	return true;
}
