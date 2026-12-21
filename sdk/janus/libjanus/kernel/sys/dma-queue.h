/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_KERNEL_SYS_DMA_QUEUE_H_
#define _JANUS_KERNEL_SYS_DMA_QUEUE_H_

/// @file
/// @brief Declares a queue of SCU DMA transfer descriptors, of a capacity its program sets.

#include <stdbool.h>
#include <stdint.h>

#include <scu/dma.h>

__BEGIN_DECLS

/// @brief The number of transfer requests a queue holds until dma_queue_capacity_set gives it another (16).
#define DMA_QUEUE_REQUESTS_MAX_COUNT (16)
/// @brief Bit mask equal to DMA_QUEUE_REQUESTS_MAX_COUNT minus one (15).
#define DMA_QUEUE_REQUESTS_MASK      (DMA_QUEUE_REQUESTS_MAX_COUNT - 1)

/* The write address add value (DxWA) of a queue's transfers, the default: each transfer's from its destination,
 * the one a copy needs to arrive whole (scu_dma_write_stride_get, scu/dma.h; #788). */
/// @brief A queue's stride setting: each transfer's write address add value from its destination (the default).
#define DMA_QUEUE_STRIDE_DESTINATION (0xFF)

/// @brief Holds a table of SCU DMA transfer descriptors, how many it holds and how many are enqueued.
typedef struct dma_queue {
    /// @brief The table of scu_dma_xfer_t entries, capacity slots, on the boundary dma_queue_table_align gives.
    scu_dma_xfer_t *xfer_table;
    /// @brief Number of transfer descriptors currently enqueued, zero when empty.
    uint16_t count;
    /// @brief Number of transfer descriptors the table holds.
    uint16_t capacity;
    /// @brief The write address add value of every transfer (a scu_dma_stride_t), or DMA_QUEUE_STRIDE_DESTINATION.
    uint8_t stride;
} __aligned(4) dma_queue_t;

static_assert(sizeof(struct dma_queue) == 12);

/// @brief Allocates a dma_queue_t and initialises it with a heap-allocated transfer table.
/// @return Pointer to the new queue, or NULL on allocation failure.
///
/// ### Example
/// @code{.c}
/// dma_queue_t *q = dma_queue_alloc();
/// @endcode
extern dma_queue_t *dma_queue_alloc(void);
/// @brief Frees the transfer table and the queue structure previously allocated.
/// @param queue Pointer to the queue to free.
///
/// ### Example
/// @code{.c}
/// dma_queue_t *q = dma_queue_alloc();
/// dma_queue_free(q);
/// @endcode
extern void dma_queue_free(dma_queue_t *queue);
/// @brief Initialises a caller-provided queue, allocating its transfer table via memalign.
/// @param queue Pointer to the queue to initialise.
///
/// ### Example
/// @code{.c}
/// dma_queue_t q;
/// dma_queue_init(&q);
/// @endcode
extern void dma_queue_init(dma_queue_t *queue);
/// @brief Deinitialises a queue, freeing its transfer table via free.
/// @param queue Pointer to the queue to deinitialise.
///
/// ### Example
/// @code{.c}
/// dma_queue_t q;
/// dma_queue_init(&q);
/// dma_queue_deinit(&q);
/// @endcode
extern void dma_queue_deinit(dma_queue_t *queue);
/// @brief Enqueues one SCU DMA transfer descriptor into the queue.
/// @details Fills the next scu_dma_xfer_t of the table, with interrupts masked (level 15) meanwhile. A length of 0
/// is refused: in a transfer table the SCU takes a byte count of 0 as its largest, 100000H (#275), not as nothing.
/// A length over SCU_DMA_INDIRECT_LEN_MAX (100000H) is refused too: the count has 20 bits, so it would wrap (#797).
/// @param queue Pointer to the queue.
/// @param dst Destination address for the transfer.
/// @param src Source address for the transfer.
/// @param len Transfer length in bytes, 1 to SCU_DMA_INDIRECT_LEN_MAX.
/// @return 0 on success, -1 when the queue is full or len is 0 or over SCU_DMA_INDIRECT_LEN_MAX; a refused request
/// writes nothing.
///
/// ### Example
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
///
/// ### Example
/// @code{.c}
/// dma_queue_t q;
/// dma_queue_init(&q);
/// dma_queue_clear(&q);
/// @endcode
extern void dma_queue_clear(dma_queue_t *queue);
/// @brief Returns the number of transfer descriptors currently enqueued.
/// @param queue Pointer to the queue to query.
/// @return The current count of enqueued transfers.
///
/// ### Example
/// @code{.c}
/// dma_queue_t q;
/// dma_queue_init(&q);
/// uint32_t n = dma_queue_count_get(&q);
/// @endcode
extern uint32_t dma_queue_count_get(const dma_queue_t *queue);
/// @brief Returns how many transfer descriptors the queue's table holds.
/// @param queue Pointer to the queue to query.
/// @return The queue's capacity.
///
/// ### Example
/// @code{.c}
/// dma_queue_t q;
/// dma_queue_init(&q);
/// uint32_t room = dma_queue_capacity_get(&q) - dma_queue_count_get(&q);
/// @endcode
extern uint32_t dma_queue_capacity_get(const dma_queue_t *queue);
/// @brief Gives the queue a table of capacity transfer descriptors, allocated via memalign, and frees its old one.
/// @details The transfers the queue holds go on in the new table. When the allocation fails, or the queue holds
/// more than capacity, the queue keeps its table and its capacity. Interrupts are masked (level 15) while the table
/// changes.
/// @param queue Pointer to the queue, initialised by dma_queue_init.
/// @param capacity The number of transfer descriptors, 1 or more.
/// @return true when the queue has the new table; false when it keeps the old one.
///
/// ### Example
/// @code{.c}
/// dma_queue_t q;
/// dma_queue_init(&q);
/// bool ok = dma_queue_capacity_set(&q, 20);
/// @endcode
extern bool dma_queue_capacity_set(dma_queue_t *queue, uint16_t capacity);
/// @brief Sets the write address add value of the queue's transfers: a scu_dma_stride_t for all of them, or
/// DMA_QUEUE_STRIDE_DESTINATION (the default) for each from its own destination (scu_dma_write_stride_get).
/// @details Only an empty queue takes it: its transfers are run in stretches of one value each.
/// @param queue Pointer to the empty queue.
/// @param stride The value.
///
/// ### Example
/// @code{.c}
/// dma_queue_t q;
/// dma_queue_init(&q);
/// dma_queue_stride_set(&q, SCU_DMA_STRIDE_2_BYTES);
/// @endcode
extern void dma_queue_stride_set(dma_queue_t *queue, uint8_t stride);
/// @brief Returns the write address add value of the queue's transfers, as dma_queue_stride_set takes it.
/// @param queue Pointer to the queue to query.
/// @return A scu_dma_stride_t, or DMA_QUEUE_STRIDE_DESTINATION.
///
/// ### Example
/// @code{.c}
/// dma_queue_t q;
/// dma_queue_init(&q);
/// bool own = (dma_queue_stride_get(&q) == DMA_QUEUE_STRIDE_DESTINATION);
/// @endcode
extern uint8_t dma_queue_stride_get(const dma_queue_t *queue);
/// @brief Returns the boundary a table of capacity transfer descriptors starts on: the smallest power of two from
/// 32 bytes up that is not below the table's size (12 bytes a descriptor), as Sega's bulletin on the SCU (No. 25,
/// htmlsaturn's docs/Sattechs.md) asks of an indirect mode table: 32 for 2 descriptors, 256 for up to 21.
/// @param capacity The number of transfer descriptors.
/// @return The boundary in bytes.
///
/// ### Example
/// @code{.c}
/// #include <malloc.h>
///
/// scu_dma_xfer_t *table = memalign(dma_queue_table_align(20), 20 * sizeof(scu_dma_xfer_t));
/// @endcode
extern uint32_t dma_queue_table_align(uint16_t capacity);

__END_DECLS

#endif /* !_JANUS_KERNEL_SYS_DMA_QUEUE_H_ */
