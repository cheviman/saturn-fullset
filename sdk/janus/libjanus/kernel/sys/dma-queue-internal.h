/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _KERNEL_SYS_DMA_QUEUE_INTERNAL_H_
#define _KERNEL_SYS_DMA_QUEUE_INTERNAL_H_

#include <stdbool.h>
#include <stdint.h>

#include <scu/dma.h>
#include <sys/dma-queue.h>

#include <internal.h>

__BEGIN_DECLS

/* The smallest boundary an indirect mode table starts on: a 32-byte one for a table of 24 bytes or less, the
 * boundary growing in powers of two with the table's size (Sega's bulletin on the SCU, No. 25, htmlsaturn's
 * docs/Sattechs.md; dma_queue_table_align) */
#define DMA_QUEUE_TABLE_ALIGN_MIN (32)

/* The queue from malloc_func and its table from memalign_func; __dma_queue_request_free gives both to free_func. Each
 * passes its own functions on (#800) */
extern dma_queue_t *__dma_queue_request_alloc(malloc_func_t malloc_func, memalign_func_t memalign_func);
extern void __dma_queue_request_free(dma_queue_t *queue, free_func_t free_func);
extern void __dma_queue_request_init(dma_queue_t *queue, memalign_func_t memalign_func);
extern void __dma_queue_request_deinit(dma_queue_t *queue, free_func_t free_func);
extern bool __dma_queue_request_capacity_set(dma_queue_t *queue, uint16_t capacity,
    memalign_func_t memalign_func, free_func_t free_func);
/* The queue goes on in table, capacity transfers of the caller's memory on the boundary dma_queue_table_align gives,
 * with what it holds. False, and the queue as it was, when it holds more than capacity. The table before stays its
 * owner's to free (#1025) */
extern bool __dma_queue_table_set(dma_queue_t *queue, scu_dma_xfer_t *table, uint16_t capacity);

/* Runs the queue's transfers on the SCU DMA level and waits for their end. The table is left changed (its
 * stretches moved to its start, __dma_queue_transfer): the caller clears the queue after it (#788) */
extern void __dma_queue_transfer(dma_queue_t *queue, scu_dma_level_t level);

__END_DECLS

#endif /* !_KERNEL_SYS_DMA_QUEUE_INTERNAL_H_ */
