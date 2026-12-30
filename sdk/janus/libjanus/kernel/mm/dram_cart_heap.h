/**
 *    Name:         dram_cart_heap.h
 *    Description:  The RAM cartridge's allocator (#388): malloc's four calls for the cartridge dram_cart_init found,
 *                  a heap of its own as low work RAM's is (mm/lwram.h).
 *    Version:      0.2.1
 *    Created:      02-12-2026
 *    Modified:     30-12-2026 (0.2.1: errno ENOMEM, #1231);
 *                  26-12-2026 (0.2.0: dram_cart_heap_saroo_add, #1062);
 *                  18-12-2026 (0.1.1: an example for every function, #44);
 *                  02-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_KERNEL_MM_DRAM_CART_HEAP_H_
#define _JANUS_KERNEL_MM_DRAM_CART_HEAP_H_

/// @file
/// @brief The RAM cartridge's allocator: malloc's four calls over the cartridge's DRAM, a TLSF pool
/// created on the first call after dram_cart_init finds a cartridge.

#include <stdbool.h>
#include <stddef.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/// @defgroup MM_DRAM_CART The RAM cartridge's allocator
/// @{

// The heap is a TLSF pool over the whole cartridge, from dram_cart_area_get for dram_cart_size_get's bytes (1 or 4
// MB), made on the first call once dram_cart_init found a cartridge. Before that, or with none, every call gives
// NULL and dram_cart_heap_present gives false. A NULL for lack of memory, from a full heap or none, sets errno to
// ENOMEM (#1231). So a program that calls them gives the cartridge to the heap and
// places nothing there by address; one that never calls them finds it as dram_cart_init left it. Its blocks are in
// mm_stats_walk, as MM_STATS_TYPE_DRAM_CART. dram_cart_heap_saroo_add, called before any of them, makes it larger on a
// SAROO (#1062).
//
// The addresses are dram_cart_area_get's, in the cache-through partition: the cartridge is on the A-bus, and
// whether its reads may be cached isn't something this heap decides. Like malloc's, the heap has no lock: one CPU
// calls it at a time.

/// @brief A block of @p n bytes from the cartridge, 4-aligned (TLSF's alignment on a 32-bit CPU), or NULL when no
/// block that big is free or there is no heap.
/// @param n Number of bytes to allocate from the cartridge.
/// @return A 4-aligned block of @p n bytes, or NULL when none is free or no heap exists.
///
/// ### Example
/// @code{.c}
/// void *buf = dram_cart_malloc(1024);
/// if (buf != NULL) {
/// 	// use buf
/// 	dram_cart_free(buf);
/// }
/// @endcode
extern void *dram_cart_malloc(size_t n);

/// @brief A block of @p n bytes from the cartridge whose address is a multiple of @p align (a power of 2), or NULL.
/// @param align Alignment in bytes, a power of 2.
/// @param n Number of bytes to allocate from the cartridge.
/// @return A block of @p n bytes aligned to @p align, or NULL on failure.
///
/// ### Example
/// @code{.c}
/// void *aligned = dram_cart_memalign(16, 256);
/// if (aligned != NULL) {
/// 	// use aligned
/// 	dram_cart_free(aligned);
/// }
/// @endcode
extern void *dram_cart_memalign(size_t align, size_t n);

/// @brief @p old resized to @p n bytes, its bytes kept up to the smaller size, maybe moved; NULL leaves @p old as
/// it was. @p old NULL is dram_cart_malloc.
/// @param old Pointer to a block from dram_cart_malloc, dram_cart_memalign or dram_cart_realloc.
/// @param n New size in bytes.
/// @return The resized block, or NULL leaving @p old unchanged.
///
/// ### Example
/// @code{.c}
/// void *block = dram_cart_malloc(128);
/// void *grown = dram_cart_realloc(block, 512);
/// if (grown != NULL) {
/// 	block = grown; // the old block is the new one's now
/// }
/// @endcode
extern void *dram_cart_realloc(void *old, size_t n);

/// @brief Gives back a block from dram_cart_malloc, dram_cart_memalign or dram_cart_realloc. NULL does nothing.
/// @param addr Pointer to a block to give back, or NULL to do nothing.
///
/// ### Example
/// @code{.c}
/// void *buf = dram_cart_malloc(64);
/// if (buf != NULL) {
/// 	// use buf
/// 	dram_cart_free(buf);
/// }
/// @endcode
extern void dram_cart_free(void *addr);

/// @brief Whether the cartridge has a heap: false until dram_cart_init found one. Makes the heap when it can.
/// @return true when the cartridge has a heap, false until dram_cart_init found one.
///
/// ### Example
/// @code{.c}
/// if (dram_cart_heap_present()) {
/// 	void *data = dram_cart_malloc(4096);
/// 	if (data != NULL) {
/// 		// use data
/// 		dram_cart_free(data);
/// 	}
/// }
/// @endcode
extern bool dram_cart_heap_present(void);

/// @brief Makes the heap with the SAROO's 8 MB in it (#1062): 12 MB in one range beside its 4 MB cartridge, so a block
/// may be larger than 4 MB. Beside a 1 MB cartridge, or none, the heap is the 8 MB alone.
/// @details It is the program's choice, and never the heap's: one whose data only fits with it runs on a SAROO alone.
/// Called once, after dram_cart_init and before the heap's first call; a heap already made stays as it is, and a debug
/// build stops on an assert. When it gives false nothing has changed, and the next call makes the heap over the
/// cartridge as always.
/// @return true when the heap has the SAROO's RAM; false with no SAROO, or when saroo_ram_init doesn't find it there.
/// @chip SAROO (ID register, SDRAM), SCU (ASR0, AREF)
///
/// ### Example
/// @code{.c}
/// dram_cart_init();
/// const size_t tracks = dram_cart_heap_saroo_add() ? 24 : 8; // 12 MB, or the cartridge's
/// if (dram_cart_heap_present()) {
/// 	void *music = dram_cart_malloc(tracks * 0x40000);
/// }
/// @endcode
extern bool dram_cart_heap_saroo_add(void);

/// @}

__END_DECLS

#endif /* _JANUS_KERNEL_MM_DRAM_CART_HEAP_H_ */
