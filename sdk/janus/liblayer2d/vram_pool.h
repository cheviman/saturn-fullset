/**
 *    Name:         vram_pool.h
 *    Description:  A region of video memory cut into blocks of one size, where things are placed and freed
 *                  (#121). Janus's memb does the placing: its references live in work RAM and its pool is the
 *                  region itself, so nothing of the bookkeeping is written into memory a VDP reads.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _LAYER2D_VRAM_POOL_H_
#define _LAYER2D_VRAM_POOL_H_

// The C library's headers first: on the PC (sprite_vram_test) the host's sys/cdefs.h is then reached from
// them, as in mm_test, and memb.h uses size_t without including stddef.h.
#include <stddef.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <mm/memb.h>

__BEGIN_DECLS

// A region and its blocks. The fields are memb's; vram_pool_* is how they are read.
typedef struct vram_pool {
	memb_t memb;
} vram_pool_t;

// Why a placement failed: what was asked, what the region has free in all, and its longest free run.
// free >= asked with largest < asked is a fragmented region.
typedef struct vram_pool_fail {
	uint32_t asked;
	uint32_t free;
	uint32_t largest;
} vram_pool_fail_t;

// Cuts [base, base + size) into blocks of block_size bytes; a tail shorter than a block is left out.
// The references (two bytes a block) are malloc'd, and memb_init clears the region. Returns 0, or -1
// when base or block_size is not a multiple of align, or the region holds no block.
int vram_pool_init(vram_pool_t *pool, void *base, uint32_t size, uint32_t block_size,
    uint32_t align);

// Frees the references; the region's contents stay as they are.
void vram_pool_deinit(vram_pool_t *pool);

// Places size bytes, rounded up to whole blocks, at the start of a free run long enough. NULL when
// there is none (or size is 0), with fail (if not NULL) saying why.
void *vram_pool_alloc(vram_pool_t *pool, uint32_t size, vram_pool_fail_t *fail);

// Frees what vram_pool_alloc returned at addr. -1 for an address outside the region or inside a run
// that is not its first block (memb_free's rule), and nothing changes.
int vram_pool_free(vram_pool_t *pool, void *addr);

// Bytes free in all, and the longest free run, in bytes.
uint32_t vram_pool_free_get(const vram_pool_t *pool);
uint32_t vram_pool_largest_get(const vram_pool_t *pool);

__END_DECLS

#endif /* !_LAYER2D_VRAM_POOL_H_ */
