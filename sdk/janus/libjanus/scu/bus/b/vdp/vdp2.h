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
/// @details Returns at once, and does nothing if a sync is already pending. With interrupts masked (level 15) it reads
/// the shadow
/// TVMD's interlace bits 7-6: 2 asks for single-density interlace, 3 for double-density.
///
/// With vdp1_sync_change_set(VDP1_SYNC_CHANGE_TOGETHER), in the VDP1's variable interval (#1147):
/// - the registers and the splits committed are the ones this call finds, not those of the V blank: what the program
///   writes afterwards is the next call's;
/// - a second call while one is pending replaces them (its splits, only if it has any);
/// - asked for while a synced list draws, it is applied at the first V blank after the list ends.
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
/// Its return means the commit was taken, not always that the screen has its registers. With draw_list.h's frames'
/// region in the automatic interval (#1182), a vdp2_sync() made with draw_list_show() is taken at one V blank, where
/// this returns, and its registers are sent at the next one: what the commit before named is read for that field, so
/// VRAM that alternates with each commit needs three places there (page_plane.h, rotation_plane.h, fade.h; #1189).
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
/// @brief Says whether the last V-blank-in's handler applied a vdp2_sync().
/// @details For the V-blank-in-after callback (vdp_sync_vblank_in_after_set), which runs after the commit: true there in
/// the V blank that applied one and in no other, so what has to change in VRAM or colour RAM with the frame is written
/// then (#1147). It stays as it is until the next V-blank-in's handler reaches its commit, so the V-blank-in callback
/// (vdp_sync_vblank_in_set), which runs before it, reads the blank before's.
/// @return Whether that V blank's handler committed the registers.
///
/// ### Example
/// @code{.c}
/// static void
/// vblank_in_after(void *work)
/// {
/// 	(void)work;
///
/// 	if (vdp2_sync_committed()) {
/// 		// this V blank shows the frame: its cells and colours go now
/// 	}
/// }
/// @endcode
extern bool vdp2_sync_committed(void);

__END_DECLS

#endif /* !_JANUS_VDP2_H_ */
