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

/// @brief When the variable mode changes the frame buffers (vdp1_sync_change_set()).
typedef enum vdp1_sync_change {
    /// @brief At the first V-blank-in that finds the synced list ended, within the frame rate cap: the default.
    VDP1_SYNC_CHANGE_DRAWN  = 0,
    /// @brief At the V blank that applies the program's next VDP2 commit (vdp2_sync()), or, when the list still draws
    /// there, at the first V blank after it ends (a late change, counted).
    VDP1_SYNC_CHANGE_COMMIT = 1,
    /// @brief The VDP2 commit and the change wait for each other: both at the first V blank that has the commit asked
    /// for and the synced list ended.
    VDP1_SYNC_CHANGE_TOGETHER = 2
} vdp1_sync_change_t;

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
/// The order is put, vdp1_sync_render(), vdp1_sync(). In the fixed and variable intervals, a list put and not
/// rendered is rendered by this call (#1137), which then has vdp1_sync_render()'s waits and its limits on where it is
/// called from; before, its sync never ended. In the automatic interval the VDP1 draws the list by itself, and a sync
/// with no render ends at the next VBLANK-OUT with no render callback.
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
/* The libraries' own looks, which leave the interrupt mask as it is (#1209): whether a sync is still running, and
 * whether a put's transfer end is still to be taken. */
extern bool __vdp1_sync_pending(void);
extern bool __vdp1_sync_put_pending(void);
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
/// 25 Hz on PAL. In the display (from a V blank it waits for it) it stops plotting (PTMR), asks for a change with FCM
/// and FCT in FBCR and returns once that change has come, past line 1 of the next field's display (#983), so a list may
/// start at once: one drawing at the change would be cut by it. The change has the V blank's erase, as every one after
/// it (#1063), so the first list doesn't show what the buffer held, another program's drawing included: of the rows
/// that erase reaches, as below. With VDP1_SYNC_MODE_CHANGE_ONLY set before the call, nothing is erased. The variable
/// mode changes the frame buffers when the list has ended, or with the program's VDP2 commit: vdp1_sync_change_set().
/// Positive: fixed mode with this interval. It writes FCM and FCT to FBCR at once and returns once that change has
/// come (#989): called in the display, up to a field later; in the V blank, when that blank ends, about two lines into
/// the display. Called in the display, that change has the V blank's erase too (#1066), of the rows
/// vdp1_sync_erase_rows_get() gives, though the fixed mode's later ones erase the whole screen: a program that may find
/// something drawn under those rows puts vdp1_sync_erase_cover_set() in its first list. Called in the V blank it erases
/// nothing, as the erase would take a field more: the first list's buffer holds what was drawn there before, unless the
/// automatic mode, whose display erases it, was set.
/// Call it between syncs, before the first list or after vdp1_sync_wait(). A list still synced when it is called with
/// an interval other than 0 loses the rest of its drawing: its sync ends with the change, its render callback called.
/// Both waits, the variable mode's and this one's, poll the V counter and last up to a field or so: call this from
/// the program, not from an interrupt or one of its callbacks.
/// The variable mode erases the buffer it changes to in the V blank (VBE), and the blank has time for only the top
/// rows of the screen: vdp1_sync_erase_rows_get(). Its list covers the rest itself with
/// vdp1_sync_erase_cover_set(), or it keeps what earlier frames drew there (#924).
/// @param interval 0 for automatic, negative for a variable cap, positive for a fixed interval.
///
/// ### Example
/// @code{.c}
/// vdp1_sync_interval_set(-2);
/// @endcode
extern void vdp1_sync_interval_set(int8_t interval);
/// @brief Returns the interval in force, as vdp1_sync_interval_set() takes it.
/// @return 0 for automatic, the one Janus starts with, negative for a variable cap, positive for a fixed interval.
///
/// ### Example
/// @code{.c}
/// const bool automatic = (vdp1_sync_interval_get() == 0);
/// @endcode
extern int8_t vdp1_sync_interval_get(void);
/// @brief Sets whether a sync erases the frame buffer before changing it.
/// @details In the variable mode the erase is the V blank's and reaches only vdp1_sync_erase_rows_get()'s rows: the
/// list covers the rest (vdp1_sync_erase_cover_set()).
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

/* #924. The variable mode (vdp1_sync_interval_set() negative) with the erase (VDP1_SYNC_MODE_ERASE_CHANGE, the
 * default) asks for the frame buffers' change with VBE, FCM and FCT: the VDP1 erases the buffer it changes to in that
 * V blank (VDP1 User's Manual ST-013-R3, 4.2, p. 38), and the blank has time for only so many dots (4.4, Table 4.5,
 * p. 50): at 320 x 224 on NTSC, 58,812 dots, 179 rows of the screen's whole width. What the erase doesn't reach, the
 * list has to cover with polygons before it draws anything else (p. 49): rows below it keep what the buffer held two
 * frames before, and a program on vdp1_sync alone leaves a trail of its sprites there (the OutRunners port, the bottom
 * ~15% of every scene on a US Model 2, 21-12-2026). The emulators erase the whole area at once and show none of it
 * (saturn-chevoz#315).
 *
 * - vdp1_sync_erase_rows_get() gives the rows, from the top, that the erase is sure to reach in the display mode the
 *   program set: Table 4.5's time for an erase area of the screen's whole width from row 0 (vdp1_env_set()'s
 *   erase_points), which is the default's.
 * - vdp1_sync_erase_cover_set() writes the polygon over the rows below them, in the erase's colour, into a command
 *   table the program places in its list after its system clip and local coordinate commands and before anything it
 *   draws, so it paints under every sprite. It is written again when the display mode changes.
 * - libgame2d (frame.c) and libmic3d (render.c) do it for their programs; a program on vdp1_sync alone does it itself.
 * - The automatic and fixed modes erase in a field's display, not in the blank, and VDP1_SYNC_MODE_CHANGE_ONLY erases
 *   nothing: none of them is this limit's.
 *
 * Janus doesn't put the polygon in itself: the list is the program's, from command table 0 where the VDP1 starts, and
 * the polygon has to follow the program's own clip and local coordinates. */
/// @brief Returns the rows of the screen, from the top, that the variable mode's V-blank erase is sure to reach in the
/// display mode the program set (vdp2_tvmd_display_res_set()), committed or not.
/// @details Worked out as Table 4.5 (VDP1 User's Manual ST-013-R3, 4.4, p. 50) is, for an erase area of the screen's
/// whole width from row 0: (the raster's dots - 200) x (the field's rasters - the rasters displayed) dots, an area of
/// (X3 - X1 + 1) x (Y3 - Y1 + 1) x 8, a raster less with interlace. In the list's coordinates: doubled in
/// double-density interlace, whose fields draw every other row. The screen's height where the erase reaches every row
/// (PAL's longer blank); 0 with the exclusive monitor, whose HDTV mode Table 4.5 gives no time for. The console's erase
/// has reached past these rows in every mode measured (#111, #381): they are the time the manual guarantees.
/// @return The rows the erase reaches; the rows from there to the screen's bottom are the list's to cover.
///
/// ### Example
/// @code{.c}
/// // 179 at 320 x 224 on NTSC: rows 179 to 223 are the list's
/// const uint16_t rows = vdp1_sync_erase_rows_get();
/// @endcode
extern uint16_t vdp1_sync_erase_rows_get(void);
/// @brief Writes the polygon that covers the rows the variable mode's V-blank erase doesn't reach.
/// @details A polygon of the erase's colour (vdp1_env_set()'s erase_color, 0000H by default) over the screen's whole
/// width, from vdp1_sync_erase_rows_get()'s row to the bottom, with pre-clipping off. Sets the command, its draw mode,
/// colour and corners; the end bit is cleared and the link (CMDCTRL's JP) is left as it was. Place it after the list's
/// system clip and local coordinate commands and before anything drawn, and write it again when the display mode
/// changes. Where the erase reaches every row it returns false and the polygon is the screen's last row, which the
/// erase painted in the same colour: drawn, it changes nothing; the program may skip it.
/// @param cmdt The command table to write; must not be NULL.
/// @param origin The local coordinates the list set before it (vdp1_cmdt_vtx_local_coord_set()): its corners are the
/// screen's minus these.
/// @return true when there are rows to cover, false when the erase reaches every row.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdts[4] = {0};
/// const int16_vec2_t origin = INT16_VEC2_INITIALIZER(0, 0);
///
/// vdp1_cmdt_system_clip_coord_set(&cmdts[0]);
/// vdp1_cmdt_vtx_system_clip_coord_set(&cmdts[0], INT16_VEC2(319, 223));
/// vdp1_cmdt_local_coord_set(&cmdts[1]);
/// vdp1_cmdt_vtx_local_coord_set(&cmdts[1], origin);
/// // Before any sprite: the rows the blank's erase doesn't reach
/// vdp1_sync_erase_cover_set(&cmdts[2], origin);
/// // ... the frame's sprites, then the end
/// vdp1_cmdt_end_set(&cmdts[3]);
/// @endcode
extern bool vdp1_sync_erase_cover_set(vdp1_cmdt_t *cmdt, int16_vec2_t origin);

/* #906. A program whose VDP2 picture and VDP1 list belong to the same frame, and whose frames take one field or more,
 * needs the list shown with its frame's layers. In the variable mode the change comes at the first V-blank-in that
 * finds the list ended, from vdp1_sync() on: below 60 frames a second that can be a field or more before the
 * program commits the frame's VDP2 registers, and the sprites show a frame ahead of the layers (the OutRunners port's
 * title, on the native). VDP1_SYNC_CHANGE_COMMIT holds the change for the commit:
 *
 * - The list put and rendered (vdp1_sync_render(), which starts its draw into the buffer not shown) and synced
 *   (vdp1_sync()) is shown from the first V blank from then on that applies a VDP2 commit. The console changes the
 *   buffers at that blank's VBLANK-OUT (#604), the same blank whose display shows the committed registers.
 * - The change is asked for in the display (#977), at the later of the two: by vdp2_sync(), when the list has ended, or
 *   by VDP1's sprite draw end, when the commit was asked for first. So the V blank's erase has its bit (TVMR's VBE)
 *   before the blank starts: the console looks at it once, about three quarters of a line in, and a V-blank-in handler
 *   that starts late, or works before it, writes it for nothing and every sprite leaves a trail.
 * - When the list still draws at the commit's V blank, the change comes at the first V blank after it ends: the
 *   commit's layers show for those fields over the list before. vdp1_sync_change_late_get() counts these changes.
 * - A commit asked for in the V-blank-in callback or in the render callback is applied by that same V blank (#617),
 *   but its change is that blank's only when the callback is short and comes in the first half line or so. After the
 *   pads' read (smpc_peripheral_init()) it never does: the change comes a blank later, counted as late. A program
 *   that commits from a callback asks for it in the display instead.
 * - The render callback runs once a list, at the first V-blank-in that finds it ended, after the change is asked for
 *   when it comes there, as in the variable mode.
 * - VDP1's sprite draw end interrupt (SCU_IC_INTERRUPT_SPRITE_END) is Janus's while the option is set, and calls the
 *   handler that was there. A program with its own sets it before vdp1_sync_change_set(). Set after, it takes Janus's
 *   place, and the change of a list that ends after its commit is asked for at the V-blank-in instead, which is in
 *   time unless something holds that interrupt.
 * - No frame rate cap is counted (an interval of -2 or lower is taken as -1): the program's commits pace the frames.
 * - The next list's put (vdp1_sync_cmdt_put() and the others) waits for this list's change, so that its draw never
 *   starts under it. So the program commits a frame's VDP2 registers before it puts the next frame's list, and before
 *   it waits on vdp1_sync_wait(): with no commit to come, either waits for ever. For the same reason no list is put
 *   from the render callback or the V-blank-in callback: they run in the V-blank-in's interrupt, and the sync ends in
 *   the VBLANK-OUT handler, which can't run before that interrupt returns.
 * - Only the variable mode holds the change: the automatic and fixed modes keep theirs.
 *
 * VDP1_SYNC_CHANGE_TOGETHER (#1147) is VDP1_SYNC_CHANGE_COMMIT for a program that goes on with its next frame while
 * the list draws: the same as above, but for a list that still draws at the commit's V blank, where the commit waits for
 * it and the layers never show without their sprites:
 *
 * - vdp2_sync() returns at once and keeps a copy of the registers and of the splits (vdp2/split.h), so the program may
 *   write the next frame's in the meantime. What is written after the call, in the shadow, isn't in this commit; a
 *   register written straight to the chip (EXTEN, vdp2_regs_write_now) is put back by it, for a frame.
 * - The V blank that applies them is the first after the list ends, with the buffers' change. vdp2_sync_busy() is true
 *   and vdp2_sync_wait() waits until then. The V-blank-in-after callback knows it by vdp2_sync_committed().
 * - A list that ends in time loses nothing: the sprite draw end asks for the change in the display, and the handler
 *   applies both in the blank at its end. One that ends during a V blank, after its V-blank-in, goes in the next one.
 *   These waits are not late changes: vdp1_sync_change_late_get() counts only the handler that came too late for VBE.
 * - vdp2_sync() after vdp1_sync(), as in the example: asked for before the list is synced, with a V blank in between,
 *   the commit goes alone, and so does one with no list synced.
 * - What VDP1_SYNC_CHANGE_COMMIT says of the put and of vdp1_sync_wait() holds: the next list's put waits for the change,
 *   and no change comes with no commit asked for. vdp2_sync() first.
 * - Only the registers and the splits wait. The DMA queue (vdp_dma_enqueue) goes at every V blank, and so do the VRAM
 *   and colour RAM writes the program makes itself: write them in the V-blank-in-after callback, by
 *   vdp2_sync_committed().
 * - A list whose drawing never ends holds the commit too, as it holds the sync. Another option, or another interval,
 *   lets it go.
 *
 * A program on vdp_frame.h that sends its registers in the frame's hand-over (VDP_FRAME_REGS_CPU or _DMA) makes no
 * vdp2_sync(): that hand-over is not a commit to this option. */
/// @brief Sets when the variable mode changes the frame buffers: when the list has ended (the default), or with the
/// program's next VDP2 commit.
/// @details Also clears the count of late changes and any change owed to an earlier commit. Set it between syncs, as
/// vdp1_sync_interval_set(): before the first list or after vdp1_sync_wait(). With VDP1_SYNC_CHANGE_COMMIT the list
/// synced with vdp1_sync() is shown from the V blank that applies the next vdp2_sync(), or, when it still draws there,
/// from the first V blank after it ends (counted by vdp1_sync_change_late_get()); the next list's put waits for that
/// change. With VDP1_SYNC_CHANGE_TOGETHER the commit waits for that V blank too, so the registers never show before the
/// list, and nothing is late (#1147). No frame rate cap is counted. The automatic and fixed modes are not affected.
/// VDP1_SYNC_CHANGE_COMMIT and VDP1_SYNC_CHANGE_TOGETHER take the sprite draw end interrupt and unmask it, calling the
/// handler that was set before; VDP1_SYNC_CHANGE_DRAWN gives it back.
/// @param change VDP1_SYNC_CHANGE_DRAWN, VDP1_SYNC_CHANGE_COMMIT or VDP1_SYNC_CHANGE_TOGETHER.
///
/// ### Example
/// @code{.c}
/// extern vdp1_cmdt_t cmdts[64]; // the program's own, filled before each frame
/// extern int count; // the program's own, the number of entries used
///
/// vdp1_sync_interval_set(-1);
/// vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT);
///
/// while (true) {
/// 	// The frame's list, drawn into the buffer not shown
/// 	vdp1_sync_cmdt_put(cmdts, count, 0);
/// 	vdp1_sync_render();
/// 	vdp1_sync();
/// 	// The frame's VDP2 registers in the shadow, then committed: the list is shown with them
/// 	vdp2_sync();
/// 	vdp2_sync_wait();
/// }
/// @endcode
///
/// At a field a frame, with nothing to wait for but the next list's put:
/// @code{.c}
/// extern vdp1_cmdt_t cmdts[64]; // the program's own, filled before each frame
/// extern int count; // the program's own, the number of entries used
///
/// static volatile bool frame_colours; // set with each frame's vdp2_sync()
///
/// static void
/// vblank_in_after(void *work)
/// {
/// 	(void)work;
///
/// 	if (vdp2_sync_committed() && frame_colours) {
/// 		// this V blank shows the frame: its colour RAM and cells go now
/// 		frame_colours = false;
/// 	}
/// }
///
/// static void
/// game_run(void)
/// {
/// 	vdp_sync_vblank_in_after_set(vblank_in_after, NULL);
/// 	vdp1_sync_interval_set(-1);
/// 	vdp1_sync_change_set(VDP1_SYNC_CHANGE_TOGETHER);
///
/// 	while (true) {
/// 		// the game's frame, into the program's own tables
/// 		vdp1_sync_cmdt_put(cmdts, count, 0); // waits for the last list's change
/// 		vdp1_sync_render();
/// 		vdp1_sync();
/// 		// the frame's VDP2 registers into the shadow
/// 		frame_colours = true;
/// 		vdp2_sync(); // returns at once
/// 	}
/// }
/// @endcode
extern void vdp1_sync_change_set(vdp1_sync_change_t change);
/// @brief Returns when the variable mode changes the frame buffers, as vdp1_sync_change_set() last set it.
/// @return VDP1_SYNC_CHANGE_DRAWN, VDP1_SYNC_CHANGE_COMMIT or VDP1_SYNC_CHANGE_TOGETHER.
///
/// ### Example
/// @code{.c}
/// bool held = (vdp1_sync_change_get() == VDP1_SYNC_CHANGE_COMMIT);
/// @endcode
extern vdp1_sync_change_t vdp1_sync_change_get(void);
/// @brief Returns how many of the variable mode's changes came at a later V blank than their own, since
/// vdp1_sync_change_set() or the start.
/// @details Two things make a change late. With VDP1_SYNC_CHANGE_COMMIT, a list that still drew at the commit's
/// V blank: the commit's layers showed over the list before until it ended (with VDP1_SYNC_CHANGE_TOGETHER the commit
/// waits, and it isn't counted). In every option, a V-blank-in handler
/// that started too late for the blank's erase, as with interrupts masked over the V-blank-in: the change waits for
/// the next blank, because one without its erase would leave the old frame's sprites under the new ones.
/// @return The count of late changes.
///
/// ### Example
/// @code{.c}
/// const uint32_t late = vdp1_sync_change_late_get();
/// @endcode
extern uint32_t vdp1_sync_change_late_get(void);

/* #1211. In the variable mode a list that ends just after V-blank-in waits a whole field for its change, though the
 * console still takes it in that V blank (#604): only the erase doesn't come any more (VBE, #977). vdp1_sync_late_set()
 * takes the change there, with no erase, and Janus grows the program's covering polygon to the whole screen in the
 * next list, which draws into the buffer that wasn't erased (#1034).
 *
 * The latest line to ask at, from the V-blank-in's (with one line of the blank left after it): 37 on NTSC and 87 on PAL
 * at 224 lines, 21 and 71 at 240, 55 on PAL at 256. With VDP1_SYNC_CHANGE_TOGETHER the commit goes too, in what is left
 * of the blank: one line less, and vdp1_sync_late_t's commit_lines. A later end waits for the next blank, as without
 * the option.
 *
 * - The program's list has vdp1_sync_erase_cover_set()'s polygon at cover_index in VDP1 VRAM, before anything drawn,
 *   and keeps it there even where the erase reaches every row (PAL): its top is what Janus writes, before each
 *   vdp1_sync_render(). A list that paints the whole screen itself before anything else sets
 *   VDP1_SYNC_LATE_SELF_CLEARING instead.
 * - The polygon's time of drawing over the whole screen goes to the next list: a list that ends late again may take a
 *   field more than it did.
 * - The render callback, when the change is taken from the draw end, is called from the VDP1's sprite draw end
 *   interrupt, with the interrupts masked. That interrupt is Janus's while the option is set, as with
 *   VDP1_SYNC_CHANGE_COMMIT: a program with its own handler sets it before, and it is called after Janus's.
 * - With VDP1_SYNC_CHANGE_TOGETHER the V-blank-in-after callback has already run, with vdp2_sync_committed() false, when
 *   the draw end applies the commit: what that callback writes by it goes in committed.
 * - No change is taken with a Stunner (EXTEN's EXLTEN) or in the exclusive monitor modes.
 *
 * Only the variable mode has it: the automatic and fixed modes keep theirs. */
/// @brief cover_index of a list that paints the whole screen itself before it draws anything else.
#define VDP1_SYNC_LATE_SELF_CLEARING UINT16_MAX

/// @brief What vdp1_sync_late_set() needs to know of the program's lists.
typedef struct vdp1_sync_late {
    /// @brief The command table index in VDP1 VRAM of vdp1_sync_erase_cover_set()'s polygon, or
    /// VDP1_SYNC_LATE_SELF_CLEARING.
    uint16_t cover_index;
    /// @brief The local coordinates the polygon was made with (vdp1_sync_erase_cover_set()'s origin).
    int16_vec2_t cover_origin;
    /// @brief With VDP1_SYNC_CHANGE_TOGETHER, the lines of V blank committed needs.
    uint16_t commit_lines;
    /// @brief With VDP1_SYNC_CHANGE_TOGETHER, called after a commit applied from the draw end, in its V blank and with
    /// the interrupts masked: what the V-blank-in-after callback does by vdp2_sync_committed(). May be NULL.
    callback_handler_t committed;
    /// @brief committed's argument.
    void *work;
} vdp1_sync_late_t;

/// @brief Sets whether the variable mode changes the frame buffers in the V blank a list ends in, without the erase.
/// @chip VDP1 (FBCR, and the covering polygon in VRAM), VDP2 (VCNT, and the registers of a held commit)
/// @details Also clears vdp1_sync_change_blank_get()'s count. Set it between syncs, as vdp1_sync_change_set(). Off, the
/// default, a list that ends after its V-blank-in waits for the next one.
/// @param late The program's lists, copied; NULL turns the option off.
///
/// ### Example
/// @code{.c}
/// extern vdp1_cmdt_t cmdts[64]; // clip, local coordinates at (0, 0), then the covering polygon at 2
///
/// vdp1_sync_erase_cover_set(&cmdts[2], INT16_VEC2(0, 0));
/// vdp1_sync_interval_set(-1);
/// vdp1_sync_late_set(&(const vdp1_sync_late_t){ .cover_index = 2 });
/// @endcode
extern void vdp1_sync_late_set(const vdp1_sync_late_t *late);
/// @brief Returns how many of the variable mode's changes were taken in the V blank their list ended in, without the
/// erase, since vdp1_sync_late_set().
/// @return The count.
///
/// ### Example
/// @code{.c}
/// const uint32_t saved = vdp1_sync_change_blank_get();
/// @endcode
extern uint32_t vdp1_sync_change_blank_get(void);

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
/// @brief Copies command tables into a part of VDP1 VRAM that the VDP1 isn't reading, waiting for the last transfer
/// only.
/// @chip SCU DMA, writing VDP1 VRAM
/// @details vdp1_sync_cmdt_put() waits for the list before to be drawn, because this one might go where that one is
/// (#1106). A program that keeps two lists in VRAM, and writes one while the VDP1 draws the other, puts the one it
/// writes with this call: it returns as soon as the transfer before it is over and its own has started, by the same
/// SCU DMA level. It is no part of the sync: nothing is drawn or changed for it, the put callback
/// (vdp1_sync_put_set()) isn't called, and vdp1_sync_render() after it alone draws nothing.
///
/// The VDP1 starts at command 0 and goes where the links (CMDCTRL's JP) take it, so what chooses the list is a command
/// near 0 with an assign or skip-assign link, put as any list, with vdp1_sync_cmdt_put(). The program answers for this:
/// - nothing the VDP1 reads is written: not a command of a list being drawn or still to be drawn, the ones at 0
///   included;
/// - a list named by the commands at 0 is read until the drawing that began with them ends. In the variable and fixed
///   intervals the next vdp1_sync_cmdt_put() waits for that end, and so does vdp1_sync_wait(): after either returns,
///   the list named before is free. In the automatic interval the VDP1 draws from command 0 again every field: the
///   list named before is free once vdp1_sync_wait() has returned for the sync of the commands that name another;
/// - it keeps cmdts as they are until vdp1_sync_put_wait() returns, as with every put.
///
/// The puts and vdp1_sync_render() around it are in order by themselves: this call waits for a vdp1_sync_cmdt_put()'s
/// transfer before it, with that put's callback run; a vdp1_sync_cmdt_put() after it waits for this transfer, as for
/// the list before; and vdp1_sync_render() and vdp1_sync_put_wait() wait for it too, so a list is never started while
/// the commands it jumps to are on their way. In the variable interval, between vdp1_sync_cmdt_put() and
/// vdp1_sync_render() a program still waits for the change (vdp1_sync_wait()), but with
/// VDP1_SYNC_CHANGE_COMMIT, whose put waits for it.
///
/// Call it from the program, not from an interrupt or a callback: the level is the list's, set up from main code.
//? #1106: what these writes into VRAM cost the drawing they come in the middle of isn't measured on the console.
/// @param cmdts The command tables to copy; must not be NULL.
/// @param count How many to copy; 0 returns without doing anything.
/// @param index The command table index in VDP1 VRAM where the copy starts.
///
/// ### Example
/// @code{.c}
/// extern vdp1_cmdt_t lists[2][64]; // the program's own, each ended by a table with its end bit set
/// extern uint16_t count;
/// static vdp1_cmdt_t jump[1]; // command 0: it names the list of the moment
/// static uint32_t next;
///
/// // While the VDP1 draws the other list
/// const uint16_t place = 16 + (next * 64);
///
/// vdp1_sync_cmdt_unread_put(lists[next], count, place);
///
/// // ... the program's other work of the frame ...
///
/// vdp1_sync_wait(); // the frame before is on the screen
/// vdp1_cmdt_link_type_set(&jump[0], VDP1_CMDT_LINK_TYPE_SKIP_ASSIGN);
/// vdp1_cmdt_link_set(&jump[0], place);
/// vdp1_sync_cmdt_put(jump, 1, 0);
/// vdp1_sync_render();
/// vdp1_sync();
///
/// next ^= 1;
/// @endcode
extern void vdp1_sync_cmdt_unread_put(const vdp1_cmdt_t *cmdts, uint16_t count,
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
/// extern vdp1_cmdt_orderlist_t orderlist; // the program's own, set up with vdp1_cmdt_orderlist_init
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

/// @brief In the automatic interval, blocks until the VDP1 has drawn this field and a list can be sent before it starts
/// the next.
/// @chip VDP1 (EDSR's CEF, ST-013-R3 p. 54), VDP2 (VCNT)
/// @param count The command tables the program sends next.
/// @return Whether the VDP1 is idle. False at once when the last field's drawing was cut by the change (EDSR's BEF): the
/// list takes more than a field, the VDP1 never rests, and the automatic interval cuts it short whatever is sent. False
/// too after a field whose drawing ended too late to send the tables.
/// @details In the automatic interval (vdp1_sync_interval_set(0)) the VDP1 draws the tables in its VRAM again every
/// field, fetching them as it draws: a list sent meanwhile comes out half in one field and half in the next (#889). This
/// goes between the frame's work and the put. Double-density interlace needs it, whose fields each take a drawing of
/// their own lines and so the automatic interval (#890); a program in any other mode takes a variable interval
/// (vdp1_sync_interval_set(-1)), whose vdp1_sync_wait() is enough. In the other intervals, and before the first list, it
/// returns true at once.
///
/// It unmasks every interrupt level while it waits, then puts the mask back. A callback that runs long between its
/// return and the put can use up the time it left.
///
/// ### Example
/// @code{.c}
/// extern const vdp1_cmdt_t cmdts[]; // the frame's list, ended by a table with its end bit set
/// extern const uint16_t count;
///
/// vdp1_sync_draw_wait(count);
/// vdp1_sync_cmdt_put(cmdts, count, 0);
/// vdp1_sync_render();
/// vdp1_sync();
/// vdp1_sync_wait();
/// @endcode
extern bool vdp1_sync_draw_wait(uint16_t count);

/// @brief Blocks until the pending CMDT list transfer to VDP1 has completed.
/// @details A vdp1_sync_cmdt_unread_put()'s transfer too. Returns immediately if no transfer was requested. Unmasks
/// every interrupt level while it waits, so the transfer's end comes in, then puts the mask back.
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
/// A list put while the one before is still synced is drawn after it (#1131). A put returns as soon as the list before
/// has ended, at a V-blank-in, and that list's sync ends at the VBLANK-OUT after it. Called in between for the new
/// list, this waits for that VBLANK-OUT, so that the new list's draw isn't cut by the change and its vdp1_sync()
/// isn't taken as the sync before. A program that puts after vdp1_sync_wait() never waits here.
///
/// The wait needs the VBLANK-OUT interrupt: between that V-blank-in and VBLANK-OUT, don't call this from the render
/// callback, from another interrupt's handler at the VBLANK-OUT's level or above (the V-blank-in callback), or with
/// such a mask. It asserts, and without asserts it returns with the list not drawn.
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
 * its level (F, above VBLANK-OUT's E and the SMPC's 8), after the frame
 * buffer change of the fixed and variable modes is written there (#527,
 * #553: written after a long callback, the change came a field late) and
 * after the SMPC's step (#977). With the change held for the commit
 * (vdp1_sync_change_set), a callback that asks for vdp2_sync() takes the
 * change into this V blank if it is still in time for the blank's erase, and
 * into the next one if it isn't (#906, #977). It may take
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
/// @details The callback runs from the VBLANK-IN handler, after the frame buffer change it comes with is
/// written. In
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

/* #1178. How long the VDP1 took with its last list, for a program that keeps its own pace. From the drawing's start to
 * its end, in ticks of the master's FRT (cpu/perf.h):
 *
 * - The start: in the fixed and variable intervals, the write of 01B to PTMR that vdp1_sync_render() makes ("drawing
 *   begins when the register is written", ST-013-R3 4.3, p. 44), whichever call asked for it, vdp1_sync() among them.
 *   In the automatic one, Janus's default, PTMR is 10B and a drawing starts at each change of frame buffers, every
 *   field: the VBLANK-OUT interrupt is taken as that change, when MODR's PTM1 says that PTMR is 10B.
 *   //? The manual doesn't give the change's dot. FBCR can't be written from the first H-blank IN after V-blank OUT to
 *   //? the next one (4.2, p. 38), so it seems to be there, and the start would be up to two lines early.
 * - The end: the sprite draw end interrupt, which the VDP1 raises when it fetches the draw end command (SCU User's
 *   Manual Table 2.1, p. 27). When it hasn't been taken by VBLANK-IN, whose level is higher, what EDSR's CEF says
 *   there.
 *
 * What it is:
 * - VDP1_SYNC_TIME_EXACT: the interrupt, or CEF at VBLANK-IN, found the end.
 * - VDP1_SYNC_TIME_AT_MOST: the end came inside Janus's handlers and was seen when they returned. A program that masks
 *   interrupts, or whose own handlers hold this one, sees it late too, and nothing marks that.
 * - VDP1_SYNC_TIME_AT_LEAST: the drawing was cut by a change of frame buffers, or by the next start, and has no end
 *   (ST-013-R3 4.6, p. 53): what it had at the last VBLANK-IN where it wasn't over.
 * - VDP1_SYNC_TIME_NONE: none has ended yet.
 * - VDP1_SYNC_TIME_UNKNOWN: the FRT's divisor changed during the drawing, the FRT's wraps aren't counted (a
 *   cpu_frt_init() of the program's) or the program set the sprite draw end's handler after vdp1_sync_time_init().
 *
 * A list whose end is never fetched and that no change cuts isn't a drawing that ended: the figure stays the one before
 * it. A drawing that takes several fields is one time. The figure isn't the list's cost alone: what the DMAs and the
 * SH-2 take of the VDP1's VRAM and bus meanwhile is in it. */

/// @brief How vdp1_sync_time_t's ticks are known.
typedef enum vdp1_sync_time_mark {
    VDP1_SYNC_TIME_UNKNOWN,  ///< Not measured: ticks means nothing.
    VDP1_SYNC_TIME_NONE,     ///< No drawing has ended since vdp1_sync_time_init(): ticks means nothing.
    VDP1_SYNC_TIME_EXACT,    ///< Measured from the start to the end.
    VDP1_SYNC_TIME_AT_MOST,  ///< The end was seen late: the drawing took ticks or less.
    VDP1_SYNC_TIME_AT_LEAST  ///< The drawing was cut: it had taken ticks or more.
} vdp1_sync_time_mark_t;

/// @brief The last drawing that ended (vdp1_sync_time_get()).
typedef struct vdp1_sync_time {
    uint32_t ticks;     ///< Its time, in ticks of the FRT: cpu_perf_ticks_us() gives the microseconds.
    uint32_t drawings;  ///< How many have ended since vdp1_sync_time_init(): a new figure changes it.
    uint8_t clock_div;  ///< TCR's CKS1-0 the ticks were counted with, as cpu_perf_ticks_us() takes it.
    uint8_t mark;       ///< How it is known, a vdp1_sync_time_mark_t value.
} vdp1_sync_time_t;

/// @brief Starts measuring the VDP1's drawings. Called by the master, outside interrupt handlers; a second call does
/// nothing.
/// @details A program that doesn't call it links none of it. It calls cpu_perf_init() if the master's counter isn't
/// running, turns the sprite draw end interrupt on and calls the handler that was there: a program with its own sets it
/// first. It puts its handlers over Janus's VBLANK-IN's and VBLANK-OUT's too.
///
/// ### Example
/// @code{.c}
/// vdp1_sync_time_init();
/// @endcode
extern void vdp1_sync_time_init(void);
/// @brief Gives the last drawing that ended. It waits for nothing.
/// @param time Where the figure is stored.
///
/// ### Example
/// @code{.c}
/// vdp1_sync_time_t time;
/// vdp1_sync_time_get(&time);
/// const bool measured = (time.mark >= VDP1_SYNC_TIME_EXACT);
/// const uint32_t us = measured ? cpu_perf_ticks_us(time.ticks, time.clock_div, cpu_perf_clock_get()) : 0;
/// @endcode
extern void vdp1_sync_time_get(vdp1_sync_time_t *time);

__END_DECLS

#endif /* !_JANUS_VDP1_H_ */
