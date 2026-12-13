/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_KERNEL_SYS_DMA_QUEUE_H_
#define _JANUS_KERNEL_SYS_DMA_QUEUE_H_

/// @file
/// @brief Declares a fixed-capacity queue of SCU DMA transfer descriptors.

#include <stdint.h>

#include <scu/dma.h>

__BEGIN_DECLS

/// @brief Maximum number of DMA transfer requests the queue holds (16).
#define DMA_QUEUE_REQUESTS_MAX_COUNT (16)
/// @brief Bit mask equal to DMA_QUEUE_REQUESTS_MAX_COUNT minus one (15).
#define DMA_QUEUE_REQUESTS_MASK      (DMA_QUEUE_REQUESTS_MAX_COUNT - 1)

/// @brief Holds a table of SCU DMA transfer descriptors and the number enqueued.
typedef struct dma_queue {
    /// @brief Pointer to the array of scu_dma_xfer_t entries, DMA_QUEUE_REQUESTS_MAX_COUNT slots.
    scu_dma_xfer_t *xfer_table;
    /// @brief Number of transfer descriptors currently enqueued, zero when empty.
    uint32_t count;
} __aligned(4) dma_queue_t;

static_assert(sizeof(struct dma_queue) == 8);

/// @brief Allocates a dma_queue_t and initialises it with a heap-allocated transfer table.
/// @return Pointer to the new queue, or NULL on allocation failure.
/// @par Example
/// @code{.c}
/// dma_queue_t *q = dma_queue_alloc();
/// @endcode
extern dma_queue_t *dma_queue_alloc(void);
/// @brief Frees the transfer table and the queue structure previously allocated.
/// @param queue Pointer to the queue to free.
/// @par Example
/// @code{.c}
/// dma_queue_t *q = dma_queue_alloc();
/// dma_queue_free(q);
/// @endcode
extern void dma_queue_free(dma_queue_t *queue);
/// @brief Initialises a caller-provided queue, allocating its transfer table via memalign.
/// @param queue Pointer to the queue to initialise.
/// @par Example
/// @code{.c}
/// dma_queue_t q;
/// dma_queue_init(&q);
/// @endcode
extern void dma_queue_init(dma_queue_t *queue);
/// @brief Deinitialises a queue, freeing its transfer table via free.
/// @param queue Pointer to the queue to deinitialise.
/// @par Example
/// @code{.c}
/// dma_queue_t q;
/// dma_queue_init(&q);
/// dma_queue_deinit(&q);
/// @endcode
extern void dma_queue_deinit(dma_queue_t *queue);
/// @brief Enqueues one SCU DMA transfer descriptor into the queue.
/// @details Fills the next scu_dma_xfer_t of the table, with interrupts masked (level 15) meanwhile.
/// @param queue Pointer to the queue.
/// @param dst Destination address for the transfer.
/// @param src Source address for the transfer.
/// @param len Transfer length in bytes.
/// @return 0 on success, -1 when the queue is full.
/// @par Example
/// @code{.c}
/// static uint8_t from[256];
/// static uint8_t to[256];
/// dma_queue_t q;
/// dma_queue_init(&q);
/// int32_t rc = dma_queue_enqueue(&q, to, from, sizeof(from));
/// @endcode
extern int32_t dma_queue_enqueue(dma_queue_t *queue, void *dst, const void *src,
    size_t len);
/// @brief Resets the queue count to zero without freeing the transfer table.
/// @details Interrupts are masked (level 15) for the duration of the operation.
/// @param queue Pointer to the queue to clear.
/// @par Example
/// @code{.c}
/// dma_queue_t q;
/// dma_queue_init(&q);
/// dma_queue_clear(&q);
/// @endcode
extern void dma_queue_clear(dma_queue_t *queue);
/// @brief Returns the number of transfer descriptors currently enqueued.
/// @param queue Pointer to the queue to query.
/// @return The current count of enqueued transfers.
/// @par Example
/// @code{.c}
/// dma_queue_t q;
/// dma_queue_init(&q);
/// uint32_t n = dma_queue_count_get(&q);
/// @endcode
extern uint32_t dma_queue_count_get(const dma_queue_t *queue);

__END_DECLS

#endif /* !_JANUS_KERNEL_SYS_DMA_QUEUE_H_ */
