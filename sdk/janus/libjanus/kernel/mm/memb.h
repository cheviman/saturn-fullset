/*-
 * Copyright (c) 2004 Swedish Institute of Computer Science.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 *    1. Redistributions of source code must retain the above copyright
 *       notice, this list of conditions and the following disclaimer.
 *    2. Redistributions in binary form must reproduce the above copyright
 *       notice, this list of conditions and the following disclaimer in the
 *       documentation and/or other materials provided with the distribution.
 *    3. Neither the name of the Institute nor the names of its contributors
 *       may be used to endorse or promote products derived from this software
 *       without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE INSTITUTE AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE INSTITUTE OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#ifndef _JANUS_KERNEL_MM_MEMB_H_
#define _JANUS_KERNEL_MM_MEMB_H_

/// @file
/// @brief Fixed-size block memory pools (MEMB): unit-block and contiguous allocation, free, and
/// queries.

#include <sys/cdefs.h>

#include <assert.h>
#include <stddef.h> /* size_t, for memb_t's size: memb-internal.c includes this header first (#121) */
#include <stdint.h>
#include <stdbool.h>

__BEGIN_DECLS

/*
 * Statically declare a block pool.
 */
/// @brief Statically declares a block pool: the reference array, the backing memory, and a memb_t.
/// @param name The identifier for the pool.
/// @param structure The element type of the backing memory array.
/// @param count Number of unit blocks; a value <= 0 yields 1 block.
/// @param align Byte alignment for the backing memory; a value <= 0 yields 4.
#define MEMB(name, structure, count, align)                                    \
static struct memb_ref                                                         \
    __CONCAT(name, _memb_ref)[((count) <= 0) ? 1 : (count)];                   \
                                                                               \
static __aligned(((align) <= 0) ? 4 : (align))                                 \
    structure __CONCAT1(name, _memb_mem)[((count) <= 0) ? 1 : (count)];        \
                                                                               \
static memb_t name = {                                                         \
    MEMB_TYPE_STATIC,                                                          \
    sizeof(structure),                                                         \
    ((count) <= 0) ? 1 : (count),                                              \
    &__CONCAT(name, _memb_ref)[0],                                             \
    0,                                                                         \
    0,                                                                         \
    (void *)&__CONCAT(name, _memb_mem)[0],                                     \
    NULL                                                                       \
}

/// @brief Reference entry for one block in a MEMB; typedef memb_ref_t.
typedef struct memb_ref {
    /// @brief 0 when free; 1 for a single allocation; N for the first block of a run of N;
    /// MEMB_REF_TAIL for blocks past the first in a contiguous run.
    uint16_t count;
} __packed memb_ref_t;

/// @brief How a MEMB's backing memory is managed; typedef memb_type_t.
typedef enum memb_type {
    /// @brief Statically allocated pool; memb_memb_free does nothing.
    MEMB_TYPE_STATIC,
    /// @brief Pool memory is malloc'd; memb_memb_free calls free on the pool.
    MEMB_TYPE_DYNAMIC,
    /// @brief Reference array is malloc'd; memb_memb_free calls free on the refs.
    MEMB_TYPE_SET
} memb_type_t;

/// @brief Block pool descriptor; typedef memb_t.
typedef struct memb {
    /// @brief How the pool's memory is managed (static, dynamic, or set).
    memb_type_t type;     /* Type of MEMB */
    /// @brief Size in bytes of a single unit block.
    size_t size;          /* Size (in bytes) of a unit block */
    /// @brief Total number of unit blocks in the pool.
    uint32_t count;       /* Number of unit blocks in the block pool */
    /// @brief Pointer to the reference array, one entry per unit block.
    memb_ref_t *refs;     /* Reference array */
    /// @brief Index of the next block to scan during allocation.
    uint32_t next_index;  /* Index to next unreferenced block */
    /// @brief Number of currently allocated unit blocks.
    uint32_t alloc_count; /* Number of allocated unit blocks */
    /// @brief Pointer to the pool's backing memory.
    void *pool;

    /// @brief Free function used by memb_memb_free; NULL for static pools.
    void (*free)(void *p);
} memb_t;

/// @brief Resets a block pool: clears all references and zeroes the backing memory.
/// @details The pool's type, size, count, refs, and pool fields must already be set.
/// @param memb Pointer to the block pool to initialize.
///
/// ### Example
/// @code{.c}
/// MEMB(my_pool, char, 16, 4);
/// memb_init(&my_pool);
/// @endcode
void memb_init(memb_t *memb);
/// @brief Initializes a MEMB with malloc'd references over caller-supplied pool memory.
/// @details Sets type to MEMB_TYPE_SET; frees the refs with memb_memb_free.
/// @param memb Pointer to the block pool.
/// @param pool Pointer to the backing memory.
/// @param block_count Number of unit blocks.
/// @param block_size Size in bytes of each unit block.
/// @return 0 on success.
///
/// ### Example
/// @code{.c}
/// memb_t pool;
/// char mem[64];
/// memb_memb_init(&pool, mem, 8, 8);
/// @endcode
int memb_memb_init(memb_t *memb, void *pool, uint32_t block_count,
  uint32_t block_size);
/// @brief Initializes a MEMB, allocating pool memory and references with malloc/memalign.
/// @param memb Pointer to the block pool.
/// @param block_count Number of unit blocks.
/// @param block_size Size in bytes of each unit block.
/// @param align Byte alignment for the pool memory.
/// @return 0 on success.
///
/// ### Example
/// @code{.c}
/// memb_t pool;
/// memb_memb_alloc(&pool, 16, 32, 4);
/// @endcode
int memb_memb_alloc(memb_t *memb, uint32_t block_count, uint32_t block_size,
  uint32_t align);
/// @brief Frees a MEMB's resources according to its type.
/// @details STATIC does nothing; DYNAMIC frees pool; SET frees refs.
/// @param memb Pointer to the block pool.
///
/// ### Example
/// @code{.c}
/// memb_t pool;
/// memb_memb_alloc(&pool, 4, 16, 4);
/// memb_memb_free(&pool);
/// @endcode
void memb_memb_free(memb_t *memb);

/// @brief Allocates a single unit block from the pool.
/// @details Scans from next_index for a free block; returns NULL when full.
/// @param memb Pointer to the block pool.
/// @return Pointer to the block, or NULL if no free block exists.
///
/// ### Example
/// @code{.c}
/// MEMB(my_pool, char, 16, 4);
/// memb_init(&my_pool);
/// void *blk = memb_alloc(&my_pool);
/// @endcode
void *memb_alloc(memb_t *memb);
/// @brief Allocates a contiguous run of blocks from the pool.
/// @details Delegates to memb_alloc when count is 1. Asserts count is nonzero and less than
/// MEMB_REF_TAIL.
/// @param memb Pointer to the block pool.
/// @param count Number of contiguous blocks to allocate.
/// @return Pointer to the first block, or NULL if no run is available.
///
/// ### Example
/// @code{.c}
/// MEMB(my_pool, char, 16, 4);
/// memb_init(&my_pool);
/// void *run = memb_contiguous_alloc(&my_pool, 4);
/// @endcode
void *memb_contiguous_alloc(memb_t *memb, uint32_t count);
/// @brief Frees a unit block or a contiguous run by the address of its first block.
/// @details Returns -1 if addr is out of bounds or points inside a run but is not its first block.
/// @param memb Pointer to the block pool.
/// @param addr Address of the block to free.
/// @return 0 on success, -1 on error.
///
/// ### Example
/// @code{.c}
/// MEMB(my_pool, char, 16, 4);
/// memb_init(&my_pool);
/// void *blk = memb_alloc(&my_pool);
/// memb_free(&my_pool, blk);
/// @endcode
int memb_free(memb_t *memb, void *addr);

/// @brief Returns the size in bytes of a single unit block.
/// @param memb Pointer to the block pool.
/// @return Block size in bytes.
///
/// ### Example
/// @code{.c}
/// MEMB(my_pool, char, 16, 4);
/// uint32_t sz = memb_size_get(&my_pool);
/// @endcode
uint32_t memb_size_get(const memb_t *memb);
/// @brief Returns the total number of unit blocks in the pool.
/// @param memb Pointer to the block pool.
/// @return Total block count.
///
/// ### Example
/// @code{.c}
/// MEMB(my_pool, char, 16, 4);
/// uint32_t cap = memb_capacity_count_get(&my_pool);
/// @endcode
uint32_t memb_capacity_count_get(const memb_t *memb);
/// @brief Returns the number of currently allocated unit blocks.
/// @param memb Pointer to the block pool.
/// @return Count of allocated blocks.
///
/// ### Example
/// @code{.c}
/// MEMB(my_pool, char, 16, 4);
/// memb_init(&my_pool);
/// uint32_t used = memb_allocated_count_get(&my_pool);
/// @endcode
uint32_t memb_allocated_count_get(const memb_t *memb);

/// @brief Checks whether an address falls within the pool's backing memory.
/// @param memb Pointer to the block pool.
/// @param addr Address to test.
/// @return true if addr is within bounds, false otherwise.
///
/// ### Example
/// @code{.c}
/// MEMB(my_pool, char, 16, 4);
/// bool ok = memb_bounds(&my_pool, my_pool.pool);
/// @endcode
bool memb_bounds(memb_t *memb, const void *addr);

__END_DECLS

#endif /* _JANUS_KERNEL_MM_MEMB_H_ */
