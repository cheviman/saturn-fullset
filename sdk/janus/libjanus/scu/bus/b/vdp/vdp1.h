/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP1_H_
#define _JANUS_VDP1_H_

/// @file
/// @brief VDP1 sync: frame buffer change interval and mode, CMDT puts, status, callbacks.

#include <vdp1/cmdt.h>
#include <vdp1/env.h>
#include <vdp1/map.h>
#include <vdp1/vram.h>

#include <sys/callback-list.h>

__BEGIN_DECLS

/// @brief Clears the VDP1 render callback.
/// @details Expands to vdp1_sync_render_set(NULL, NULL).
#define vdp1_sync_render_clear() do {                                          \
    vdp1_sync_render_set(NULL, NULL);                                          \
} while (false)

/// @brief The VDP1's transfer end status register (EDSR), as vdp1_transfer_status_get() reads it.
/// @details The 16-bit register value is also available through raw.
typedef struct vdp1_transfer_status {
    union {
        struct {
            unsigned int :14;
            /// @brief CEF, bit 1 of EDSR.
            unsigned int cef:1;
            /// @brief BEF, bit 0 of EDSR.
            unsigned int bef:1;
        } __packed;

        /// @brief The 16-bit value of the EDsr transfer status register.
        uint16_t raw;
    };
} __packed __aligned(2) vdp1_transfer_status_t;

/// @brief The VDP1 mode status read from the MODr register.
/// @details The 16-bit register value is also available through raw.
typedef struct vdp1_mode_status {
    union {
        struct {
            /// @brief Bits 15-12 of MODR, the version field.
            unsigned int version:4;
            unsigned int :3;
            /// @brief PTM1, bit 8 of MODR.
            unsigned int ptm1:1;
            /// @brief EOS, bit 7 of MODR.
            unsigned int eos:1;
            /// @brief DIE, bit 6 of MODR.
            unsigned int die:1;
            /// @brief DIL, bit 5 of MODR.
            unsigned int dil:1;
            /// @brief FCM, bit 4 of MODR.
            unsigned int fcm:1;
            /// @brief VBE, bit 3 of MODR.
            unsigned int vbe:1;
            /// @brief TVM, bits 2-0 of MODR.
            unsigned int tvm:3;
        } __packed;

        /// @brief The 16-bit value of the MODr mode status register.
        uint16_t raw;
    };
} __packed __aligned(2) vdp1_mode_status_t;

/// @brief What a sync's frame buffer change writes to FBCR: erase and change, or change alone.
typedef enum vdp_sync_mode {
    /// @brief FBCR gets neither FCM nor FCT at the change (the value 0).
    VDP1_SYNC_MODE_ERASE_CHANGE = 0,
    /// @brief FBCR gets FCM and FCT at the change: a change with no erase (the value 1).
    VDP1_SYNC_MODE_CHANGE_ONLY  = 1
} vdp_sync_mode_t;

/// @brief Reads the VDP1 mode status register.
/// @chip VDP1 (MODr at VDP1_IOREG_BASE)
/// @return The mode status as a vdp1_mode_status_t.
///
/// ### Example
/// @code{.c}
/// vdp1_mode_status_t status = vdp1_mode_status_get();
/// uint16_t raw = status.raw;
/// @endcode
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

/// @brief Reads the VDP1 transfer status register.
/// @chip VDP1 (EDsr at VDP1_IOREG_BASE)
/// @return The transfer status as a vdp1_transfer_status_t.
///
/// ### Example
/// @code{.c}
/// vdp1_transfer_status_t status = vdp1_transfer_status_get();
/// bool done = status.cef;
/// @endcode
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

/// @brief Asks for a VDP1 sync, when a transfer list was requested and no sync is running.
/// @details Otherwise it returns at once. The request is made with every interrupt level masked, and
/// the VBLANK-IN and VBLANK-OUT handlers carry it out.
///
/// ### Example
/// @code{.c}
/// vdp1_sync();
/// vdp1_sync_wait();
/// @endcode
extern void vdp1_sync(void);
/// @brief Says whether a VDP1 sync is still running.
/// @details Unmasks every interrupt level while it reads the flag, then puts the mask back.
/// @return true while the sync runs.
///
/// ### Example
/// @code{.c}
/// bool busy = vdp1_sync_busy();
/// @endcode
extern bool vdp1_sync_busy(void);
/// @brief Waits until the VDP1 sync asked for by vdp1_sync() has finished.
/// @details Unmasks every interrupt level while it waits, then puts the mask back.
///
/// ### Example
/// @code{.c}
/// vdp1_sync();
/// vdp1_sync_wait();
/// @endcode
extern void vdp1_sync_wait(void);

/// @brief Sets how the VDP1 changes the frame buffers: automatic, variable or fixed.
/// @chip VDP1 (TVMR, PTMR, FBCR)
/// @details Every call clears VBE in the shadow TVMR and writes it to the VDP1.
/// 0: automatic mode, FBCR written with neither FCM nor FCT.
/// Negative: variable mode, at most one frame every -interval fields: -1 is no cap, -2 is 30 Hz on NTSC
/// and
/// 25 Hz on PAL. It waits for the next VBLANK-IN, stops plotting (PTMR), writes FCM and FCT to FBCR and
/// waits for line 0.
/// Positive: fixed mode with this interval; FBCR gets FCM and FCT.
/// @param interval 0 for automatic, negative for a variable cap, positive for a fixed interval.
///
/// ### Example
/// @code{.c}
/// vdp1_sync_interval_set(-2);
/// @endcode
extern void vdp1_sync_interval_set(int8_t interval);
/// @brief Sets whether a sync erases the frame buffer before changing it.
/// @param mode VDP1_SYNC_MODE_ERASE_CHANGE or VDP1_SYNC_MODE_CHANGE_ONLY.
///
/// ### Example
/// @code{.c}
/// vdp1_sync_mode_set(VDP1_SYNC_MODE_CHANGE_ONLY);
/// @endcode
extern void vdp1_sync_mode_set(vdp_sync_mode_t mode);
/// @brief Returns the mode last set by vdp1_sync_mode_set().
/// @return The current vdp_sync_mode_t.
///
/// ### Example
/// @code{.c}
/// vdp_sync_mode_t mode = vdp1_sync_mode_get();
/// @endcode
extern vdp_sync_mode_t vdp1_sync_mode_get(void);

/// @brief Requests a transfer list with no command tables copied, as a put would, and runs the
/// current interval mode's DMA step.
/// @details Waits first for a list still being transferred or committed.
///
/// ### Example
/// @code{.c}
/// vdp1_sync_force_put();
/// @endcode
extern void vdp1_sync_force_put(void);
/// @brief Copies command tables from memory into VDP1 VRAM with the SCU DMA.
/// @chip SCU DMA, writing VDP1 VRAM
/// @details Does nothing when count is 0. Otherwise it waits for a list still being transferred or
/// committed,
/// as every put does. The copy goes to VDP1 VRAM at index * sizeof(vdp1_cmdt_t) bytes; the source is
/// read
/// through its cache-through address.
/// @param cmdts The command tables to copy; must not be NULL.
/// @param count How many to copy; 0 returns without doing anything.
/// @param index The command table index in VDP1 VRAM where the copy starts.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdts[2] = {0};
/// vdp1_sync_cmdt_put(cmdts, 2, 0);
/// @endcode
extern void vdp1_sync_cmdt_put(const vdp1_cmdt_t *cmdts, uint16_t count,
  uint16_t index);
/// @brief Copies the CMDTs of a list into VDP1 VRAM.
/// @details Asserts the list and its cmdts are not NULL, then calls vdp1_sync_cmdt_put().
/// @param cmdt_list The list whose cmdts and count are copied.
/// @param index The CMDT index in VDP1 VRAM where the copy starts.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdts[1] = {0};
/// vdp1_cmdt_list_t list = {0};
/// list.cmdts = cmdts;
/// list.count = 1;
/// vdp1_sync_cmdt_list_put(&list, 0);
/// @endcode
extern void vdp1_sync_cmdt_list_put(const vdp1_cmdt_list_t *cmdt_list,
  uint16_t index);
/// @brief Transfers a CMDT order list to VDP1 via DMA for the next sync cycle.
/// @chip VDP1, through a SCU DMA transfer
/// @param cmdt_orderlist Pointer to the order list to transfer.
/// @details Asserts cmdt_orderlist is not NULL. Triggers the internal sync-put and starts a DMA
/// transfer.
///
/// ### Example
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
///
/// ### Example
/// @code{.c}
/// static const uint16_t colour = 0x8000;
/// vdp1_sync_cmdt_stride_put(&colour, 1, 3, 2);
/// @endcode
extern void vdp1_sync_cmdt_stride_put(const void *buffer, uint16_t count,
  uint16_t cmdt_index, uint16_t index);

/// @brief Blocks until the pending CMDT list transfer to VDP1 has completed.
/// @details Returns immediately if no transfer was requested. Unmasks every interrupt level while it
/// waits, so the transfer's end comes in, then puts the mask back.
///
/// ### Example
/// @code{.c}
/// vdp1_sync_put_wait();
/// @endcode
extern void vdp1_sync_put_wait(void);
/// @brief Commits the transferred CMDT list to VDP1 for rendering.
/// @details Returns if already committed or if no transfer was requested. Waits for the
/// transfer, invokes the render callback, then sets the commit flag with interrupts masked.
///
/// ### Example
/// @code{.c}
/// vdp1_sync_render();
/// @endcode
extern void vdp1_sync_render(void);

/// @brief Sets the callback invoked when a CMDT list transfer is put.
/// @param callback_handler The callback function, or NULL to clear.
/// @param work Opaque pointer passed to the callback.
///
/// ### Example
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
///
/// ### Example
/// @code{.c}
/// vdp1_sync_render_set(NULL, NULL);
/// @endcode
extern void vdp1_sync_render_set(callback_handler_t callback_handler,
  void *work);
/// @brief Sets the callback invoked when a transfer is completed.
/// @param callback_handler The callback function, or NULL to clear.
/// @param work Opaque pointer passed to the callback.
///
/// ### Example
/// @code{.c}
/// vdp1_sync_transfer_over_set(NULL, NULL);
/// @endcode
extern void vdp1_sync_transfer_over_set(callback_handler_t callback_handler,
  void *work);

__END_DECLS

#endif /* !_JANUS_VDP1_H_ */
