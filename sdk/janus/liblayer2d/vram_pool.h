/**
 *    Name:         vram_pool.h
 *    Description:  A region of video memory cut into blocks of one size, where things are placed and freed
 *                  (#121). Janus's memb does the placing: its references live in work RAM and its pool is the
 *                  region itself, so nothing of the bookkeeping is written into memory a VDP reads.
 *    Version:      0.1.2
 *    Created:      21-11-2026
 *    Modified:     18-12-2026 (0.1.2: examples under ### Example, which clangd's hover shows as a title, #867; an
 *                  example for every function, #44);
 *                  13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  21-11-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief A region of video memory cut into blocks of one size, where things are placed and freed (#121). Janus's memb
 * does the placing: its references live in work RAM and its pool is the region itself, so nothing of the bookkeeping is
 * written into memory a VDP reads.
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

/// A region and its blocks. The fields are memb's; vram_pool_* is how they are read.
typedef struct vram_pool {
	/** The underlying memb region: its refs track which blocks are free (count == 0) or in use. */
	memb_t memb;
} vram_pool_t;

/// Why a placement failed: what was asked, what the region has free in all, and its longest free run.
/// free >= asked with largest < asked is a fragmented region.
typedef struct vram_pool_fail {
	/** The number of bytes the caller wanted to place. */
	uint32_t asked;
	/** The total number of free bytes in the region across all free blocks. */
	uint32_t free;
	/**
	 * The number of bytes in the longest contiguous free run; an allocation larger than this cannot succeed even
	 * when free >= asked.
	 */
	uint32_t largest;
} vram_pool_fail_t;

/// Cuts [base, base + size) into blocks of block_size bytes; a tail shorter than a block is left out.
/// The references (two bytes a block) are malloc'd, and memb_init clears the region. Returns 0, or -1
/// when base or block_size is not a multiple of align, or the region holds no block.
///
/// @param pool The pool to initialise.
/// @param base Start of the VRAM region to carve into blocks.
/// @param size Total bytes of the region.
/// @param block_size Bytes per block; must be a multiple of align.
/// @param align Alignment required for base and block_size.
/// @return 0 on success, -1 when base or block_size is not a multiple of align, or the region holds no block.
///
/// ### Example
/// @code{.c}
/// vdp1_vram_partitions_t parts;
/// vdp1_vram_partitions_get(&parts);
/// vram_pool_t pool;
/// // blocks of 128 bytes, at the VDP1's character addresses' 8 bytes
/// if (vram_pool_init(&pool, parts.texture_base, parts.texture_size, 128, 8) != 0) {
/// 	// the base or the block is not a multiple of the alignment
/// }
/// @endcode
int vram_pool_init(vram_pool_t *pool, void *base, uint32_t size, uint32_t block_size,
    uint32_t align);

/// Frees the references; the region's contents stay as they are.
///
/// @param pool The pool to tear down; frees the references, the region's contents stay.
///
/// ### Example
/// @code{.c}
/// extern vram_pool_t pool; // from vram_pool_init
/// vram_pool_deinit(&pool); // its references freed
/// @endcode
void vram_pool_deinit(vram_pool_t *pool);

/// Places size bytes, rounded up to whole blocks, at the start of a free run long enough. NULL when
/// there is none (or size is 0), with fail (if not NULL) saying why.
///
/// @param pool The pool to allocate from.
/// @param size Bytes to place, rounded up to whole blocks; 0 returns NULL.
/// @param fail Where to write why the allocation failed, or NULL to skip.
/// @return Pointer to the allocated block, NULL when no free run is large enough.
///
/// ### Example
/// @code{.c}
/// extern vram_pool_t pool; // from vram_pool_init
/// vram_pool_fail_t fail;
/// void *chars = vram_pool_alloc(&pool, 256, &fail);
/// if (chars == NULL) {
/// 	// fail says why
/// }
/// @endcode
void *vram_pool_alloc(vram_pool_t *pool, uint32_t size, vram_pool_fail_t *fail);

/// Frees what vram_pool_alloc returned at addr. -1 for an address outside the region or inside a run
/// that is not its first block (memb_free's rule), and nothing changes.
///
/// @param pool The pool the address came from.
/// @param addr Pointer returned by vram_pool_alloc; must be the start of a block.
/// @return 0 on success, -1 for an address outside the region or inside a run that is not its first block.
///
/// ### Example
/// @code{.c}
/// extern vram_pool_t pool; // from vram_pool_init
/// void *chars = vram_pool_alloc(&pool, 128, NULL);
/// if (chars != NULL) {
/// 	vram_pool_free(&pool, chars);
/// }
/// @endcode
int vram_pool_free(vram_pool_t *pool, void *addr);

/// Bytes free in all, and the longest free run, in bytes.
///
/// @param pool The pool to query.
/// @return Total bytes free across all free blocks.
///
/// ### Example
/// @code{.c}
/// extern const vram_pool_t pool; // from vram_pool_init
/// uint32_t free_bytes = vram_pool_free_get(&pool);
/// @endcode
uint32_t vram_pool_free_get(const vram_pool_t *pool);
/**
 * Returns the size in bytes of the longest contiguous free run in the pool.
 *
 * @param pool The pool to query.
 *
 * @return The largest free run in bytes.
 *
 * ### Example
 * @code{.c}
 * extern vram_pool_t pool; // from vram_pool_init
 * uint32_t max = vram_pool_largest_get(&pool);
 * @endcode
 */
uint32_t vram_pool_largest_get(const vram_pool_t *pool);

__END_DECLS

#endif /* !_LAYER2D_VRAM_POOL_H_ */
