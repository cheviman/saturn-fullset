/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP_H_
#define _JANUS_VDP_H_

/// @file
/// @brief VDP sync, V-blank callbacks, and DMA queue declarations.

#include <vdp1.h>
#include <vdp2.h>
#include <vdp_frame.h>

#include <sys/callback-list.h>
#include <sys/dma-queue.h>

__BEGIN_DECLS

/// @brief Clears the V-blank-in callback by setting it to NULL.
#define vdp_sync_vblank_in_clear() do {                                        \
    vdp_sync_vblank_in_set(NULL, NULL);                                        \
} while (false)

/// @brief Clears the V-blank-out callback by setting it to NULL.
#define vdp_sync_vblank_out_clear() do {                                       \
    vdp_sync_vblank_out_set(NULL, NULL);                                       \
} while (false)

/// @brief Sets the V-blank-in callback.
/// @details The VBLANK-IN interrupt's first callback: called before the VDP2 registers' commit, so a vdp2_sync()
/// asked for in it is committed in the same V blank (#617). One asked for in vdp_sync_vblank_in_after_set's
/// callback, which runs after the commit, is committed at the next VBLANK-IN.
/// @param callback_handler The function to call at V-blank-in.
/// @param work The work pointer passed to the callback.
/// @par Example
/// @code{.c}
/// vdp_sync_vblank_in_set(NULL, NULL);
/// @endcode
extern void vdp_sync_vblank_in_set(callback_handler_t callback_handler,
  void *work);
/// @brief Sets the V-blank-out callback.
/// @param callback_handler The function to call at V-blank-out.
/// @param work The work pointer passed to the callback.
/// @par Example
/// @code{.c}
/// vdp_sync_vblank_out_set(NULL, NULL);
/// @endcode
extern void vdp_sync_vblank_out_set(callback_handler_t callback_handler,
  void *work);

/* The VBLANK-IN interrupt's last callback (#547, #484): called at the end of
 * the handler, after the VDP2 registers' commit and the transfers it waits
 * for, where vdp_sync_vblank_in_set's callback comes before them. It runs in
 * the interrupt, at its level; a callback may lower the CPU's interrupt mask.
 * libsgl's slIntFunction (spec/sgl/system.md) calls the program's function
 * from it, after the transfer as SGL does. */
/// @brief Clears the V-blank-in-after callback by setting it to NULL.
#define vdp_sync_vblank_in_after_clear() do {                                  \
    vdp_sync_vblank_in_after_set(NULL, NULL);                                  \
} while (false)

/// @brief Sets the V-blank-in-after callback.
/// @param callback_handler The function to call at the end of V-blank-in.
/// @param work The work pointer passed to the callback.
/// @par Example
/// @code{.c}
/// vdp_sync_vblank_in_after_set(NULL, NULL);
/// @endcode
extern void vdp_sync_vblank_in_after_set(callback_handler_t callback_handler,
  void *work);

/* The queue runs on SCU DMA level 1, whose transfer byte count is 12 bits: one
 * transfer moves at most 4 KB, a count of 0 being the 4 KB, and a longer count
 * keeps its low 12 bits (the native emulator's SystemBus::_scuDmaCount, which
 * Sega Rally's palette DMAs measured; Yabause and Mednafen do the same).
 * vdp_dma_enqueue queues a longer copy as transfers of at most VDP_DMA_XFER_MAX
 * bytes, each a request of the queue (#198). */
/// @brief The most bytes one transfer of the queue moves (4 KB): its SCU DMA level counts bytes in 12
/// bits.
#define VDP_DMA_XFER_MAX (0x1000)

/* The queue's requests a copy of len bytes takes. */
/// @brief The number of the queue's requests a copy of len bytes takes.
/// @param len The total number of bytes to copy.
#define VDP_DMA_XFER_COUNT(len) (((len) + VDP_DMA_XFER_MAX - 1) / VDP_DMA_XFER_MAX)

/// @brief Enqueues a DMA copy, splitting it into transfers of at most VDP_DMA_XFER_MAX.
/// @param dst The destination address.
/// @param src The source address.
/// @param len The number of bytes to copy.
/// @par Example
/// @code{.c}
/// static uint8_t cells[0x2000];
/// vdp_dma_enqueue((void *)VDP2_VRAM_ADDR(0, 0), cells, sizeof(cells));
/// @endcode
extern void vdp_dma_enqueue(void *dst, const void *src, size_t len);

/* The queue is the frame's transfer list: what a program queues during a frame the SCU copies at the next
 * V-blank-in, right after the VDP2 registers' commit (vdp_sync.c's V-blank-in handler; vdp_frame.h's hand-over puts
 * the registers first). The calls below give a program the list's room and how its transfers are written (#788). */
/// @brief Queues one transfer of len bytes as it is given, with no split: the frame's list copies it at the next
/// V-blank-in.
/// @details A transfer table's byte count has 20 bits on every SCU DMA level, 0 being the largest, 100000H (#275):
/// len 0 is refused, and so is a len over SCU_DMA_INDIRECT_LEN_MAX, 100000H, which would wrap (#797).
/// @param dst The destination address.
/// @param src The source address.
/// @param len The number of bytes, 1 to SCU_DMA_INDIRECT_LEN_MAX.
/// @return true when queued; false when the list is full or len is 0 or over 100000H, and then nothing is
/// written.
/// @par Example
/// @code{.c}
/// static uint8_t line[64];
/// bool queued = vdp_dma_xfer_enqueue((void *)VDP2_VRAM_ADDR(3, 0x01F000), line, sizeof(line));
/// @endcode
extern bool vdp_dma_xfer_enqueue(void *dst, const void *src, size_t len);
/// @brief Gives the frame's list room for capacity transfers, on Janus's heap; the transfers it holds stay queued.
/// @details Janus's list starts with DMA_QUEUE_REQUESTS_MAX_COUNT (16). The room is a program's choice, which only
/// its memory bounds: 12 bytes a transfer, on the boundary dma_queue_table_align gives.
/// @param capacity The number of transfers, 1 or more.
/// @return true when the list has the new room; false when the heap had none or the list holds more than capacity,
/// and then the list is as it was.
/// @par Example
/// @code{.c}
/// bool ok = vdp_dma_capacity_set(20);
/// @endcode
extern bool vdp_dma_capacity_set(uint16_t capacity);
/// @brief Returns how many transfers the frame's list holds.
/// @return The list's capacity.
/// @par Example
/// @code{.c}
/// uint32_t room = vdp_dma_capacity_get() - vdp_dma_count_get();
/// @endcode
extern uint32_t vdp_dma_capacity_get(void);
/// @brief Sets the write address add value of the list's transfers: DMA_QUEUE_STRIDE_DESTINATION, the default, gives
/// each the one its destination needs to arrive whole (scu_dma_write_stride_get); a scu_dma_stride_t gives that one
/// to all of them.
/// @details Only an empty list takes it (dma_queue_stride_set).
/// @param stride The value.
/// @par Example
/// @code{.c}
/// vdp_dma_stride_set(DMA_QUEUE_STRIDE_DESTINATION);
/// @endcode
extern void vdp_dma_stride_set(uint8_t stride);
/// @brief Returns the write address add value of the list's transfers, as vdp_dma_stride_set takes it.
/// @return A scu_dma_stride_t, or DMA_QUEUE_STRIDE_DESTINATION.
/// @par Example
/// @code{.c}
/// bool own = (vdp_dma_stride_get() == DMA_QUEUE_STRIDE_DESTINATION);
/// @endcode
extern uint8_t vdp_dma_stride_get(void);
/// @brief Returns the number of DMA requests currently in the queue.
/// @return The current count of queued DMA requests.
/// @par Example
/// @code{.c}
/// uint32_t count = vdp_dma_count_get();
/// @endcode
extern uint32_t vdp_dma_count_get(void);

/// @brief Adds a callback to the DMA callback list.
/// @param callback_handler The function to call.
/// @param work The work pointer passed to the callback.
/// @return The callback ID for later removal.
/// @par Example
/// @code{.c}
/// extern void my_dma_done(void *work);
/// callback_id_t id = vdp_dma_callback_add(my_dma_done, NULL);
/// @endcode
extern callback_id_t vdp_dma_callback_add(callback_handler_t callback_handler,
  void *work);
/// @brief Removes a callback from the DMA callback list.
/// @param callback_id The ID returned by vdp_dma_callback_add.
/// @par Example
/// @code{.c}
/// extern void my_dma_done(void *work);
/// callback_id_t id = vdp_dma_callback_add(my_dma_done, NULL);
/// vdp_dma_callback_remove(id);
/// @endcode
extern void vdp_dma_callback_remove(callback_id_t callback_id);

__END_DECLS

#endif /* !_JANUS_VDP_H_ */
