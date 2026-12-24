#ifndef _JANUS_KERNEL_MM_MM_STATS_H_
#define _JANUS_KERNEL_MM_MM_STATS_H_

/// @file
/// @brief Declares memory-pool statistics types, the walk-entry structure, and the walk function.

#include <sys/cdefs.h>

#include <stdint.h>
#include <stdbool.h>

__BEGIN_DECLS

/// @brief Which heap a walk entry's block belongs to.
typedef enum mm_stats_type {
    /// @brief Janus's own heap: none since #1025, so a walk of it gives no block.
    MM_STATS_TYPE_JANUS,
    /// @brief The program's heap, the one malloc and free use.
    MM_STATS_TYPE_USER,
    /* Low work RAM's heap, mm/lwram.h (#39) */
    /// @brief The low work RAM heap (lwram.c).
    MM_STATS_TYPE_LWRAM,
    /* The RAM cartridge's heap, mm/dram_cart_heap.h (#388) */
    /// @brief The RAM cartridge heap (dram_cart_heap.c).
    MM_STATS_TYPE_DRAM_CART
} mm_stats_type_t;

/// @brief Describes one allocation block passed to a walker callback.
typedef struct mm_stats_walk_entry {
    /* Pool */
    /// @brief Which pool the block belongs to.
    mm_stats_type_t pool_type;
    /// @brief Base address of the pool containing this block.
    uintptr_t pool_address;
    /// @brief Total size of the pool in bytes.
    size_t pool_size;

    /* Per allocation entry */
    /// @brief True if the allocation is currently in use (not freed).
    bool used; /* If the allocation is freed */
    /// @brief Address of the allocation block.
    uintptr_t address;
    /// @brief Size of the allocation block in bytes.
    size_t size;

    /* User defined work pointer */
    /// @brief Caller-supplied opaque pointer forwarded from mm_stats_walk.
    void *work;
} mm_stats_walk_entry_t;

/// @brief Callback invoked once per allocation block during a walk.
typedef void (*mm_stats_walker_t)(const mm_stats_walk_entry_t *walk_entry);

/// @brief Walks all memory pools and calls walker for each allocation block.
/// @details Visits the heaps in this order: the program's, Janus's private one, low work RAM's, the RAM
/// cartridge's.
/// @param walker Callback invoked for every allocation block found.
/// @param work Opaque pointer stored in each entry's work field.
///
/// ### Example
/// @code{.c}
/// extern void my_walker(const mm_stats_walk_entry_t *);
/// mm_stats_walk(my_walker, NULL);
/// @endcode
void mm_stats_walk(mm_stats_walker_t walker, void *work);

/// @brief Walks one memory pool and calls walker for each allocation block.
/// @details As mm_stats_walk for that heap alone: no other heap's memory is read. A heap the program doesn't have (or
/// hasn't used yet) has no blocks, so walker isn't called.
/// @param type Which heap to walk.
/// @param walker Callback invoked for every allocation block found.
/// @param work Opaque pointer stored in each entry's work field.
///
/// ### Example
/// @code{.c}
/// extern void my_walker(const mm_stats_walk_entry_t *);
/// mm_stats_type_walk(MM_STATS_TYPE_LWRAM, my_walker, NULL);
/// @endcode
void mm_stats_type_walk(mm_stats_type_t type, mm_stats_walker_t walker, void *work);

__END_DECLS

#endif /* _JANUS_KERNEL_MM_MM_STATS_H_ */
