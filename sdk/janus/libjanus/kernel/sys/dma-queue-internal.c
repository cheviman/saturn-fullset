/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>

#include <cpu/cache.h>
#include <cpu/intc.h>

#include "dma-queue-internal.h"

dma_queue_t *
__dma_queue_alloc(void)
{
    return __dma_queue_request_alloc(__malloc, __memalign);
}

void
__dma_queue_free(dma_queue_t *queue)
{
    __dma_queue_request_free(queue, __free);
}

void
__dma_queue_init(dma_queue_t *queue)
{
    __dma_queue_request_init(queue, __memalign);
}

void
__dma_queue_deinit(dma_queue_t *queue)
{
    __dma_queue_request_deinit(queue, __free);
}

dma_queue_t *
__dma_queue_request_alloc(malloc_func_t malloc_func, memalign_func_t memalign_func)
{
    dma_queue_t * const queue = malloc_func(sizeof(dma_queue_t));

    /* dma_queue_alloc's documented NULL: init asserts on a NULL queue */
    if (queue == NULL) {
        return NULL;
    }

    __dma_queue_request_init(queue, memalign_func);

    return queue;
}

void
__dma_queue_request_free(dma_queue_t *queue, free_func_t free_func)
{
    assert(queue != NULL);

    __dma_queue_request_deinit(queue, free_func);

    free_func(queue);
}

void
__dma_queue_request_init(dma_queue_t *queue, memalign_func_t memalign_func)
{
    assert(queue != NULL);

    /* The table holds DMA_QUEUE_REQUESTS_MAX_COUNT transfers of 12 bytes. Until #788 it was given
     * sizeof(dma_queue_t) bytes a transfer, 8: 128 bytes, where 16 transfers take 192, so an 11th transfer and on
     * were written past the block */
    queue->xfer_table = memalign_func(dma_queue_table_align(DMA_QUEUE_REQUESTS_MAX_COUNT),
      sizeof(scu_dma_xfer_t) * DMA_QUEUE_REQUESTS_MAX_COUNT);
    queue->count = 0;
    queue->capacity = DMA_QUEUE_REQUESTS_MAX_COUNT;
    queue->stride = DMA_QUEUE_STRIDE_DESTINATION;

    assert(queue->xfer_table != NULL);
}

void
__dma_queue_request_deinit(dma_queue_t *queue, free_func_t free_func)
{
    free_func(queue->xfer_table);
    queue->count = 0;
}

bool
__dma_queue_request_capacity_set(dma_queue_t *queue, uint16_t capacity, memalign_func_t memalign_func,
    free_func_t free_func)
{
    assert(queue != NULL);
    assert(capacity > 0);

    scu_dma_xfer_t * const table = memalign_func(dma_queue_table_align(capacity), sizeof(scu_dma_xfer_t) * capacity);

    if (table == NULL) {
        return false;
    }

    /* The V-blank-in may run the queue (vdp_sync.c): it sees either the old table or the new one, with the same
     * transfers */
    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    /* What the queue holds goes on in the new table: a capacity below it is refused, the queue left as it was */
    if (queue->count > capacity) {
        cpu_intc_mask_set(sr_mask);

        free_func(table);

        return false;
    }

    scu_dma_xfer_t * const old_table = queue->xfer_table;

    for (uint32_t i = 0; i < queue->count; i++) {
        table[i] = old_table[i];
    }

    queue->xfer_table = table;
    queue->capacity = capacity;

    cpu_intc_mask_set(sr_mask);

    free_func(old_table);

    return true;
}

bool
__dma_queue_capacity_set(dma_queue_t *queue, uint16_t capacity)
{
    return __dma_queue_request_capacity_set(queue, capacity, __memalign, __free);
}

/* The write address add value of the queue's transfer i */
static uint32_t
_xfer_stride(const dma_queue_t *queue, uint32_t i)
{
    if (queue->stride != DMA_QUEUE_STRIDE_DESTINATION) {
        return queue->stride;
    }

    return scu_dma_write_stride_get(queue->xfer_table[i].dst);
}

void
__dma_queue_transfer(dma_queue_t *queue, scu_dma_level_t level)
{
    assert(queue != NULL);

    scu_dma_xfer_t * const table = queue->xfer_table;
    const uint32_t count = queue->count;

    /* One start of the level runs one table with one address add value, DxAD being the level's register (SCU User's
     * Manual, Figure 3.5, p. 42): the queue runs as stretches of consecutive transfers that take the same write
     * address add value, in the queue's order. A queue whose transfers all take one value, as every transfer to
     * the B-bus does, runs as one table, as it did before #788 */
    uint32_t first;
    first = 0;

    while (first < count) {
        const uint32_t stride = _xfer_stride(queue, first);

        uint32_t end;
        end = first + 1;

        while ((end < count) && (_xfer_stride(queue, end) == stride)) {
            end++;
        }

        const uint32_t stretch = end - first;

        /* A stretch after the first goes to the table's start, whose boundary holds the whole table and so any part
         * of it (Sega's bulletin on the SCU, No. 25: a table starts on the boundary of its size's power of two): the
         * stretches before it are done. Copied upwards, so a stretch longer than the gap it moves over is read
         * before it is written */
        if (first > 0) {
            for (uint32_t i = 0; i < stretch; i++) {
                table[i] = table[first + i];
            }
        }

        /* Only the queue's last transfer has the end bit (dma_queue_enqueue): the stretch's own last gets it */
        table[stretch - 1].src |= SCU_DMA_INDIRECT_TABLE_END;

        const scu_dma_handle_t handle = {
            .dnr  = 0x00000000,
            .dnw  = CPU_CACHE_THROUGH | (uintptr_t)table,
            .dnc  = 0x00000000,
            .dnad = SCU_DMA_DNAD_RA | stride,
            .dnmd = SCU_DMA_DNMD_MOD
        };

        scu_dma_level_wait(level);
        scu_dma_config_set(level, SCU_DMA_START_FACTOR_ENABLE, &handle, NULL);

        cpu_cache_purge();

        scu_dma_level_fast_start(level);
        scu_dma_level_wait(level);

        first = end;
    }
}
