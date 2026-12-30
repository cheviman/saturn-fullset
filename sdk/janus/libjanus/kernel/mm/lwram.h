/**
 *    Name:         lwram.h
 *    Description:  Low work RAM's allocator (#39): malloc's four calls for the 1 MB at 0x00200000, a heap of its
 *                  own beside malloc's in high work RAM.
 *    Version:      0.3.2
 *    Created:      25-11-2026
 *    Modified:     30-12-2026 (0.3.2: errno ENOMEM, #1231);
 *                  18-12-2026 (0.3.1: an example for every function, #44);
 *                  07-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_KERNEL_MM_LWRAM_H_
#define _JANUS_KERNEL_MM_LWRAM_H_

/// @file
/// @brief The low work RAM allocator: malloc, memalign, realloc and free for the 1 MB at 0x00200000.

#include <stdbool.h>
#include <stddef.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/// @defgroup MM_LWRAM Low work RAM's allocator
/// @{

// Low work RAM is the console's second MB of work RAM (map.h's LWRAM and LWRAM_SIZE). Nothing of Janus uses it,
// and malloc stays in high work RAM: memory comes from here only when a program asks for it with these calls.
// The SCU's DMA doesn't reach low work RAM (#110): a block that a DMA reads or writes comes from malloc.
//
// The heap is a TLSF pool over the whole MB, as malloc's is over high work RAM from the program's end, made on
// the first call. A program with sections of its own in low work RAM (saturn_add_disc's LOW_WORK_RAM, #502) has
// them at its start, and the heap starts after them (janus.x's ___lwram_end); below, LWRAM(0) is that start. So a program that calls them gives low work RAM to the heap and places nothing there by
// address; one that never calls them finds low work RAM as the BIOS left it.
//
// When a CPU's stack top is in low work RAM (IP_MASTER_STACK_ADDR or IP_SLAVE_STACK_ADDR there, as the cJSON
// discs put the master's, #194), the heap is the part below that stack's end (its top less IP_*_STACK_SIZE,
// cpu_dual_master_stack_end_get), from LWRAM(0): the pool's headers are never written over the stack (#218). With
// both stacks there, below the lower end. When nothing is left below it for TLSF's control and one block (a stack
// of the whole MB, as the cJSON discs', or one whose end is at LWRAM(0)), there is no heap: every call gives NULL
// and lwram_heap_present gives false. What is above a stack is not the heap's. A NULL for lack of memory, from a full
// heap or none, sets errno to ENOMEM (#1231).
//
// Like malloc's, the heap has no lock: one CPU calls it at a time. A block's address is in the cached partition;
// the other CPU reads what this one wrote through LWRAM_UNCACHED's, since an SH-2's cache doesn't see the other
// CPU's writes (SH7604 hardware manual, p.219).

/// @brief A block of @p n bytes from low work RAM, 4-aligned (TLSF's alignment on a 32-bit CPU), or NULL when
/// no block that big is free or there is no heap.
/// @param n Size in bytes of the block to allocate.
/// @return Pointer to the allocated block, or NULL if no block that big is free or there is no heap.
///
/// ### Example
/// @code{.c}
/// uint32_t *table = lwram_malloc(1024);
/// if (table != NULL) {
/// 	table[0] = 42;
/// }
/// @endcode
extern void *lwram_malloc(size_t n);

/// @brief A block of @p n bytes from low work RAM whose address is a multiple of @p align (a power of 2), or NULL.
/// @param align Alignment in bytes, a power of 2.
/// @param n Size in bytes of the block to allocate.
/// @return Pointer to the allocated block, or NULL on failure or when there is no heap.
///
/// ### Example
/// @code{.c}
/// uint32_t *table = lwram_memalign(32, 2048);
/// if (table != NULL) {
/// 	table[0] = 42;
/// }
/// @endcode
extern void *lwram_memalign(size_t align, size_t n);

/// @brief @p old resized to @p n bytes, its bytes kept up to the smaller size, maybe moved; NULL leaves @p old as
/// it was. @p old NULL is lwram_malloc.
/// @param old Pointer to a previously allocated block, or NULL to allocate a new one.
/// @param n New size in bytes.
/// @return Pointer to the resized block, or NULL on failure or when there is no heap.
///
/// ### Example
/// @code{.c}
/// uint32_t *table = lwram_malloc(512);
/// uint32_t *bigger = lwram_realloc(table, 2048);
/// if (bigger != NULL) {
/// 	table = bigger; // the old block is the new one's now
/// }
/// @endcode
extern void *lwram_realloc(void *old, size_t n);

/// @brief Gives back a block from lwram_malloc, lwram_memalign or lwram_realloc. NULL does nothing.
/// @param addr Pointer to a block returned by lwram_malloc, lwram_memalign or lwram_realloc.
///
/// ### Example
/// @code{.c}
/// void *block = lwram_malloc(256);
/// if (block == NULL)
/// 	return;
/// lwram_free(block);
/// @endcode
extern void lwram_free(void *addr);

/// @brief Whether low work RAM has a heap: false when a stack there leaves too little below its end. Makes the
/// heap when it can.
/// @return true if low work RAM has a heap, false if a stack there leaves too little below its end.
///
/// ### Example
/// @code{.c}
/// if (lwram_heap_present()) {
/// 	void *block = lwram_malloc(128);
/// }
/// @endcode
extern bool lwram_heap_present(void);

/// @}

__END_DECLS

#endif /* _JANUS_KERNEL_MM_LWRAM_H_ */
