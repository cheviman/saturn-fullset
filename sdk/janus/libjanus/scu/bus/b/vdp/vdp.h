/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP_H_
#define _JANUS_VDP_H_

#include <vdp1.h>
#include <vdp2.h>
#include <vdp_frame.h>

#include <sys/callback-list.h>

__BEGIN_DECLS

#define vdp_sync_vblank_in_clear() do {                                        \
    vdp_sync_vblank_in_set(NULL, NULL);                                        \
} while (false)

#define vdp_sync_vblank_out_clear() do {                                       \
    vdp_sync_vblank_out_set(NULL, NULL);                                       \
} while (false)

/* The VBLANK-IN interrupt's first callback: called before the VDP2 registers'
 * commit, so a vdp2_sync() asked for in it is committed in the same V blank
 * (#617). One asked for in vdp_sync_vblank_in_after_set's callback, which runs
 * after the commit, is committed at the next VBLANK-IN. */
extern void vdp_sync_vblank_in_set(callback_handler_t callback_handler,
  void *work);
extern void vdp_sync_vblank_out_set(callback_handler_t callback_handler,
  void *work);

/* The VBLANK-IN interrupt's last callback (#547, #484): called at the end of
 * the handler, after the VDP2 registers' commit and the transfers it waits
 * for, where vdp_sync_vblank_in_set's callback comes before them. It runs in
 * the interrupt, at its level; a callback may lower the CPU's interrupt mask.
 * libsgl's slIntFunction (spec/sgl/system.md) calls the program's function
 * from it, after the transfer as SGL does. */
#define vdp_sync_vblank_in_after_clear() do {                                  \
    vdp_sync_vblank_in_after_set(NULL, NULL);                                  \
} while (false)

extern void vdp_sync_vblank_in_after_set(callback_handler_t callback_handler,
  void *work);

/* The queue runs on SCU DMA level 1, whose transfer byte count is 12 bits: one
 * transfer moves at most 4 KB, a count of 0 being the 4 KB, and a longer count
 * keeps its low 12 bits (the native emulator's SystemBus::_scuDmaCount, which
 * Sega Rally's palette DMAs measured; Yabause and Mednafen do the same).
 * vdp_dma_enqueue queues a longer copy as transfers of at most VDP_DMA_XFER_MAX
 * bytes, each a request of the queue (#198). */
#define VDP_DMA_XFER_MAX (0x1000)

/* The queue's requests a copy of len bytes takes. */
#define VDP_DMA_XFER_COUNT(len) (((len) + VDP_DMA_XFER_MAX - 1) / VDP_DMA_XFER_MAX)

extern void vdp_dma_enqueue(void *dst, const void *src, size_t len);
extern uint32_t vdp_dma_count_get(void);

extern callback_id_t vdp_dma_callback_add(callback_handler_t callback_handler,
  void *work);
extern void vdp_dma_callback_remove(callback_id_t callback_id);

__END_DECLS

#endif /* !_JANUS_VDP_H_ */
