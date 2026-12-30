#ifndef _JANUS_KERNEL_MM_TLSF_H_
#define _JANUS_KERNEL_MM_TLSF_H_

/// @file
/// @brief Declares the TLSF (Two Level Segregated Fit) memory allocator: pool creation, allocation, and
/// debugging.

/* Two Level Segregated Fit memory allocator, version 3.1.
 *
 * Written by Matthew Conte
 *      http://tlsf.baisoku.org
 *
 * Based on the original documentation by Miguel Masmano:
 *      http://www.gii.upv.es/tlsf/main/docs
 *
 * This implementation was written to the specification
 * of the document, therefore no GPL restrictions apply.
 *
 * Copyright (c) 2006-2016, Matthew Conte
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *     * Redistributions of source code must retain the above copyright
 *       notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above copyright
 *       notice, this list of conditions and the following disclaimer in the
 *       documentation and/or other materials provided with the distribution.
 *     * Neither the name of the copyright holder nor the
 *       names of its contributors may be used to endorse or promote products
 *       derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL MATTHEW CONTE BE LIABLE FOR ANY
 * DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 * ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>

#include <stddef.h>

/* The functions' names in the libraries: Janus's own (#932). A program that brings the same allocator, as SaturnRingLib
 * does (its modules/tlsf, mattconte's 3.1, whose pool functions are named otherwise), defines tlsf_malloc and the
 * rest itself, and the link stopped on both. A program that includes this header calls them by the names below. */
/// @cond
#define tlsf_create         __janus_tlsf_create
#define tlsf_pool_create    __janus_tlsf_pool_create
#define tlsf_destroy        __janus_tlsf_destroy
#define tlsf_pool_get       __janus_tlsf_pool_get
#define tlsf_pool_add       __janus_tlsf_pool_add
#define tlsf_pool_remove    __janus_tlsf_pool_remove
#define tlsf_malloc         __janus_tlsf_malloc
#define tlsf_memalign       __janus_tlsf_memalign
#define tlsf_no_memory      __janus_tlsf_no_memory
#define tlsf_realloc        __janus_tlsf_realloc
#define tlsf_free           __janus_tlsf_free
#define tlsf_block_size     __janus_tlsf_block_size
#define tlsf_size           __janus_tlsf_size
#define tlsf_align_size     __janus_tlsf_align_size
#define tlsf_block_size_min __janus_tlsf_block_size_min
#define tlsf_block_size_max __janus_tlsf_block_size_max
#define tlsf_pool_overhead  __janus_tlsf_pool_overhead
#define tlsf_alloc_overhead __janus_tlsf_alloc_overhead
#define tlsf_pool_walk      __janus_tlsf_pool_walk
#define tlsf_check          __janus_tlsf_check
#define tlsf_pool_check     __janus_tlsf_pool_check
/// @endcond

__BEGIN_DECLS

/* tlsf_t: a TLSF structure. Can contain 1 to N pools */
/* pool_t: a block of memory that TLSF can manage */
/// @brief Opaque handle to a TLSF allocator instance, which can manage one or more memory pools.
typedef void *tlsf_t;
/// @brief Opaque handle to a single memory pool managed by a TLSF allocator.
typedef void *tlsf_pool_t;

/* Create/destroy a memory pool */
/// @brief Initializes a TLSF control structure in the given memory without adding any pool.
/// @param mem Pointer to memory aligned to tlsf_align_size(), at least tlsf_size() bytes.
/// @return The new TLSF handle, or NULL if memory is not properly aligned.
///
/// ### Example
/// @code{.c}
/// char buf[4096];
/// tlsf_t tlsf = tlsf_create(buf);
/// (void)tlsf;
/// @endcode
extern tlsf_t tlsf_create(void *mem);
/// @brief Creates a TLSF allocator and adds a single pool covering the given memory region.
/// @param mem Start of the memory region to manage.
/// @param bytes Total size of the region including the control structure overhead.
/// @return The new TLSF handle, or NULL on failure.
///
/// ### Example
/// @code{.c}
/// char buf[4096];
/// tlsf_t tlsf = tlsf_pool_create(buf, sizeof(buf));
/// (void)tlsf;
/// @endcode
extern tlsf_t tlsf_pool_create(void *mem, size_t bytes);
/// @brief Destroys a TLSF allocator; does nothing, as nothing was allocated for it.
/// @param tlsf The TLSF handle to destroy.
///
/// ### Example
/// @code{.c}
/// char buf[4096];
/// tlsf_t tlsf = tlsf_pool_create(buf, sizeof(buf));
/// tlsf_destroy(tlsf);
/// @endcode
extern void tlsf_destroy(tlsf_t tlsf);
/// @brief Returns the first pool associated with a TLSF allocator.
/// @param tlsf The TLSF handle.
/// @return The pool, which starts right after the control structure.
///
/// ### Example
/// @code{.c}
/// char buf[4096];
/// tlsf_t tlsf = tlsf_pool_create(buf, sizeof(buf));
/// tlsf_pool_t pool = tlsf_pool_get(tlsf);
/// (void)pool;
/// @endcode
extern tlsf_pool_t tlsf_pool_get(tlsf_t tlsf);

/* Add/remove memory pools */
/// @brief Adds a new memory pool to an existing TLSF allocator.
/// @param tlsf The TLSF handle.
/// @param mem Start of the memory region, aligned to tlsf_align_size().
/// @param bytes Total size of the region.
/// @return The new pool handle, or NULL if alignment or size constraints are not met.
///
/// ### Example
/// @code{.c}
/// char buf[4096];
/// char area[2048];
/// tlsf_t tlsf = tlsf_pool_create(buf, sizeof(buf));
/// tlsf_pool_t p = tlsf_pool_add(tlsf, area, sizeof(area));
/// (void)p;
/// @endcode
extern tlsf_pool_t tlsf_pool_add(tlsf_t tlsf, void *mem, size_t bytes);
/// @brief Takes a pool's free block out of a TLSF allocator; the pool must hold no allocation.
/// @param tlsf The TLSF handle.
/// @param pool The pool handle to remove.
///
/// ### Example
/// @code{.c}
/// char buf[4096];
/// tlsf_t tlsf = tlsf_pool_create(buf, sizeof(buf));
/// tlsf_pool_t pool = tlsf_pool_get(tlsf);
/// tlsf_pool_remove(tlsf, pool);
/// @endcode
extern void tlsf_pool_remove(tlsf_t tlsf, tlsf_pool_t pool);

/* malloc/memalign/realloc/free replacements */
/// @brief Allocates a block of at least the given size from the TLSF heap.
/// @param tlsf The TLSF handle.
/// @param bytes Minimum number of bytes to allocate.
/// @return Pointer to the allocated block, or NULL if allocation fails.
///
/// ### Example
/// @code{.c}
/// char buf[4096];
/// tlsf_t tlsf = tlsf_pool_create(buf, sizeof(buf));
/// void *ptr = tlsf_malloc(tlsf, 128);
/// (void)ptr;
/// @endcode
extern void *tlsf_malloc(tlsf_t tlsf, size_t bytes);
/// @brief Allocates a block of at least the given size with the specified alignment.
/// @param tlsf The TLSF handle.
/// @param align Desired memory alignment in bytes.
/// @param bytes Minimum number of bytes to allocate.
/// @return Pointer to the aligned allocation, or NULL on failure.
///
/// ### Example
/// @code{.c}
/// char buf[4096];
/// tlsf_t tlsf = tlsf_pool_create(buf, sizeof(buf));
/// void *ptr = tlsf_memalign(tlsf, 16, 256);
/// (void)ptr;
/// @endcode
extern void *tlsf_memalign(tlsf_t tlsf, size_t align, size_t bytes);
/// @brief Resizes a previously allocated block, possibly moving it to a new location.
/// @param tlsf The TLSF handle.
/// @param ptr Pointer to the existing allocation, or NULL to allocate fresh.
/// @param size New size in bytes; zero frees the block.
/// @return Pointer to the resized block, or NULL on failure.
///
/// ### Example
/// @code{.c}
/// char buf[4096];
/// tlsf_t tlsf = tlsf_pool_create(buf, sizeof(buf));
/// void *ptr = tlsf_malloc(tlsf, 128);
/// void *p = tlsf_realloc(tlsf, ptr, 512);
/// (void)p;
/// @endcode
extern void *tlsf_realloc(tlsf_t tlsf, void *ptr, size_t size);
/// @brief Frees a previously allocated block back to the TLSF heap.
/// @param tlsf The TLSF handle.
/// @param ptr Pointer to the block to free; NULL is ignored.
///
/// ### Example
/// @code{.c}
/// char buf[4096];
/// tlsf_t tlsf = tlsf_pool_create(buf, sizeof(buf));
/// void *ptr = tlsf_malloc(tlsf, 128);
/// tlsf_free(tlsf, ptr);
/// @endcode
extern void tlsf_free(tlsf_t tlsf, void *ptr);

/* Returns internal block size, not original request size */
/// @brief Returns the internal block size of an allocated pointer, not the original request size.
/// @param ptr Pointer to an allocated block.
/// @return The block size in bytes, or 0 if ptr is NULL.
///
/// ### Example
/// @code{.c}
/// char buf[4096];
/// tlsf_t tlsf = tlsf_pool_create(buf, sizeof(buf));
/// void *ptr = tlsf_malloc(tlsf, 128);
/// size_t sz = tlsf_block_size(ptr);
/// (void)sz;
/// @endcode
extern size_t tlsf_block_size(void *ptr);

/* Overheads/limits of internal structures */
/// @brief Returns the size of the TLSF control structure in bytes.
/// @return sizeof(control_t) in bytes.
///
/// ### Example
/// @code{.c}
/// size_t hdr = tlsf_size();
/// (void)hdr;
/// @endcode
extern size_t tlsf_size(void);
/// @brief Returns the required alignment for TLSF-managed memory.
/// @return The alignment value ALIGN_SIZE in bytes.
///
/// ### Example
/// @code{.c}
/// size_t a = tlsf_align_size();
/// (void)a;
/// @endcode
extern size_t tlsf_align_size(void);
/// @brief Returns the minimum allocatable block size in bytes.
/// @return The smallest block size TLSF can allocate.
///
/// ### Example
/// @code{.c}
/// size_t min = tlsf_block_size_min();
/// (void)min;
/// @endcode
extern size_t tlsf_block_size_min(void);
/// @brief Returns the maximum allocatable block size in bytes.
/// @return The largest single block TLSF can manage.
///
/// ### Example
/// @code{.c}
/// size_t max = tlsf_block_size_max();
/// (void)max;
/// @endcode
extern size_t tlsf_block_size_max(void);
/// @brief Returns the overhead of the TLSF structures in a pool passed to tlsf_pool_add.
/// @return Two block header overheads (free block plus sentinel block).
///
/// ### Example
/// @code{.c}
/// size_t ov = tlsf_pool_overhead();
/// (void)ov;
/// @endcode
extern size_t tlsf_pool_overhead(void);
/// @brief Returns the per-allocation overhead added to each block header.
/// @return The block header overhead in bytes.
///
/// ### Example
/// @code{.c}
/// size_t ov = tlsf_alloc_overhead();
/// (void)ov;
/// @endcode
extern size_t tlsf_alloc_overhead(void);

/// @cond
// The NULL of a heap with no memory for size bytes, with errno ENOMEM when size is not 0: what the heaps give back
// when they can't, and what Janus's own heaps give when there is none (tlsf.c, #1231).
extern void *tlsf_no_memory(size_t size);
/// @endcond

/* Debugging */
/// @brief Callback type for walking blocks in a TLSF pool.
/// @param ptr Pointer to the block's user data area.
/// @param size The block size in bytes.
/// @param used Nonzero if the block is currently allocated.
/// @param user Caller-supplied context pointer passed to tlsf_pool_walk.
typedef void (*tlsf_walker_t)(void *ptr, size_t size, int used, void *user);

/// @brief Iterates over all blocks in a TLSF pool, calling the walker for each.
/// @param pool The pool to walk.
/// @param walker Callback for each block; NULL uses a default that does nothing.
/// @param user Context pointer forwarded to the walker.
///
/// ### Example
/// @code{.c}
/// char buf[4096];
/// tlsf_t tlsf = tlsf_pool_create(buf, sizeof(buf));
/// tlsf_pool_t pool = tlsf_pool_get(tlsf);
/// tlsf_pool_walk(pool, NULL, NULL);
/// @endcode
extern void tlsf_pool_walk(tlsf_pool_t pool, tlsf_walker_t walker, void *user);
/* Returns nonzero if any internal consistency check fails */
/// @brief Checks the internal consistency of a TLSF allocator's free lists and bitmaps.
/// @param tlsf The TLSF handle to check.
/// @return Zero if consistent, nonzero if any integrity check fails.
///
/// ### Example
/// @code{.c}
/// char buf[4096];
/// tlsf_t tlsf = tlsf_pool_create(buf, sizeof(buf));
/// int ok = tlsf_check(tlsf);
/// (void)ok;
/// @endcode
extern int tlsf_check(tlsf_t tlsf);
/// @brief Checks the physical integrity of blocks within a single TLSF pool.
/// @param pool The pool to check.
/// @return Zero if consistent, nonzero if any integrity check fails.
///
/// ### Example
/// @code{.c}
/// char buf[4096];
/// tlsf_t tlsf = tlsf_pool_create(buf, sizeof(buf));
/// tlsf_pool_t pool = tlsf_pool_get(tlsf);
/// int ok = tlsf_pool_check(pool);
/// (void)ok;
/// @endcode
extern int tlsf_pool_check(tlsf_pool_t pool);

__END_DECLS

#endif /* !_JANUS_KERNEL_MM_TLSF_H_ */
