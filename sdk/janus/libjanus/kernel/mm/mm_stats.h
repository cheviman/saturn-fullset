#ifndef _JANUS_KERNEL_MM_MM_STATS_H_
#define _JANUS_KERNEL_MM_MM_STATS_H_

#include <sys/cdefs.h>

#include <stdint.h>
#include <stdbool.h>

__BEGIN_DECLS

typedef enum mm_stats_type {
    MM_STATS_TYPE_JANUS,
    MM_STATS_TYPE_USER,
    /* Low work RAM's heap, mm/lwram.h (#39) */
    MM_STATS_TYPE_LWRAM,
    /* The RAM cartridge's heap, mm/dram_cart_heap.h (#388) */
    MM_STATS_TYPE_DRAM_CART
} mm_stats_type_t;

typedef struct mm_stats_walk_entry {
    /* Pool */
    mm_stats_type_t pool_type;
    uintptr_t pool_address;
    size_t pool_size;

    /* Per allocation entry */
    bool used; /* If the allocation is freed */
    uintptr_t address;
    size_t size;

    /* User defined work pointer */
    void *work;
} mm_stats_walk_entry_t;

typedef void (*mm_stats_walker_t)(const mm_stats_walk_entry_t *walk_entry);

void mm_stats_walk(mm_stats_walker_t walker, void *work);

__END_DECLS

#endif /* _JANUS_KERNEL_MM_MM_STATS_H_ */
