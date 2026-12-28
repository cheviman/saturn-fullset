/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP2_H_
#define _JANUS_VDP2_H_

/// @file
/// @brief Declares the VDP2 synchronization functions vdp2_sync, vdp2_sync_wait and vdp2_sync_busy.

#include <vdp2/cram.h>
#include <vdp2/scrn.h>
#include <vdp2/split.h>
#include <vdp2/sprite.h>
#include <vdp2/tvmd.h>
#include <vdp2/usage.h>
#include <vdp2/vram.h>

__BEGIN_DECLS

/// @brief Requests a VDP2 synchronization at the next VBLANK by setting SYNC_FLAG_VDP2_SYNC.
/// @details Returns at once if a sync is already pending. With interrupts masked (level 15) it reads
/// the shadow
/// TVMD's interlace bits 7-6: 2 asks for single-density interlace, 3 for double-density.
///
/// ### Example
/// @code{.c}
/// vdp2_sync();
/// @endcode
extern void vdp2_sync(void);
/// @brief Blocks until the VDP2 synchronization flag is cleared by the handler.
/// @details Spins on SYNC_FLAG_VDP2_SYNC with every interrupt level unmasked (mask 0), then puts the
/// mask back.
///
/// ### Example
/// @code{.c}
/// vdp2_sync_wait();
/// @endcode
extern void vdp2_sync_wait(void);
/// @brief Says whether the VDP2 synchronization asked for by vdp2_sync() is still pending, without waiting.
/// @details Unmasks every interrupt level while it reads the flag, then puts the mask back, as vdp1_sync_busy(): a
/// loop on it ends with the caller's mask raised too. false with no vdp2_sync() asked for.
/// @return true until the V-blank-in handler has committed the registers.
///
/// ### Example
/// @code{.c}
/// vdp2_sync();
///
/// while (vdp2_sync_busy()) {
/// 	// other work, until the registers are in the VDP2
/// }
/// @endcode
extern bool vdp2_sync_busy(void);

__END_DECLS

#endif /* !_JANUS_VDP2_H_ */
