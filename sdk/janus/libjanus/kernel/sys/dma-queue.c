/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>
#include <malloc.h>
#include <stdbool.h>
#include <stdlib.h>

#include <cpu/cache.h>
#include <cpu/intc.h>

#include "dma-queue-internal.h"

dma_queue_t *
dma_queue_alloc(void)
{
    return __dma_queue_request_alloc(malloc, memalign);
}

void
dma_queue_free(dma_queue_t *queue)
{
    __dma_queue_request_free(queue, free);
}

void
dma_queue_init(dma_queue_t *queue)
{
    __dma_queue_request_init(queue, memalign);
}

void
dma_queue_deinit(dma_queue_t *queue)
{
    __dma_queue_request_deinit(queue, free);
}

int32_t
dma_queue_enqueue(dma_queue_t *queue, void *dst, const void *src, size_t len)
{
    assert(queue != NULL);

    /* A transfer table's byte count of 0 is the SCU's largest, 100000H (#275): the request is refused, not queued as
     * a megabyte's copy (#788). Past SCU_DMA_INDIRECT_LEN_MAX it is refused too: the count's 20 bits would wrap, and
     * 100001H would copy 1 byte (#797). 100000H itself is taken, its low 20 bits being the 0 that stands for it */
    if ((len == 0) || (len > SCU_DMA_INDIRECT_LEN_MAX)) {
        return -1;
    }

    int32_t status;
    status = 0;

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    if (queue->count >= queue->capacity) {
        status = -1;

        goto exit;
    }

    scu_dma_xfer_t * const xfer = &queue->xfer_table[queue->count];

    xfer->dst = (uint32_t)dst;
    xfer->src = (uint32_t)src | SCU_DMA_INDIRECT_TABLE_END;
    xfer->len = len;

    if (queue->count > 0) {
        scu_dma_xfer_t * const prev_xfer = &queue->xfer_table[queue->count - 1];

        prev_xfer->src &= ~SCU_DMA_INDIRECT_TABLE_END;
    }

    queue->count++;

exit:
    cpu_intc_mask_set(sr_mask);

    return status;
}

void
dma_queue_clear(dma_queue_t *queue)
{
    assert(queue != NULL);

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    queue->count = 0;

    cpu_intc_mask_set(sr_mask);
}

uint32_t
dma_queue_count_get(const dma_queue_t *queue)
{
    return queue->count;
}

uint32_t
dma_queue_capacity_get(const dma_queue_t *queue)
{
    return queue->capacity;
}

bool
dma_queue_capacity_set(dma_queue_t *queue, uint16_t capacity)
{
    return __dma_queue_request_capacity_set(queue, capacity, memalign, free);
}

void
dma_queue_stride_set(dma_queue_t *queue, uint8_t stride)
{
    assert(queue != NULL);
    /* A stretch of the queue's transfers runs with one value (__dma_queue_transfer): a queue that already holds
     * transfers keeps the value they were queued with */
    assert(queue->count == 0);
    assert((stride == DMA_QUEUE_STRIDE_DESTINATION) || (stride <= SCU_DMA_DNAD_WA_MASK));

    queue->stride = stride;
}

uint8_t
dma_queue_stride_get(const dma_queue_t *queue)
{
    return queue->stride;
}

uint32_t
dma_queue_table_align(uint16_t capacity)
{
    const uint32_t size = (uint32_t)capacity * sizeof(scu_dma_xfer_t);

    uint32_t align;
    align = DMA_QUEUE_TABLE_ALIGN_MIN;

    while (align < size) {
        align <<= 1;
    }

    return align;
}
