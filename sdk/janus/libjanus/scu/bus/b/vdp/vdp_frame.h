/**
 *    Name:         vdp_frame.h
 *    Description:  A frame's pacing and its V-blank hand-over (#582): how many V-blank-ins a frame lasts, the count
 *                  that runs down at each V-blank-in, a wait for the frame's end, and what the V-blank-in and the
 *                  V-blank-out do for the frame, in their order, each step an option
 *    Version:      0.9.0
 *    Created:      09-12-2026
 *    Modified:     18-12-2026 (0.4.1: an example for every function, #44);
 *                  14-12-2026 (0.2.0: the program's work at every V-blank-out, vdp_frame_out_set, #486)
 *                  15-12-2026 (0.3.0: with the registers by DMA, the rotation tables in the same transfer, #804)
 *                  16-12-2026 (0.4.0: vblank_in_outs; a V-blank-out that runs before the wait resumes counts, #835)
 *                  24-12-2026 (0.5.0: regs_each, #933)
 *                  25-12-2026 (0.6.0: VDP_FRAME_ROTATION_SHOWN, #1041)
 *                  25-12-2026 (0.7.0: after_pass, #1045)
 *                  29-12-2026 (0.8.0: count_at, the count stepped at the V-blank-out, and list_each_wait, #550)
 *                  29-12-2026 (0.9.0: the frame buffer change by the frame's fields, by the drawing's end and by the
 *                              interlaced field, change and change_interlaced, #1206)
 *    Author:       Sebastian Toyos
 *
 *    A field is the time from one V-blank-in to the next. The SCU raises V-blank-in where the display ends and
 *    V-blank-out where it begins (SCU User's Manual 2.2, Figure 2.11, p. 29): between them is the V blank, where
 *    TVSTAT's VBLANK reads 1 (ST-058-R2, TVSTAT, p. 21). With 224 lines it is 39 of NTSC's 263 lines (vdp2/tvmd.h's
 *    diagram; 263 measured on the console, #197), 66612 master cycles at 1708 a line in the 320 mode.
 *
 *    A frame is the program's: it lasts `fields` V-blank-ins, and the program ends it with vdp_frame_wait(). The
 *    count is how many V-blank-ins are left before the frame ends: each V-blank-in takes one from it while it is
 *    above 0, and the late rules below say what it does at 0. vdp_frame_wait() with the count at c (0 or more)
 *    returns after c + 1 V-blank-ins, at the V-blank-out after the last, and leaves the count at fields - 1; with c
 *    below 0 (a frame made up, VDP_FRAME_LATE_MADE_UP) it returns at once and leaves c + fields.
 *
 *    The hand-over, in this order, each step an option of vdp_frame_t:
 *
 *    At the V-blank-in, from Janus's handler (vdp_sync_vblank_in_set's place, before Janus's own VDP2 commit):
 *    1. the VDP2 registers' shadow to VDP2 (regs), once after each frame's end, or once each `fields` V-blank-ins whether the
 *       program ended its frame or not (regs_each): first, so that every register lands
 *       inside the V blank, before the display that reads it;
 *    2. the rotation parameter tables to VRAM (rotation), in the same V blank: with the registers by DMA, in the same
 *       transfer, after them, or in one of their own where no registers are due; otherwise by the CPU,
 *       vdp2_scrn_rotation_tables_sync;
 *    3. the count's step (count_at);
 *    4. vblank_ins counted.
 *    At the end of Janus's V-blank-in handler (vdp_sync_vblank_in_after_set's place), after its own work:
 *    5. the program's callback (vdp_frame_after_set), at its interrupt mask (after_mask), then the mask put back, the
 *       interrupts that waited for it let through (after_pass) and the SCU's IST written (after_ist).
 *    At the V-blank-out (vdp_sync_vblank_out_set's place):
 *    6. FBCR written, or not (change and change_interlaced, vdp_frame_change_t): the manual (ST-013-R3 4.2, p. 38)
 *       says FCM and FCT must be set right after the V-blank OUT interrupt; this happens first, before the first
 *       H-blank-in after it, from which FBCR's access is prohibited until the next H-blank-in (the same page);
 *    7. the program's list (vdp_frame_list_set), once after each frame's end that waited (or after each one, with
 *       list_each_wait); with the count stepped here (count_at), at the first one that finds the count at 0 or below
 *       (with VDP_FRAME_CHANGE_DRAWN, at 0 and with the drawing before ended);
 *    8. the count's step, when count_at is the V-blank-out;
 *    9. the program's work at every V-blank-out (vdp_frame_out_set);
 *    10. vblank_outs counted.
 *
 *    vdp_frame_start() takes Janus's three V-blank callbacks (vdp.h) for these steps: a program that uses it gives
 *    its own V-blank work to vdp_frame_after_set and vdp_frame_list_set. A program that doesn't use it keeps Janus's
 *    V-blank handling as it was: nothing here runs.
 */

#ifndef _JANUS_VDP_FRAME_H_
#define _JANUS_VDP_FRAME_H_

/// @file
/// @brief A frame's pacing and its V-blank hand-over: field count, countdown, wait, and the steps at
/// each
/// V-blank-in and V-blank-out.
/// @details The hand-over, in order, each step an option of vdp_frame_t:
/// V-blank-in: shadow registers to VDP2, rotation tables to VRAM, the count's step, vblank_ins counted;
/// then the program's callback at its interrupt mask, the SCU's IST written, the mask put back.
/// V-blank-out: FBCR written, the program's list, vblank_outs counted.
/// vdp_frame_start() takes Janus's three V-blank callbacks for these steps; a program that doesn't use
/// it
/// keeps Janus's V-blank handling as it was.

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>

#include <sys/callback-list.h>

__BEGIN_DECLS

/// @brief What the count does at 0, at a V-blank-in (@ref vdp_frame_t's late and late_interlaced).
typedef enum vdp_frame_late {
    /// It stays at 0: a frame that ends late isn't made up, and the next one lasts its whole length from its end.
    VDP_FRAME_LATE_KEPT    = 0,
    /// It goes on below 0, one a V-blank-in, to INT8_MIN at most, in frames of late_fields V-blank-ins or more (in
    /// shorter ones it stays at 0): each wait after a late frame returns at once with a frame's length added back,
    /// until the count is 0 or more, so the frames that follow end where they would have.
    VDP_FRAME_LATE_MADE_UP = 1,
    /// It goes back to reload, so the frames' ends keep their place among the fields: with reload at fields - 1 a
    /// frame ends every fields V-blank-ins whatever the program does. In double-density interlace, where the odd and
    /// even fields show different pictures (ST-058-R2, TVMD's LSMD 11, p. 17), a frame of two fields keeps one
    /// picture's two fields together.
    VDP_FRAME_LATE_RELOAD  = 2
} vdp_frame_late_t;

/// @brief At which V-blank the count steps (@ref vdp_frame_t's count_at).
typedef enum vdp_frame_count_at {
    /// At each V-blank-in (step 3): a wait with the count at c returns after c + 1 V-blank-ins.
    VDP_FRAME_COUNT_VBLANK_IN  = 0,
    /// At each V-blank-out (step 8): a wait with the count at c returns after c + 1 V-blank-outs, so one inside the V
    /// blank counts the V blank it is in. The list goes at the first V-blank-out that finds the count at 0 or below,
    /// which is the one that takes it below 0 where the late rule lets it go there. The count is read once the close
    /// callback has ended, so the V-blank-outs that came while it ran are taken from it.
    VDP_FRAME_COUNT_VBLANK_OUT = 1
} vdp_frame_count_at_t;

/// @brief What a V-blank-out writes to the VDP1's FBCR (@ref vdp_frame_t's change and change_interlaced), by
/// FCM (bit 1), FCT (bit 0), DIE (bit 3) and DIL (bit 2) (VDP1 User's Manual ST-013-R3, 4.2, p. 38-43). All but
/// VDP_FRAME_CHANGE_FIXED choose the word themselves and don't look at fbcr_write nor fbcr.
typedef enum vdp_frame_change {
    /// fbcr at every V-blank-out, where fbcr_write; else nothing.
    VDP_FRAME_CHANGE_FIXED  = 0,
    /// The buffers change once a frame, by the count as the V-blank-out finds it. A frame of one V-blank-in (fields 1)
    /// writes 0000, the 1-cycle mode, which changes them every field. A longer one writes nothing while the count is 2
    /// or more, FCM alone at 1 (the manual erase of the next field, p. 41), and FCM and FCT at 0 or below (the manual
    /// change), at every one of them until the frame ends. It needs count_at VDP_FRAME_COUNT_VBLANK_OUT.
    VDP_FRAME_CHANGE_FIELDS = 1,
    /// The buffers change when the VDP1 has ended drawing: with the count at 0, a list waiting and EDSR's CEF (bit 1,
    /// 4.6) at 1, FCM and FCT are written and the list goes; otherwise nothing is written and the list waits, and
    /// @ref vdp_frame_wait returns once it has gone. A drawing found unfinished with FBCR left in the 1-cycle mode,
    /// where the change of every field begins the list again and it never ends, gets one FCM and FCT, and is shown
    /// when it ends. No erase is written: the program's list draws over what was there. It needs count_at
    /// VDP_FRAME_COUNT_VBLANK_OUT, and a late rule that keeps the count at 0.
    VDP_FRAME_CHANGE_DRAWN  = 2,
    /// The 1-cycle mode in double-density interlace: DIE, and DIL as TVSTAT's ODD (ST-058-R2, p. 22) reads at the
    /// V-blank-out, 000CH where it is 1 and 0008H where it is 0 (p. 43), whatever the count holds.
    VDP_FRAME_CHANGE_FIELD  = 3
} vdp_frame_change_t;

/// @brief How the shadow of the VDP2 registers (vdp2/map.h, vdp2_regs_shadow: 180000H to 18011EH, 144 words,
/// ST-058-R2 16.1, Register Map, p. 296-314) goes to VDP2 at the V-blank-in after a frame's end (@ref vdp_frame_t's
/// regs). Every word is written, TVSTAT, HCNT and VCNT among them, which VDP2 doesn't take (read-only, p. 21-22).
typedef enum vdp_frame_regs {
    /// Not sent: the program commits its registers itself (vdp2_sync).
    VDP_FRAME_REGS_NONE = 0,
    /// 144 word writes by the CPU, 180000H first: the handler goes on once the last write has gone.
    VDP_FRAME_REGS_CPU  = 1,
    /// One SCU DMA on regs_level, Janus's transfer (scu_dma_transfer, as its own commit, vdp-internal.c): direct,
    /// from the shadow's memory to 180000H, 2 bytes at a time on the B-bus (SCU User's Manual 2.1, Figure 2.4,
    /// p. 18; the write address add value, Table 3.3, p. 43), 288 bytes, inside every level's count (p. 42). The CPU
    /// goes on while the SCU writes: with regs_wait the step waits for the transfer's end; without, the steps after it
    /// run while it does. The shadow is read from memory as the CPU wrote it: the SH-2's cache writes through (SH7604
    /// Hardware Manual 8.4.2, p. 219), so it isn't purged from the cache first as Janus's own commit does. A transfer
    /// still running on the level is waited for before this one starts, since the level's registers can't be written
    /// while it runs (SCU User's Manual 3.2, p. 43).
    //? What the console's CPU loses to the transfer on its bus is not measured: the native runs it beside the CPU,
    //? a write a cycle (decisions.md, #329).
    VDP_FRAME_REGS_DMA  = 2
} vdp_frame_regs_t;

/// @brief When the rotation parameter tables that vdp2_scrn_rotation_tables_set keeps go to VRAM (@ref
/// vdp_frame_t's rotation): VDP2 reads them in the display (ST-058-R2 6.3, p. 158-159), so they go in the V blank.
/// @details With VDP_FRAME_REGS_DMA the SCU copies them, 60H bytes of each, in the registers' transfer on regs_level
/// (one indirect transfer, the registers first when they are due), and the CPU goes on beside it as for the
/// registers: the CPU's copy, 96 word writes, took 814 master cycles of the V-blank-in handler on the native (#804).
/// Where table A or the tables' memory isn't on a longword, and with the other ways of sending the registers, the CPU
/// copies them (vdp2_scrn_rotation_tables_sync).
typedef enum vdp_frame_rotation {
    /// Never: the program writes them itself.
    VDP_FRAME_ROTATION_NONE      = 0,
    /// At every V-blank-in, whether a frame ended or not.
    VDP_FRAME_ROTATION_EACH      = 1,
    /// At the V-blank-in that sends the registers (regs), with them.
    VDP_FRAME_ROTATION_WITH_REGS = 2,
    /// At every V-blank-in in which RBG0 or RBG1 is on in the VDP2 registers' shadow (BGON's R0ON and R1ON, ST-058-R2
    /// 4.1, p. 48), whether a frame ended or not. No other screen reads the tables (6.3, p. 158-159), so with both off
    /// the copy's time goes to nothing; and what the program has at their place in VRAM stays its own until then.
    VDP_FRAME_ROTATION_SHOWN     = 3
} vdp_frame_rotation_t;

/// @brief The interrupt mask the program's callback runs at when it is the handler's own (@ref vdp_frame_t's
/// after_mask): the V-blank-in's level, 15, at which no other interrupt comes but the NMI (SCU User's Manual Table
/// 2.1, p. 27; SR's I3-I0, SH7604 Hardware Manual 2.1.2, p. 16).
#define VDP_FRAME_MASK_KEEP 0xFF

/// @brief A frame's pacing and its hand-over, in the program's memory, which the V-blank handlers read and write
/// from @ref vdp_frame_start until @ref vdp_frame_stop. @ref vdp_frame_init gives every option a value; the
/// program changes the ones it wants before @ref vdp_frame_start.
typedef struct vdp_frame {
    /// V-blank-ins a frame lasts; the program may change it at any time, the next wait and step take it.
    volatile uint8_t fields;
    /// V-blank-ins left before the frame ends, a signed byte; the program may write it, the next wait takes it.
    volatile int8_t count;

    /// What the count does at 0 outside double-density interlace (@ref vdp_frame_late_t).
    uint8_t late;
    /// What it does at 0 in double-density interlace (TVMD's LSMD 11 in the shadow, ST-058-R2, p. 17).
    uint8_t late_interlaced;
    /// VDP_FRAME_LATE_MADE_UP makes frames up only when they last this many V-blank-ins or more.
    uint8_t late_fields;
    /// The count after 0 with VDP_FRAME_LATE_RELOAD.
    int8_t reload;
    /// At which V-blank the count steps (@ref vdp_frame_count_at_t).
    uint8_t count_at;
    /// Which waits leave the list waiting for its V-blank-out. false: the ones that wait. true: every one, the ones
    /// that return at once too, and the list of one replaces the list of the one before, which is withdrawn while the
    /// close callback runs, so that a list is never sent half written.
    bool list_each_wait;

    /// How the registers go (@ref vdp_frame_regs_t).
    uint8_t regs;
    /// The SCU DMA level of VDP_FRAME_REGS_DMA, 0 to 2.
    uint8_t regs_level;
    /// VDP_FRAME_REGS_DMA waits for its transfer's end before the next step.
    bool regs_wait;
    /// When the registers go. false: once, at the V-blank-in after each frame's end, so that the program's changes of
    /// a frame are seen together. true: at every V-blank-in that finds the count at 0 or below, the last of a frame's
    /// `fields` and each one past it, whether the program ended its frame or not: what a program that sets a register
    /// and then ends no frame wants, and a program in the middle of a late frame has the registers it wrote so far on
    /// the screen.
    bool regs_each;
    /// When the rotation tables go (@ref vdp_frame_rotation_t).
    uint8_t rotation;

    /// The interrupt mask (0 to 15) the program's callback runs at, or VDP_FRAME_MASK_KEEP.
    uint8_t after_mask;
    /// The SCU's interrupts (@ref scu_ic_mask_t's bits, SCU_IC_MASK_NONE for none) that are let through as soon as the
    /// callback ends, at after_mask, and not at the end of the V-blank-in's handler, until which the BIOS keeps them masked
    /// in the SCU's IMS (@ref scu_ic_ihr_set). With SCU_IC_MASK_VBLANK_OUT a callback that lasts past the V-blank-out
    /// has it right after its end, before what the handler still does (an INTBACK sent after the callbacks), and
    /// after_ist can't drop it. Give only sources the program keeps unmasked: one it has masked would come too.
    uint32_t after_pass;
    /// Whether after_ist is written to the SCU's IST after the callback and after after_pass.
    bool after_ist_write;
    /// What is written: a bit at 0 resets that interrupt's status, at 1 keeps it (SCU User's Manual 3.5, Table 3.8,
    /// p. 59). So 0080 drops every interrupt that came during the callback and is still waiting, but the system
    /// manager's (IST7, Figure 3.22, p. 58): the V-blank-out too, when the callback lasts past it. Then the frame has no
    /// V-blank-out, no list and no vblank_outs, and vdp_frame_wait never returns if every callback is as long (#1006,
    /// sdk/tests/vblank_late). A program that wants the others dropped and the V-blank-out kept, late, adds its bit:
    /// SCU_IC_IST_SYSTEM_MANAGER | SCU_IC_IST_VBLANK_OUT, or gives after_pass the V-blank-out.
    uint32_t after_ist;

    /// What a V-blank-out writes to FBCR outside double-density interlace (@ref vdp_frame_change_t); the program may
    /// change it at any time.
    volatile uint8_t change;
    /// What it writes in double-density interlace (TVMD's LSMD 11 in the shadow, ST-058-R2, p. 17).
    volatile uint8_t change_interlaced;
    /// With VDP_FRAME_CHANGE_FIXED, whether fbcr is written to VDP1's FBCR at every V-blank-out.
    bool fbcr_write;
    /// What is written (ST-013-R3 4.2, p. 38: 0000 is the 1-cycle mode, the frame buffers changed every field).
    uint16_t fbcr;

    /// Janus's: whether the word the frame last wrote to FBCR has FCM and FCT at 0, the 1-cycle mode.
    volatile bool one_cycle;
    /// Janus's: @ref vdp_frame_change_wait is waiting, so the V-blank-outs write no FBCR, send no list and step no
    /// count.
    volatile bool held;

    /// Janus's, the program only reads them: how many V-blank-ins and V-blank-outs came since vdp_frame_start.
    volatile uint32_t vblank_ins;
    /// @brief How many V-blank-outs came since vdp_frame_start; the program only reads it.
    volatile uint32_t vblank_outs;
    /// Janus's: vblank_outs as the last V-blank-in found it, which vdp_frame_wait waits past (#835).
    volatile uint32_t vblank_in_outs;
    /// Janus's: a frame ended since the registers last went, and one that waited since its list last went.
    volatile bool regs_due;
    /// @brief Set when a frame ended since the list last went; cleared when the list runs.
    volatile bool list_due;

    /// The program's work at a frame's end (@ref vdp_frame_close_set), after its callback (@ref
    /// vdp_frame_after_set) and at the V-blank-out (@ref vdp_frame_list_set): NULL for none.
    callback_handler_t close;
    /// @brief The work pointer passed to the close callback at the frame's end.
    void *close_work;
    /// @brief The program's callback at the end of each V-blank-in (step 5); NULL for none.
    callback_handler_t after;
    /// @brief The work pointer passed to the after callback at each V-blank-in.
    void *after_work;
    /// @brief The program's work at every V-blank-out (step 8); NULL for none.
    callback_handler_t out;
    /// @brief The work pointer passed to the out callback.
    void *out_work;
    /// @brief The program's list hand-over at the V-blank-out after a frame's end; NULL for none.
    callback_handler_t list;
    /// @brief The work pointer passed to the list callback at the V-blank-out.
    void *list_work;
} vdp_frame_t;

/// @brief Every option of a frame of fields V-blank-ins (1 or more) at its value for a program of Janus's: the count
/// at fields - 1, so the first wait lasts a whole frame; late frames kept, and in double-density interlace the count
/// back to fields - 1 at 0; the count stepped at the V-blank-in and the list asked for only by a wait that waits; the
/// registers by an SCU DMA on level 2, waited for (Janus's own commit's level,
/// vdp_sync.c), after each frame's end; the rotation tables with the registers; the callback at the handler's mask, nothing let through after it, no IST written; no
/// FBCR written (VDP_FRAME_CHANGE_FIXED with fbcr_write false, in both modes: Janus's VDP1 sync writes it,
/// vdp_sync.c); no callbacks.
/// @param frame The frame to initialize.
/// @param fields V-blank-ins the frame lasts, 1 or more.
///
/// ### Example
/// @code{.c}
/// static vdp_frame_t frame;
/// vdp_frame_init(&frame, 2);
/// @endcode
extern void vdp_frame_init(vdp_frame_t *frame, uint8_t fields);

/// @brief The V-blank handlers use frame from now on: Janus's three V-blank callbacks (vdp_sync_vblank_in_set,
/// vdp_sync_vblank_in_after_set, vdp_sync_vblank_out_set) are taken, with interrupts masked while they change.
/// vblank_ins, vblank_outs and what is due start at 0.
/// @param frame The frame whose V-blank handlers are taken.
///
/// ### Example
/// @code{.c}
/// static vdp_frame_t frame;
/// vdp_frame_init(&frame, 2);
/// vdp_frame_start(&frame);
/// @endcode
extern void vdp_frame_start(vdp_frame_t *frame);

/// @brief Janus's three V-blank callbacks cleared: no step runs any more.
///
/// ### Example
/// @code{.c}
/// vdp_frame_stop();
/// @endcode
extern void vdp_frame_stop(void);

/// @brief Ends the frame and waits for the next one's start, by the count (this file's head): reads the count and
/// fields, calls the close callback, asks for the registers at the next V-blank-in; then, with the count below 0,
/// returns false at once, the count plus fields left in it, and the list not asked for (with list_each_wait it is).
/// Otherwise asks for the list at the next V-blank-out, waits count + 1 V-blank-ins and then the V-blank-out after the last of them (run
/// already, where the V-blank-in's handler lasted past it: #835), and returns true with the count at fields - 1.
/// With the count at 0 where it stays at 0 (the late rule), a call inside the V blank (TVSTAT's VBLANK at 1) waits
/// for no V-blank-in: the frame's last V-blank-in has come, it returns at this V blank's V-blank-out.
/// With VDP_FRAME_COUNT_VBLANK_OUT the wait is for count + 1 V-blank-outs, the count read after the close callback.
/// @returns false when the frame was made up and the call returned at once.
/// @param frame The frame to end and wait for.
///
/// ### Example
/// @code{.c}
/// static vdp_frame_t frame;
/// vdp_frame_init(&frame, 2);
/// frame.late = VDP_FRAME_LATE_MADE_UP;
/// frame.late_fields = 1;
/// vdp_frame_start(&frame);
/// if (!vdp_frame_wait(&frame)) {
/// 	// Late frame made up, returned at once.
/// }
/// @endcode
extern bool vdp_frame_wait(vdp_frame_t *frame);

/// @brief The program's work at the frame's end, called by @ref vdp_frame_wait right after it reads the count: a
/// list closed there goes out with this frame. NULL for none.
/// @param frame The frame whose close callback is set.
/// @param handler The callback called at the frame's end, or NULL.
/// @param work The pointer passed to handler, or NULL.
///
/// ### Example
/// @code{.c}
/// static void frame_closed(void *work)
/// {
/// 	// the frame's end: what the program frees for it
/// }
///
/// static void start(void)
/// {
/// 	static vdp_frame_t frame;
/// 	vdp_frame_init(&frame, 2);
/// 	vdp_frame_close_set(&frame, frame_closed, NULL);
/// }
/// @endcode
extern void vdp_frame_close_set(vdp_frame_t *frame, callback_handler_t handler, void *work);

/// @brief The program's callback at the end of each V-blank-in (step 5), from the interrupt, at after_mask. Set with
/// interrupts masked, so a V-blank-in never calls a handler with another one's work. NULL for none: then neither
/// the masks nor the IST are touched.
/// @param frame The frame whose after callback is set.
/// @param handler The callback called at each V-blank-in, or NULL.
/// @param work The pointer passed to handler, or NULL.
///
/// ### Example
/// @code{.c}
/// static void after_vblank_in(void *work)
/// {
/// 	// at the end of each V-blank-in
/// }
///
/// static void start(void)
/// {
/// 	static vdp_frame_t frame;
/// 	vdp_frame_init(&frame, 2);
/// 	vdp_frame_after_set(&frame, after_vblank_in, NULL);
/// }
/// @endcode
extern void vdp_frame_after_set(vdp_frame_t *frame, callback_handler_t handler, void *work);

/// @brief The program's work at every V-blank-out (step 8), after FBCR and the list, from the interrupt: work that
/// would keep a long V-blank-in callback running past the V-blank-out, which then comes inside it and makes a
/// frame's wait miss it (#486). Set with interrupts masked.
/// NULL for none.
/// @param frame The frame whose V-blank-out work is set.
/// @param handler The work called at each V-blank-out, or NULL.
/// @param work The pointer passed to handler, or NULL.
///
/// ### Example
/// @code{.c}
/// static void vblank_out(void *work)
/// {
/// 	// at each V-blank-out
/// }
///
/// static void start(void)
/// {
/// 	static vdp_frame_t frame;
/// 	vdp_frame_init(&frame, 1);
/// 	vdp_frame_out_set(&frame, vblank_out, NULL);
/// 	vdp_frame_start(&frame);
/// }
/// @endcode
extern void vdp_frame_out_set(vdp_frame_t *frame, callback_handler_t handler, void *work);

/// @brief The program's list hand-over at the V-blank-out after a frame's end that waited (step 7), after FBCR:
/// typically a VDP1 command list's transfer. NULL for none.
/// @param frame The frame whose list callback is set.
/// @param handler The callback called at the V-blank-out after a wait, or NULL.
/// @param work The pointer passed to handler, or NULL.
///
/// ### Example
/// @code{.c}
/// static void list(void *work)
/// {
/// 	// the frame's VDP1 list
/// }
///
/// static void start(void)
/// {
/// 	static vdp_frame_t frame;
/// 	vdp_frame_init(&frame, 1);
/// 	vdp_frame_list_set(&frame, list, NULL);
/// 	vdp_frame_start(&frame);
/// }
/// @endcode
extern void vdp_frame_list_set(vdp_frame_t *frame, callback_handler_t handler, void *work);

/// @brief The frame buffer change asked for now, from the program, and the wait for the drawing to end: where EDSR's
/// CEF (bit 1, ST-013-R3 4.6) reads 0, the VDP1 still drawing, FCM and FCT go to FBCR once and the call returns when
/// it reads 1. The write changes the buffers at the next V-blank-out, so the drawing is cut and the VDP1 begins the
/// same list again, this time with no change of every field to cut it. Meanwhile the V-blank-outs write no FBCR, send
/// no list and step no count, which reads count_held, and fields - 1 after. Where CEF reads 1, nothing is done.
/// @param frame The frame whose V-blank-outs are held.
/// @param count_held What the count reads while the call waits, for a callback that looks at it.
/// @returns Whether the VDP1 was drawing, and the call waited.
/// @chip VDP1 (EDSR, FBCR)
///
/// ### Example
/// @code{.c}
/// static vdp_frame_t frame;
/// frame.change = VDP_FRAME_CHANGE_DRAWN;
/// (void)vdp_frame_change_wait(&frame, (int8_t)(frame.fields - 1));
/// @endcode
extern bool vdp_frame_change_wait(vdp_frame_t *frame, int8_t count_held);

/// @brief The registers' step now, outside the hand-over: the shadow to VDP2 as regs says (@ref vdp_frame_regs_t),
/// on SCU DMA level (0 to 2) with VDP_FRAME_REGS_DMA, waited for with wait.
/// @param regs How the shadow goes: CPU, DMA, or NONE.
/// @param level The SCU DMA level (0 to 2) when regs is VDP_FRAME_REGS_DMA.
/// @param wait true to wait for the DMA transfer to finish.
/// @chip VDP2 (180000H, the shadow's 144 words via CPU or SCU DMA).
///
/// ### Example
/// @code{.c}
/// vdp_frame_regs_send(VDP_FRAME_REGS_DMA, 2, true);
/// @endcode
extern void vdp_frame_regs_send(vdp_frame_regs_t regs, uint8_t level, bool wait);

__END_DECLS

#endif /* !_JANUS_VDP_FRAME_H_ */
