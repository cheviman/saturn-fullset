/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP1_H_
#define _JANUS_VDP1_H_

#include <vdp1/cmdt.h>
#include <vdp1/env.h>
#include <vdp1/map.h>
#include <vdp1/vram.h>

#include <sys/callback-list.h>

__BEGIN_DECLS

#define vdp1_sync_render_clear() do {                                          \
    vdp1_sync_render_set(NULL, NULL);                                          \
} while (false)

typedef struct vdp1_transfer_status {
    union {
        struct {
            unsigned int :14;
            unsigned int cef:1;
            unsigned int bef:1;
        } __packed;

        uint16_t raw;
    };
} __packed __aligned(2) vdp1_transfer_status_t;

typedef struct vdp1_mode_status {
    union {
        struct {
            unsigned int version:4;
            unsigned int :3;
            unsigned int ptm1:1;
            unsigned int eos:1;
            unsigned int die:1;
            unsigned int dil:1;
            unsigned int fcm:1;
            unsigned int vbe:1;
            unsigned int tvm:3;
        } __packed;

        uint16_t raw;
    };
} __packed __aligned(2) vdp1_mode_status_t;

typedef enum vdp_sync_mode {
    VDP1_SYNC_MODE_ERASE_CHANGE = 0,
    VDP1_SYNC_MODE_CHANGE_ONLY  = 1
} vdp_sync_mode_t;

static inline __always_inline vdp1_mode_status_t
vdp1_mode_status_get(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    /* If the structure isn't aligned on a 2-byte boundary, GCC will attempt
     * to invoke memcpy() */
    vdp1_mode_status_t status;

    status.raw = vdp1_ioregs->modr;

    return status;
}

static inline __always_inline vdp1_transfer_status_t
vdp1_transfer_status_get(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    /* If the structure isn't aligned on a 2-byte boundary, GCC will
     * attempt to invoke memcpy() */
    vdp1_transfer_status_t status;

    status.raw = vdp1_ioregs->edsr;

    return status;
}

extern void vdp1_sync(void);
extern bool vdp1_sync_busy(void);
extern void vdp1_sync_wait(void);

/// @htmlinclude vdp1_sync_interval_table.html
extern void vdp1_sync_interval_set(int8_t interval);
extern void vdp1_sync_mode_set(vdp_sync_mode_t mode);
extern vdp_sync_mode_t vdp1_sync_mode_get(void);

extern void vdp1_sync_force_put(void);
extern void vdp1_sync_cmdt_put(const vdp1_cmdt_t *cmdts, uint16_t count,
  uint16_t index);
extern void vdp1_sync_cmdt_list_put(const vdp1_cmdt_list_t *cmdt_list,
  uint16_t index);
/// @brief Transfers a CMDT order list to VDP1 via DMA for the next sync cycle.
/// @chip VDP1, through a SCU DMA transfer
/// @param cmdt_orderlist Pointer to the order list to transfer.
/// @details Asserts cmdt_orderlist is not NULL. Triggers the internal sync-put and starts a DMA
/// transfer.
/// @par Example
/// @code{.c}
/// vdp1_cmdt_orderlist_t orderlist;
/// vdp1_sync_cmdt_orderlist_put(&orderlist);
/// @endcode
extern void vdp1_sync_cmdt_orderlist_put(const vdp1_cmdt_orderlist_t *cmdt_orderlist);
/// @brief Copies 16-bit words into the command tables through SCU DMA, from one word of one table on.
/// @chip VDP1, through a SCU DMA transfer
/// @param buffer The words to copy.
/// @param count The number of 16-bit words to copy; 0 returns at once.
/// @param cmdt_index The word of the table the copy starts at, 0 to 15.
/// @param index The command table the copy starts in: its VRAM byte address is index times 32.
/// @details Asserts buffer is not NULL. Triggers the internal sync-put and starts the transfer.
/// @par Example
/// @code{.c}
/// static const uint16_t colour = 0x8000;
/// vdp1_sync_cmdt_stride_put(&colour, 1, 3, 2);
/// @endcode
extern void vdp1_sync_cmdt_stride_put(const void *buffer, uint16_t count,
  uint16_t cmdt_index, uint16_t index);

/// @brief Blocks until the pending CMDT list transfer to VDP1 has completed.
/// @details Returns immediately if no transfer was requested. Unmasks every interrupt level while it
/// waits, so the transfer's end comes in, then puts the mask back.
/// @par Example
/// @code{.c}
/// vdp1_sync_put_wait();
/// @endcode
extern void vdp1_sync_put_wait(void);
/// @brief Commits the transferred CMDT list to VDP1 for rendering.
/// @details Returns if already committed or if no transfer was requested. Waits for the
/// transfer, invokes the render callback, then sets the commit flag with interrupts masked.
/// @par Example
/// @code{.c}
/// vdp1_sync_render();
/// @endcode
extern void vdp1_sync_render(void);

/// @brief Sets the callback invoked when a CMDT list transfer is put.
/// @param callback_handler The callback function, or NULL to clear.
/// @param work Opaque pointer passed to the callback.
/// @par Example
/// @code{.c}
/// vdp1_sync_put_set(NULL, NULL);
/// @endcode
extern void vdp1_sync_put_set(callback_handler_t callback_handler,
  void *work);

/* The render callback runs once a synced list, from the VBLANK-IN handler, at
 * its level (F, above VBLANK-OUT's E and the SMPC's 8), before the frame
 * buffer change of the fixed and variable modes is written. It may take
 * longer than the V blank (#437): the VBLANK-OUT handler runs late, after it,
 * and the sync ends at the next VBLANK-OUT whose field the change came in;
 * the SMPC's interrupt comes in time for the INTBACK and the pads are read.
 * In the automatic mode the VDP1 changes the buffers by itself at every
 * field (ST-013-R3 4.2): a callback that writes the frame buffer across a
 * field change writes the other buffer past it.
 *
 * //? A callback longer than a whole field is not measured. */
/// @brief Sets the callback invoked during the render phase at VBLANK-IN.
/// @param callback_handler The callback function, or NULL to clear.
/// @param work Opaque pointer passed to the callback.
/// @details The callback runs from the VBLANK-IN handler, before the frame buffer change is written. In
/// the
/// automatic mode the VDP1 changes buffers at every field: a callback that writes the frame buffer
/// across a field
/// change writes the other buffer past it.
/// @par Example
/// @code{.c}
/// vdp1_sync_render_set(NULL, NULL);
/// @endcode
extern void vdp1_sync_render_set(callback_handler_t callback_handler,
  void *work);
/// @brief Sets the callback invoked when a transfer is completed.
/// @param callback_handler The callback function, or NULL to clear.
/// @param work Opaque pointer passed to the callback.
/// @par Example
/// @code{.c}
/// vdp1_sync_transfer_over_set(NULL, NULL);
/// @endcode
extern void vdp1_sync_transfer_over_set(callback_handler_t callback_handler,
  void *work);

__END_DECLS

#endif /* !_JANUS_VDP1_H_ */
