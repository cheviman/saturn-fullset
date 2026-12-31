/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <sys/cdefs.h>

#include <malloc.h>
#include <stdlib.h>
#include <string.h>

#include <cpu/cache.h>
#include <cpu/dmac.h>
#include <cpu/dual.h>
#include <cpu/frt.h>
#include <cpu/intc.h>

#include <scu/ic.h>

#include <vdp.h>
#include <watch.h>

#include <sys/dma-queue-internal.h>
#include <sys/callback-list-internal.h>

#include "vdp-internal.h"
#include "vdp1_time_internal.h"

/* #define VDP_SYNC_DEBUG */

#define SCU_DMA_LEVEL_VDP1  0
#define SCU_DMA_LEVEL_QUEUE 1

#define SCU_MASK_MASK   (SCU_IC_MASK_VBLANK_IN |                               \
                         SCU_IC_MASK_VBLANK_OUT |                              \
                         SCU_IC_MASK_LEVEL_0_DMA_END |                         \
                         SCU_IC_MASK_LEVEL_1_DMA_END |                         \
                         SCU_IC_MASK_LEVEL_2_DMA_END)
#define SCU_MASK_UNMASK (SCU_IC_MASK_ALL & ~SCU_MASK_MASK)

#define SYNC_FLAG_NONE                  (0x00)
#define SYNC_FLAG_VDP1_SYNC             (1 << 0) /* Request to synchronize VDP1 */
#define SYNC_FLAG_VDP1_VBLANK_IN        (1 << 1) /* Enable VDP1 sync VBLANK-IN interrupt */
#define SYNC_FLAG_VDP1_VBLANK_OUT       (1 << 2) /* Enable VDP1 sync VBLANK-OUT outterrupt */
#define SYNC_FLAG_VDP2_SYNC             (1 << 3) /* Request to synchronize VDP1 */
#define SYNC_FLAG_INTERLACE_SINGLE      (1 << 4)
#define SYNC_FLAG_INTERLACE_DOUBLE      (1 << 5)

#define SYNC_FLAG_MASK                  (0x3F)
#define SYNC_FLAG_MASK_V1SVBI           (SYNC_FLAG_VDP1_SYNC | SYNC_FLAG_VDP1_VBLANK_IN)
#define SYNC_FLAG_MASK_V1SVBO           (SYNC_FLAG_VDP1_SYNC | SYNC_FLAG_VDP1_VBLANK_OUT)

#define VDP1_INTERVAL_MODE_AUTO         (0)
#define VDP1_INTERVAL_MODE_FIXED        (1)
#define VDP1_INTERVAL_MODE_VARIABLE     (2)

#define VDP1_FB_MODE_ERASE_CHANGE       (0)
#define VDP1_FB_MODE_CHANGE_ONLY        (1)

#define VDP1_FLAG_IDLE                  (0x00)
#define VDP1_FLAG_REQUEST_XFER_LIST     (1 << 0) /* VDP1 request to transfer list */
#define VDP1_FLAG_REQUEST_COMMIT_LIST   (1 << 1) /* VDP1 request to commit list */
#define VDP1_FLAG_REQUEST_CHANGE        (1 << 2) /* VDP1 request to change frame buffers */
#define VDP1_FLAG_LIST_XFERRED          (1 << 3) /* VDP1 finished transferring list via SCU-DMA */
#define VDP1_FLAG_LIST_COMMITTED        (1 << 4) /* VDP1 finished committing list */
#define VDP1_FLAG_CHANGED               (1 << 5) /* VDP1 changed frame buffers */
#define VDP1_FLAG_MASK                  (0x3F)

#define VDP2_FLAG_IDLE                  (0x00)
#define VDP2_FLAG_REQUEST_COMMIT_REGS   (1 << 0) /* VDP2 request to commit registers */
#define VDP2_FLAG_REGS_COMMITTED        (1 << 1) /* VDP2 finished committing registers */
#define VDP2_FLAG_MASK                  (0x03)

#define TRANSFER_TYPE_BUFFER            (0)
#define TRANSFER_TYPE_ORDERLIST         (1)

#define VDP1_TVMR_VBE                   (0x0008)

#define VDP1_FBCR_NONE                  (0x0000)
#define VDP1_FBCR_FCT                   (0x0001) /* Setting prohibited */
#define VDP1_FBCR_FCM                   (0x0002) /* Erase in the next field */
#define VDP1_FBCR_FCM_FCT               (0x0003) /* Change in next field */
#define VDP1_FBCR_DIL                   (0x0004)
#define VDP1_FBCR_DIE                   (0x0008)
#define VDP1_FBCR_EOS                   (0x0010)

#define VDP1_PTMR_IDLE                  (0x0000)
#define VDP1_PTMR_PLOT                  (0x0001)
#define VDP1_PTMR_AUTO                  (0x0002)

#ifdef VDP_SYNC_DEBUG
#include <sys/cdefs.h>

#include <dbgio/dbgio.h>

#define DEBUG_PRINTF(...) do {                                                 \
    const uint32_t _sr_mask = cpu_intc_mask_get();                             \
                                                                               \
    cpu_intc_mask_set(15);                                                     \
    dbgio_printf(__VA_ARGS__);                                                 \
    dbgio_flush();                                                             \
    cpu_intc_mask_set(_sr_mask);                                               \
} while(false)
#else
#define DEBUG_PRINTF(...)
#endif /* VDP_SYNC_DEBUG */

struct vdp1_mode_table;

typedef void (*vdp1_mode_func_t)(void);
typedef bool (*vdp1_mode_vblank_in_func_t)(void);

struct vdp1_state {
    unsigned int flags:6;
    unsigned int field_count:1;
    unsigned int interval_mode:2;
    unsigned int previous_fb_mode:1;
    unsigned int fb_mode:1;
    unsigned int frame_rate:5;
    /* The frame buffer change asked for was written to FBCR in the display, after the VBLANK-OUT its field began with
     * (#437): see _vdp1_change_requested() */
    unsigned int change_late:1;
    /* #906. The variable mode's change waits for a V-blank-in that applies a VDP2 commit:
     * vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT) */
    unsigned int change_commit:1;
    /* A change that couldn't be asked for in its own V blank, and why: VDP1_CHANGE_OWED_* (#906, #977) */
    unsigned int change_owed:2;
    /* #977. FCM was written alone for this change: the frame buffer that comes back to be drawn on is erased in the
     * display, a field before the change, and VBE's place no longer matters */
    unsigned int erase_asked:1;
    /* #890. The automatic mode has a list, which the VDP1 draws every field from here on */
    unsigned int auto_draws:1;
    /* #1147. With change_commit: the VDP2 commit waits for the list too: VDP1_SYNC_CHANGE_TOGETHER */
    unsigned int change_together:1;
    int8_t frame_count;
    const struct vdp1_mode_table *current_mode;
} __aligned(4);

static_assert(sizeof(struct vdp1_state) == 8);

struct vdp2_state {
    uint8_t flags;
} __aligned(4);

static_assert(sizeof(struct vdp2_state) == 4);

static struct {
    volatile struct vdp1_state vdp1;
    volatile struct vdp2_state vdp2;
    volatile uint8_t flags;
    dma_queue_t dma_queue;
} _state __aligned(16);

static_assert(sizeof(_state) == 28);

/* #906, #977. The changes that came at a later V blank than their own: vdp1_sync_change_late_get() */
static volatile uint32_t _vdp1_change_late_count;

/* struct vdp1_state's change_owed */
#define VDP1_CHANGE_OWED_NONE           (0)
#define VDP1_CHANGE_OWED_DRAWING        (1) /* A commit was applied while the synced list still drew (#906) */
#define VDP1_CHANGE_OWED_ERASE          (2) /* VBE would have been written too late for the blank's erase (#977) */

/* #977. VDP1's sprite draw end, taken for the change held for the commit (_vdp1_sprite_end_claim) */
static scu_ic_ihr_t _vdp1_sprite_end_previous;
static bool _vdp1_sprite_end_claimed;

/* #1147. VDP1_SYNC_CHANGE_TOGETHER: the registers as vdp2_sync() found them, which its V blank sends, so that the
 * program may make the next frame's in the shadow while the commit waits */
static vdp2_ioregs_t _vdp2_held_regs __aligned(16);
static volatile bool _vdp2_held_valid;
/* #1182. The held registers are a list's of draw_list_show(), for the next V blank */
static bool _vdp2_late;
/* #1147. Whether the last V-blank-in's handler applied a commit: vdp2_sync_committed() */
static volatile bool _vdp2_committed;

/* #1211. vdp1_sync_late_set()'s option. Reached through this pointer alone, which only that function sets: a program that
 * doesn't call it links none of the option's code, and pays a look at the pointer where the option has a step */
typedef struct vdp1_late_ops {
    /* VDP1's sprite draw end: the change of a list that ended in this V blank, if there is time */
    void (*draw_end)(void);
    /* The V-blank-in's, too late for VBE: true when it asked for the change without it */
    bool (*vblank)(bool commit_now);
    /* vdp1_sync_render()'s: the covering polygon of the list about to be drawn */
    void (*cover)(void);
} vdp1_late_ops_t;

static const vdp1_late_ops_t *_vdp1_late_ops;

static struct {
    vdp1_sync_late_t config;
    /* The changes taken in the V blank their list ended in: vdp1_sync_change_blank_get() */
    volatile uint32_t count;
    bool on;
    /* A change has gone without its erase: the next list covers the whole screen */
    volatile bool uncovered;
} _vdp1_late;

static scu_dma_handle_t _vdp1_dma_handle;
static scu_dma_handle_t _vdp1_orderlist_dma_handle;
static scu_dma_handle_t _vdp1_stride_dma_handle;

/* #1106. vdp1_sync_cmdt_unread_put() has started a transfer on the list's level since the last one of the sync's: it may
 * still run. Main code's only */
static bool _vdp1_unread_sent;

/* #1131. A put whose list vdp1_sync_render() hasn't marked to be drawn. The VBLANK-OUT that ends the sync of the list
 * before clears the put's flags with that list's, so this is what says there is still a list to render */
static bool _vdp1_put_unrendered;

/* The VBLANK-OUT interrupt's level (vdp1.h, by the render callback: VBLANK-IN's is F and VBLANK-OUT's E): with the mask
 * at it or above, a sync doesn't end */
#define VBLANK_OUT_INTERRUPT_LEVEL 14

static void _dma_queue_init(void);
static void __noinline _dma_queue_transfer(void);

static callback_t _vdp1_put_callback;
static callback_t _vdp1_render_callback;
static callback_t _vdp1_transfer_over_callback;
static callback_t _vblank_in_callback;
static callback_t _vblank_in_after_callback;
static callback_t _vblank_out_callback;
/* The frame list's table and its callbacks (#1025): DMA_QUEUE_REQUESTS_MAX_COUNT of each. The table starts on the
 * boundary dma_queue_table_align() gives its 192 bytes, which the assert below holds to */
#define DMA_TABLE_ALIGN 256

static scu_dma_xfer_t _dma_table[DMA_QUEUE_REQUESTS_MAX_COUNT] __aligned(DMA_TABLE_ALIGN);

/* #1264. The V-blank-ins that have sent the queue (vdp_dma_sent_count_get) */
static volatile uint32_t _dma_sent_count;
static callback_t _dma_callbacks[DMA_QUEUE_REQUESTS_MAX_COUNT];
static callback_list_t _dma_callback_list;

static_assert((sizeof(_dma_table) <= DMA_TABLE_ALIGN) && (sizeof(_dma_table) > (DMA_TABLE_ALIGN / 2)));

/* The table vdp_dma_capacity_set() took from the program's heap, NULL with none: what it gives back */
static scu_dma_xfer_t *_dma_heap_table;

static const uint16_t _fbcr_bits[] = {
    /* Render even-numbered lines */
    0x0008,
    /* Render odd-numbered lines */
    0x000C
};

/* #128. In double-density interlace the VDP1's frame buffer holds one field:
 * FBCR's DIE draws every other line and DIL picks which (VDP1 User's Manual,
 * 4.2, FBCR bits 3 and 2). They are latched at the next frame buffer
 * switch (Table 4.1 lists them among the parameters that change on a frame
 * buffer switch), the drawing after that change is displayed after the change that
 * follows, two fields from now, in a field of the parity scanned now: DIL is
 * the field now (VDP2 TVSTAT ODD, ST-058-R2 p. 22). Every FBCR write a field
 * makes carries them; outside double-density interlace, nothing.
 *
 *? Which field TVSTAT's ODD names at VBLANK-OUT and VBLANK-IN, and so whether
 *? the phase is this one or the other, is not in the manuals; the native
 *? emulator's capture takes each field from the bank drawn for it (#215), so
 *? either phase passes the tests. The console can say. */
static uint16_t
_fbcr_field(void)
{
    if ((_state.flags & SYNC_FLAG_INTERLACE_DOUBLE) != SYNC_FLAG_INTERLACE_DOUBLE) {
        return VDP1_FBCR_NONE;
    }

    return _fbcr_bits[vdp2_tvmd_field_scan_get() & 0x1];
}

/* #1060. The field's bits for a change asked for at any line, from vdp1_sync_interval_set(): _fbcr_field() reads the
 * field in the V blank the change comes in, and the display before that blank is of the other parity (#977,
 * _vdp1_change_pending) */
static uint16_t
_fbcr_change_field(void)
{
    const uint16_t field = _fbcr_field();

    if ((field == VDP1_FBCR_NONE) || vdp2_tvmd_vblank_get()) {
        return field;
    }

    return (field ^ VDP1_FBCR_DIL);
}

/* #437. The render callback runs in the VBLANK-IN handler, at level F, above
 * VBLANK-OUT's E and the SMPC's 8 (SCU User's Manual Table 2.1, p.27): one that
 * takes longer than the V blank holds the VBLANK-OUT handler past the field's
 * line 0. That handler waited for line 0 with vdp2_tvmd_vcount_wait(0), so it
 * waited a whole field more, at level E, and the SMPC's interrupt behind it
 * came after the next VBLANK-IN, when the INTBACK's collection is over (time
 * over, ST-169-R1 p.50): the pads were never read again. With the automatic
 * mode the next VBLANK-IN ran the callback again over that line 0, and the
 * wait never ended.
 *
 * The VBLANK-OUT handlers wait for line 0 only while the V counter is still in
 * the blank; past it, line 0 has come. */
static void
_vdp1_line_0_wait(void)
{
    if (__vdp2_tvmd_vcount_blank()) {
        vdp2_tvmd_vcount_wait(0);
    }
}

/* #604. Where the console changes the frame buffers: at VBLANK-OUT. A write of
 * FCM|FCT anywhere in the V blank, from VBLANK-IN's line to the blank's last
 * (VCNT 224 to 511), is taken by that blank's change, and a write in the
 * display, line 0 included, by the change at the end of its field; the change
 * comes within the H-blank-in after VBLANK-OUT (EDSR's CEF and a mark in the
 * frame buffer agree, 152 of 152 trials; sdk/tests/vdp1_change, SD folder
 * 1-604 vdp1change, 10-12-2026). So nothing read at the VBLANK-OUT interrupt
 * itself sees the change yet: what checks it waits for this line first, two
 * H-blank-ins after VBLANK-OUT. */
#define VDP1_CHANGE_DONE_LINE 2

//? Measured in non-interlace, 320 x 224 on NTSC; double-density interlace,
//? 240 and 256 lines and PAL are not.

/* Whether the line VCNT latched is one the change may still be in. In double-density interlace VCNT holds the line a
 * bit up (vdp2_tvmd_vcount_wait) */
static inline bool __always_inline
_vdp1_change_line_early(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    const uint16_t shift =
      (((vdp2_ioregs->tvmd >> VDP2_TVMD_LSMD_SHIFT) & VDP2_TVMD_LSMD_MASK) == VDP2_TVMD_LSMD_DOUBLE) ? 1 : 0;

    return ((vdp2_tvmd_vcount_get() >> shift) < VDP1_CHANGE_DONE_LINE);
}

static void
_vdp1_change_wait(void)
{
    /* Until the line or past it, not for the line itself as
     * vdp2_tvmd_vcount_wait does: a handler held past the line by another
     * interrupt would wait a whole field. __vdp2_tvmd_vcount_blank latches the
     * counter that vdp2_tvmd_vcount_get reads. */
    while (__vdp2_tvmd_vcount_blank() || _vdp1_change_line_early()) {
    }
}

/* #1263. Before a write of FCM|FCT in the display, for the change at its end. The change of the blank that has just
 * ended takes FBCR some 180 cycles into line 0 (between 1,800 and 1,848 past the VBLANK-OUT interrupt, a line before:
 * the console, #297), and TVSTAT's VBLANK is 0 from the line's start. A write in between made the change at once, with
 * no erase, and VBE, set for a change already made, erased the buffer on the screen at the next blank: its rows went
 * black until the change after it. Two lines at the most, and none for a blank that has started: its first dots are in
 * time (VDP1_VBE_DOTS), and the wait would be the whole of it. */
static void
_vdp1_change_line_wait(void)
{
    while (!__vdp2_tvmd_vcount_blank() && _vdp1_change_line_early()) {
    }
}

/* #983, #989. What vdp1_sync_interval_set() waits for after its write of FCM|FCT: a list started before the change is
 * cut by it, no draw end, CEF never set, and a program that waits for the draw end itself waits for ever. Written in the
 * V blank, the change is this blank's VBLANK-OUT's; written in the display, the next one's, at that field's end (#604). */
static void
_vdp1_change_written_wait(void)
{
    /* vdp2_tvmd_vblank_get() reads the V counter with the display off, where TVSTAT's VBLANK is always 1 */
    if (!vdp2_tvmd_vblank_get()) {
        vdp2_tvmd_vblank_in_next_wait(1);
    }

    _vdp1_change_wait();
}

/* #437. FCM and FCT are taken at the VDP1's field change (VDP1 User's Manual
 * ST-013-R3, 4.2, p.38), and the manual asks for them right after VBLANK-OUT:
 * a change written in a field's display comes at that field's end, not at the
 * VBLANK-OUT already raised. The fixed and variable modes write it from the
 * VBLANK-IN handler before the render callback (#527, #553), but the handler
 * itself may start late: when the write lands in the next field's display
 * (TVSTAT's VBLANK is 0 from VBLANK-OUT on, ST-058-R2 p.21), the VBLANK-OUT
 * handler that runs late after it must not take the change for done, nor
 * clear VBE, whose erase the change asked for. The next VBLANK-IN clears the
 * mark, and the VBLANK-OUT after it ends the sync. A change held for the
 * commit is asked for in the display on purpose (#977,
 * _vdp1_change_display_ask), and goes the same way.
 *
 * With the display off VBLANK reads 1 all the time and the mark is never set:
 * the VBLANK-OUT ends the sync as before. */
static void
_vdp1_change_requested(void)
{
    // The console changes the frame buffers at VBLANK-OUT (#604, VDP1_CHANGE_DONE_LINE): a write anywhere in the
    // V blank is this blank's change, and one after VBLANK-OUT, line 0 included, the next blank's, as this mark
    // takes it. The native does the same since #554 (emu/src/vdp1, latchChange and changeCycle).
    _state.vdp1.change_late = vdp2_tvmd_vblank_out();
}

static void _vdp1_mode_auto_dma(void);
/* #914's, also below, and #1211's */
extern void __loading_vblank_in(void) __weak;
void _vdp2_sync_commit_wait(void);
static void _vdp1_mode_auto_sync_render(void);
static void _vdp1_mode_auto_sprite_end(void);
static bool _vdp1_mode_auto_vblank_in(void);
static void _vdp1_mode_auto_vblank_out(void);

static void _vdp1_mode_fixed_dma(void);
static void _vdp1_mode_fixed_sync_render(void);
static void _vdp1_mode_fixed_sprite_end(void);
static bool _vdp1_mode_fixed_vblank_in(void);
static void _vdp1_mode_fixed_vblank_out(void);

/* All state is kept in struct vdp1_state, and accessed via _state.vdp1.
 *
 * 1. When a command table list (vdp1_cmdt_list) is "put" via
 *    vdp1_sync_cmdt_list_put(), a transfer is initiated. The function blocks
 *    until the transfer is complete. VDP1 plotting starts.
 *
 * 2. When vdp1_sync() is called, SYNC_FLAG_VDP1_SYNC is set.
 *
 * 3. At VBLANK-IN, a check is performed if the VDP1 is still plotting. If so,
 *    the VBLANK-IN interrupt handler returns until the next time it's fired.
 *
 * 4. When the VDP1 is done plotting, VDP1_FLAG_REQUEST_CHANGE is set.
 *    VDP1(TVMR) sets VBE, and sets FCM|FCT to VDP1(FBCR).
 *
 * 5. In VBLANK-OUT, if the request to change frame buffers is set
 *    (VDP1_FLAG_REQUEST_CHANGE), wait for VDP1_CHANGE_DONE_LINE, where the
 *    console's change, made at VBLANK-OUT, is over (#604), then clear VBE from
 *    VDP1(TVMR) (#593). If plotting started before the change, the VDP1 would
 *    abort the plot, resulting in a soft lock. All state is reset at this
 *    point.
 *
 * 6. vdp1_sync_wait() blocks until SYNC_FLAG_VDP1_SYNC is cleared.
 *
 * #977. The console looks at VBE once, about three quarters of a line into the V blank, and at FBCR's FCM and FCT at
 *    the blank's end (#604): a VBE written after that look changes the frame buffers without the erase, and every
 *    sprite leaves a trail. So step 4's writes are the V-blank-in handler's first work, before the SMPC's step and
 *    the callbacks: each mode's vblank_in does them and returns whether the render callback is due, which the handler
 *    calls after the SMPC's step. A handler that starts too late even so (_vdp1_vbe_blank_write) leaves the change
 *    owed, and the VBLANK-OUT handler asks for it in the display (_vdp1_change_display_ask), for the next V blank.
 *
 * #906. With the change held for the commit (vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT)), step 4 also waits for a
 *    VDP2 commit (SYNC_FLAG_VDP2_SYNC, which the V-blank-in handler commits), and no frame rate cap is counted: the
 *    program's commits pace the frames. The change is asked for in the display, as soon as both have come: by
 *    vdp2_sync() or vdp1_sync() when the list has ended, else by VDP1's sprite draw end (#977). What they leave, a
 *    commit asked for in the V blank or a draw end that didn't come through, is the V-blank-in handler's, as in the
 *    other option. A commit that finds the list still drawing leaves the change owed, and it is asked for when the
 *    list ends, late, counted in _vdp1_change_late_count. A commit asked for in the render callback or in the
 *    V-blank-in callback (#617) is found by _vdp1_change_commit_check(), after each. The next list's put waits for
 *    the sync's end (step 5): before it, its draw would start under this list's change.
 *
 * #1131. In the other cases the next list's put returns when the list is ended (step 4), before step 5: its transfer
 *    goes on in that V blank. vdp1_sync_render() for it waits for step 5. There is a commit request standing until
 *    then, and with none the list was not drawn: its flags went with the sync's, which _vdp1_put_unrendered and
 *    _vdp1_put_again() make up for. */
static void _vdp1_mode_variable_dma(void);
static void _vdp1_mode_variable_sync_render(void);
static void _vdp1_mode_variable_sprite_end(void);
static bool _vdp1_mode_variable_vblank_in(void);
static void _vdp1_mode_variable_vblank_out(void);

static void _vdp1_mode_variable_vbe_write(void);
static inline __always_inline bool _vdp1_vbe_blank_write(void);
static bool _vdp1_change_ask(bool commit_now);
static void _vdp1_change_vblank_ask(bool commit_now);
static bool _vdp1_change_pending(void);
static void _vdp1_change_display_ask(void);
static void __noinline _vdp1_change_commit_check(void);

static void _vdp1_sprite_end_claim(void);
static void _vdp2_sync_commit(void);
static void _vdp1_sprite_end_release(void);
static void _vdp1_sprite_end_handler(void);

/* Interface to either of the three modes. Written only by __vdp1_sync_plot_hook_set() */
static struct vdp1_mode_table {
    vdp1_mode_func_t dma;
    vdp1_mode_func_t sync_render;
    vdp1_mode_func_t sprite_end;
    /* The writes the V blank waits for; true when the render callback is due after them (#977) */
    vdp1_mode_vblank_in_func_t vblank_in;
    vdp1_mode_func_t vblank_out;
} _vdp1_mode_table[] = {
    {
        .dma         = _vdp1_mode_auto_dma,
        .sync_render = _vdp1_mode_auto_sync_render,
        .sprite_end  = _vdp1_mode_auto_sprite_end,
        .vblank_in   = _vdp1_mode_auto_vblank_in,
        .vblank_out  = _vdp1_mode_auto_vblank_out
    }, {
        .dma         = _vdp1_mode_fixed_dma,
        .sync_render = _vdp1_mode_fixed_sync_render,
        .sprite_end  = _vdp1_mode_fixed_sprite_end,
        .vblank_in   = _vdp1_mode_fixed_vblank_in,
        .vblank_out  = _vdp1_mode_fixed_vblank_out
    }, {
        .dma         = _vdp1_mode_variable_dma,
        .sync_render = _vdp1_mode_variable_sync_render,
        .sprite_end  = _vdp1_mode_variable_sprite_end,
        .vblank_in   = _vdp1_mode_variable_vblank_in,
        .vblank_out  = _vdp1_mode_variable_vblank_out
    }
};

static void _vdp1_init(void);

static inline __always_inline void _vdp1_request_wait(uint8_t request, uint8_t done);
static inline __always_inline void _vdp1_sync_put(void);
static bool _vdp1_sync_end_wait(void);
static void _vdp1_put_again(void);
static inline __always_inline void _vdp1_dma_call(void);
static inline __always_inline void _vdp1_sync_render_call(void);
static inline __always_inline void _vdp1_sprite_end_call(void);
static inline __always_inline bool _vdp1_vblank_in_call(void);
static inline __always_inline void _vdp1_vblank_out_call(void);

static void _vdp1_dma_transfer(const scu_dma_handle_t *dma_handle);

static void _vdp2_init(void);

static void _vdp1_dma_level_end_handler(void *work);
static inline __always_inline void _vdp1_unread_wait(void);
static void _vblank_in_handler(void);
static void _vblank_out_handler(void);

void
__vdp_sync_init(void)
{
    callback_init(&_vblank_in_callback);
    callback_init(&_vblank_in_after_callback);
    callback_init(&_vblank_out_callback);

    _state.flags = SYNC_FLAG_NONE;

    _dma_queue_init();
    _vdp1_init();
    _vdp2_init();

    vdp_sync_vblank_in_clear();
    vdp_sync_vblank_in_after_clear();
    vdp_sync_vblank_out_clear();

    scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_IN, _vblank_in_handler);
    scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_OUT, _vblank_out_handler);

    scu_ic_mask_chg(SCU_MASK_UNMASK, SCU_IC_MASK_NONE);
}

bool
vdp_dma_enqueue(void *dst, const void *src, size_t len)
{
    /* #1154. At the call, not at the V-blank-in that runs the list, where a pair the SCU doesn't take holds the
     * engine and the master for good (#286). A copy of 0 bytes queues nothing and is not looked at, nor is one
     * that takes more transfers than the whole list holds, which is answered false (SIZE_MAX, #797): by the
     * capacity, not the room, which the V-blank-in changes */
    if ((len != 0) && (VDP_DMA_XFER_COUNT(len) <= (size_t)_state.dma_queue.capacity)) {
        __scu_dma_check("vdp_dma_enqueue", (uintptr_t)dst, (uintptr_t)src, len, SIZE_MAX);
    }

    /* A transfer of SCU_DMA_LEVEL_QUEUE moves at most VDP_DMA_XFER_MAX bytes
     * (vdp.h): an indirect entry's count has 20 bits, 100000H (#796). A copy is
     * queued whole or not at all (#809): the room for every transfer is asked
     * first, with interrupts masked until the last one is in, so no handler
     * takes it meanwhile and dma_queue_enqueue can't refuse a part. */
    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    const bool queued = (VDP_DMA_XFER_COUNT(len) <=
        (size_t)(_state.dma_queue.capacity - _state.dma_queue.count));

    while (queued && (len > 0)) {
        const size_t part = (len > VDP_DMA_XFER_MAX) ? VDP_DMA_XFER_MAX : len;

        dma_queue_enqueue(&_state.dma_queue, dst, src, part);

        dst = (uint8_t *)dst + part;
        src = (const uint8_t *)src + part;
        len -= part;
    }

    cpu_intc_mask_set(sr_mask);

    return queued;
}

uint32_t
vdp_dma_count_get(void)
{
    return _state.dma_queue.count;
}

uint32_t
vdp_dma_sent_count_get(void)
{
    return _dma_sent_count;
}

bool
vdp_dma_xfer_enqueue(void *dst, const void *src, size_t len)
{
    /* #1154, as vdp_dma_enqueue. A len of 0 or past an entry's largest is refused by the answer, as before (#797) */
    if ((len - 1) < SCU_DMA_INDIRECT_LEN_MAX) {
        __scu_dma_check("vdp_dma_xfer_enqueue", (uintptr_t)dst, (uintptr_t)src, len, len);
    }

    return (dma_queue_enqueue(&_state.dma_queue, dst, src, len) == 0);
}

bool
vdp_dma_capacity_set(uint16_t capacity)
{
    assert(capacity > 0);

    scu_dma_xfer_t * const table = memalign(dma_queue_table_align(capacity), sizeof(scu_dma_xfer_t) * capacity);

    if (table == NULL) {
        return false;
    }

    if (!vdp_dma_table_set(table, capacity)) {
        free(table);

        return false;
    }

    _dma_heap_table = table;

    return true;
}

bool
vdp_dma_table_set(void *table, uint16_t capacity)
{
    if (!__dma_queue_table_set(&_state.dma_queue, table, capacity)) {
        return false;
    }

    /* The list is no longer in the table a vdp_dma_capacity_set() before took */
    free(_dma_heap_table);

    _dma_heap_table = NULL;

    return true;
}

uint32_t
vdp_dma_capacity_get(void)
{
    return dma_queue_capacity_get(&_state.dma_queue);
}

void
vdp_dma_stride_set(uint8_t stride)
{
    dma_queue_stride_set(&_state.dma_queue, stride);
}

uint8_t
vdp_dma_stride_get(void)
{
    return dma_queue_stride_get(&_state.dma_queue);
}

void
vdp1_sync(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    /* #1137. A list put and not rendered: in the fixed and variable intervals nothing else starts its draw, and its
     * sync never ended (no change is asked for a list that isn't rendered). It is rendered here. Not in the automatic
     * interval, whose sync ends at the next VBLANK-OUT by itself, and with no render callback. Not for a put made after
     * a rendered list that isn't synced yet (put, render, put, sync): that sync is the rendered list's */
    if (_vdp1_put_unrendered && (_state.vdp1.interval_mode != VDP1_INTERVAL_MODE_AUTO) &&
        (((_state.vdp1.flags & VDP1_FLAG_REQUEST_COMMIT_LIST) != VDP1_FLAG_REQUEST_COMMIT_LIST) ||
         ((_state.flags & SYNC_FLAG_VDP1_SYNC) == SYNC_FLAG_VDP1_SYNC))) {
        vdp1_sync_render();
    }

    if ((_state.flags & SYNC_FLAG_VDP1_SYNC) == SYNC_FLAG_VDP1_SYNC) {
        return;
    }

    if ((_state.vdp1.flags & VDP1_FLAG_REQUEST_XFER_LIST) != VDP1_FLAG_REQUEST_XFER_LIST) {
        return;
    }

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    _state.flags |= SYNC_FLAG_MASK_V1SVBI | SYNC_FLAG_MASK_V1SVBO;

    /* #977. A commit asked for before this sync, with the list ended meanwhile */
    _vdp1_change_display_ask();

    cpu_intc_mask_set(sr_mask);

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

bool
vdp2_sync_busy(void)
{
    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(0);

    const bool busy = ((_state.flags & SYNC_FLAG_VDP2_SYNC) == SYNC_FLAG_VDP2_SYNC);

    cpu_intc_mask_set(sr_mask);

    return busy;
}

bool
vdp2_sync_committed(void)
{
    return _vdp2_committed;
}

bool
vdp1_sync_busy(void)
{
    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(0);

    const bool busy = ((_state.flags & SYNC_FLAG_VDP1_SYNC) == SYNC_FLAG_VDP1_SYNC);

    cpu_intc_mask_set(sr_mask);

    return busy;
}

/* #1209. vdp1_sync_busy()'s flag, one byte read whole, with the interrupt mask left as it is, for the libraries that
 * look from code that may have it raised (render_list_call, draw_list). vdp1_sync_busy() unmasks, so a loop on it ends
 * with the caller's mask raised, and a V blank that is pending runs its handlers inside the caller's masked part */
bool
__vdp1_sync_pending(void)
{
    return ((_state.flags & SYNC_FLAG_VDP1_SYNC) == SYNC_FLAG_VDP1_SYNC);
}

/* #1209. A put whose transfer's end hasn't been taken: the next put waits for that interrupt (_vdp1_sync_put), for ever
 * with a mask that shuts it out */
bool
__vdp1_sync_put_pending(void)
{
    return ((_state.vdp1.flags & (VDP1_FLAG_REQUEST_XFER_LIST | VDP1_FLAG_LIST_XFERRED)) == VDP1_FLAG_REQUEST_XFER_LIST);
}

void
vdp1_sync_wait(void)
{
    WATCH_SCOPE("vdp1_sync_wait: the VDP1's list");

    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(0);

    while ((_state.flags & SYNC_FLAG_VDP1_SYNC) == SYNC_FLAG_VDP1_SYNC) {
    }

    cpu_intc_mask_set(sr_mask);

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

/* The state of the mode an interval asks for. Called with interrupts masked, before FBCR is written for it and under the
 * same mask (#1060): the VBLANK handlers go by it, and one that came between the two wrote FBCR for the mode being left.
 * In double-density interlace that was the automatic mode's write of every VBLANK-OUT (#128), FCM at 0 over the change
 * just asked for, and nothing wrote FBCR again until a list ended: with the buffers changing every field, one that took
 * longer than its field never did. */
static void
_vdp1_interval_state_set(uint8_t mode, uint8_t frame_rate)
{
    /* #1137. A put the automatic interval synced with no render has been drawn by it: not one for the next mode's
     * vdp1_sync() to render again */
    if ((_state.vdp1.interval_mode == VDP1_INTERVAL_MODE_AUTO) &&
        ((_state.vdp1.flags & VDP1_FLAG_REQUEST_XFER_LIST) != VDP1_FLAG_REQUEST_XFER_LIST)) {
        _vdp1_put_unrendered = false;
    }

    _state.vdp1.interval_mode = mode;
    _state.vdp1.current_mode = &_vdp1_mode_table[mode];
    _state.vdp1.auto_draws = 0;
    _state.vdp1.change_late = 0;
    _state.vdp1.change_owed = VDP1_CHANGE_OWED_NONE;
    _state.vdp1.erase_asked = 0;
    /* #1211. The setter's change erases */
    _vdp1_late.uncovered = false;

    if (mode == VDP1_INTERVAL_MODE_AUTO) {
        return;
    }

    _state.vdp1.frame_rate = frame_rate;
    _state.vdp1.frame_count = 0;

    /* A list synced and not shown yet (libgame2d's setFrameSync() may leave one): the change the setter asks for is its
     * change too, and the VBLANK-OUT after it ends its sync. The mode being left did it while the setter waited; left
     * for the new one to do, it would wait for the end of a list this change may have cut */
    if (((_state.flags & SYNC_FLAG_VDP1_SYNC) == SYNC_FLAG_VDP1_SYNC) &&
        ((_state.vdp1.flags & VDP1_FLAG_REQUEST_COMMIT_LIST) == VDP1_FLAG_REQUEST_COMMIT_LIST)) {
        _state.vdp1.flags |= VDP1_FLAG_REQUEST_CHANGE;

        _vdp1_change_requested();
    }
}

int8_t
vdp1_sync_interval_get(void)
{
    /* Written by the program's calls only, as vdp1_sync_mode_get()'s */
    switch (_state.vdp1.interval_mode) {
    case VDP1_INTERVAL_MODE_FIXED:
        return (int8_t)_state.vdp1.frame_rate;
    case VDP1_INTERVAL_MODE_VARIABLE:
        return (int8_t)(-_state.vdp1.frame_rate - 1);
    default:
        return 0;
    }
}

void
vdp1_sync_interval_set(int8_t interval)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    const uint32_t sr_mask = cpu_intc_mask_get();

    if (interval < 0) {
        /* #1063. In the display, where VBE is there before the blank starts, whatever holds the V-blank-in handler: the
         * change then erases as the mode's later ones do (_vdp1_change_display_ask), and the first list isn't drawn over
         * what the buffer held. In a V blank it waits for the display after it. The look that counts is the one with
         * interrupts masked: a blank that starts between it and the writes finds them in its first dots, in time
         * (VDP1_VBE_DOTS). The call returns at the same change as when it wrote FBCR in the V blank. And past the lines
         * where the write would still be the last blank's change, which this loop's end falls in (#1263). */
        do {
            cpu_intc_mask_set(sr_mask);

            while (vdp2_tvmd_vblank_get()) {
            }

            cpu_intc_mask_set(15);
        } while (vdp2_tvmd_vblank_get());

        _vdp1_change_line_wait();
    } else {
        cpu_intc_mask_set(15);
    }

    _state_vdp1()->shadow_ioregs.tvmr &= ~VDP1_TVMR_VBE;

    if (interval == 0) {
        _vdp1_interval_state_set(VDP1_INTERVAL_MODE_AUTO, 0);

        vdp1_ioregs->tvmr = _state_vdp1()->shadow_ioregs.tvmr;
        vdp1_ioregs->fbcr = VDP1_FBCR_NONE;

        cpu_intc_mask_set(sr_mask);

        return;
    }

    if (interval < 0) {
        /* Normalize the frame rate:
         *  0: no frame rate cap
         *  n: at most one frame every n + 1 fields (_vdp1_mode_variable_vblank_in
         *     changes frame buffers when the count reaches n), so 1 caps at 30 Hz on
         *     NTSC and 25 Hz on PAL, 2 at 20 and 16.7 Hz, 5 at 10 and 8.3 Hz. The cap
         *     counts fields, never 60 Hz: vdp2_tvmd_refresh_rate_get() gives the
         *     rate (#37). */
        _vdp1_interval_state_set(VDP1_INTERVAL_MODE_VARIABLE, -interval - 1);

        /* VBE, or not, by vdp1_sync_mode_set() (#1063) */
        //? The manual has EWDR, EWLR and EWRR switch with the frame buffers (ST-013-R3, System Register Settings Switch
        //? Timing, p. 35). A vdp1_env_set() in the same field as this call, over the values of another program, may have
        //? this erase go by the old ones: not measured on the console. The native takes the registers' at VBLANK-OUT.
        _vdp1_mode_variable_vbe_write();

        /* No drawing starts by itself at the change, as the automatic mode's does */
        vdp1_ioregs->ptmr = VDP1_PTMR_IDLE;
    } else {
        _vdp1_interval_state_set(VDP1_INTERVAL_MODE_FIXED, interval);

        /* #1066. In the display the change has the V blank's erase, as the variable mode's: this change erases nothing
         * else, the mode's own erase being a field of display before its change. In a V blank the console has already
         * looked at VBE (VDP1_VBE_DOTS), and an erase would be the next blank's, a field later: the change stays this
         * blank's, with none */
        if (vdp2_tvmd_vblank_get()) {
            vdp1_ioregs->tvmr = _state_vdp1()->shadow_ioregs.tvmr;
        } else {
            _vdp1_change_line_wait();
            _vdp1_mode_variable_vbe_write();
        }
    }

    vdp1_ioregs->fbcr = VDP1_FBCR_FCM_FCT | _fbcr_change_field();

    cpu_intc_mask_set(sr_mask);

    /* #983, #989. Returns once the change has come, not at line 0 */
    _vdp1_change_written_wait();

    /* #593. VBE goes with its change: a blank with it and no change erases the frame buffer on the screen */
    cpu_intc_mask_set(15);

    _state_vdp1()->shadow_ioregs.tvmr &= ~VDP1_TVMR_VBE;

    vdp1_ioregs->tvmr = _state_vdp1()->shadow_ioregs.tvmr;

    cpu_intc_mask_set(sr_mask);
}

vdp_sync_mode_t
vdp1_sync_mode_get(void)
{
    return _state.vdp1.fb_mode;
}

void
vdp1_sync_mode_set(vdp_sync_mode_t mode)
{
    /* Masked as in vdp1_sync_change_set(): the sprite draw end writes the state's bit fields in the display (#977) */
    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    _state.vdp1.fb_mode = mode;

    cpu_intc_mask_set(sr_mask);
}

void
vdp1_sync_change_set(vdp1_sync_change_t change)
{
    /* The V-blank-in handler writes the same word of the state (its bit fields): masked, neither write is lost */
    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    _state.vdp1.change_commit = (change != VDP1_SYNC_CHANGE_DRAWN) ? 1 : 0;
    _state.vdp1.change_together = (change == VDP1_SYNC_CHANGE_TOGETHER) ? 1 : 0;
    _state.vdp1.change_owed = VDP1_CHANGE_OWED_NONE;
    _state.vdp1.frame_count = 0;

    _vdp1_change_late_count = 0;

    if ((change != VDP1_SYNC_CHANGE_DRAWN) || _vdp1_late.on) {
        _vdp1_sprite_end_claim();
    } else {
        _vdp1_sprite_end_release();
    }

    cpu_intc_mask_set(sr_mask);
}

vdp1_sync_change_t
vdp1_sync_change_get(void)
{
    if (_state.vdp1.change_commit == 0) {
        return VDP1_SYNC_CHANGE_DRAWN;
    }

    return (_state.vdp1.change_together != 0) ? VDP1_SYNC_CHANGE_TOGETHER : VDP1_SYNC_CHANGE_COMMIT;
}

uint32_t
vdp1_sync_change_late_get(void)
{
    return _vdp1_change_late_count;
}

/* #1154. A command list's put is one direct transfer of level 0 into VDP1 VRAM: what the SCU doesn't take stops at
 * the put, naming it */
static inline void __always_inline
_vdp1_cmdt_put_check(const char *func, const vdp1_cmdt_t *cmdts, uint16_t count, uint16_t index)
{
    __scu_dma_check(func, VDP1_VRAM(index * sizeof(vdp1_cmdt_t)), (uintptr_t)cmdts, count * sizeof(vdp1_cmdt_t),
        SCU_DMA_DIRECT_LEN_MAX_LEVEL_0);
}

void
vdp1_sync_force_put(void)
{
    /* Fake a put */
    _vdp1_sync_put();
    _vdp1_dma_call();
}

void
vdp1_sync_cmdt_put(const vdp1_cmdt_t *cmdts, uint16_t count, uint16_t index)
{
    assert(cmdts != NULL);

    if (count == 0) {
        return;
    }

    _vdp1_cmdt_put_check("vdp1_sync_cmdt_put", cmdts, count, index);

    _vdp1_sync_put();

    scu_dma_handle_t * const dma_handle = &_vdp1_dma_handle;

    dma_handle->dnr = CPU_CACHE_THROUGH | (uintptr_t)cmdts;
    dma_handle->dnw = VDP1_VRAM(index * sizeof(vdp1_cmdt_t));
    dma_handle->dnc = count * sizeof(vdp1_cmdt_t);

    _vdp1_dma_transfer(dma_handle);
}

void
vdp1_sync_cmdt_unread_put(const vdp1_cmdt_t *cmdts, uint16_t count, uint16_t index)
{
    assert(cmdts != NULL);

    if (count == 0) {
        return;
    }

    _vdp1_cmdt_put_check("vdp1_sync_cmdt_unread_put", cmdts, count, index);

    /* #1106. The last transfer and nothing else: the sync's state is left as it is, so no list's drawing or change is
     * waited for. A put's transfer is waited for by its end handler's flag and not by DSTA, which would leave that
     * handler to be replaced below before it ran: the put would never be taken as sent */
    vdp1_sync_put_wait();

    _vdp1_dma_handle.dnr = CPU_CACHE_THROUGH | (uintptr_t)cmdts;
    _vdp1_dma_handle.dnw = VDP1_VRAM(index * sizeof(vdp1_cmdt_t));
    _vdp1_dma_handle.dnc = count * sizeof(vdp1_cmdt_t);

    _vdp1_unread_sent = true;

    scu_dma_config_start(SCU_DMA_LEVEL_VDP1, &_vdp1_dma_handle, NULL, NULL);
}

void
vdp1_sync_cmdt_list_put(const vdp1_cmdt_list_t *cmdt_list, uint16_t index)
{
    assert(cmdt_list != NULL);
    assert(cmdt_list->cmdts != NULL);

    vdp1_sync_cmdt_put(cmdt_list->cmdts, cmdt_list->count, index);
}

void
vdp1_sync_cmdt_orderlist_put(const vdp1_cmdt_orderlist_t *cmdt_orderlist)
{
    assert(cmdt_orderlist != NULL);

    _vdp1_sync_put();

    scu_dma_handle_t * const dma_handle =
      &_vdp1_orderlist_dma_handle;

    dma_handle->dnw = CPU_CACHE_THROUGH | (uintptr_t)cmdt_orderlist;

    _vdp1_dma_transfer(dma_handle);
}

void
vdp1_sync_cmdt_stride_put(const void *buffer, uint16_t count,
  uint16_t cmdt_index, uint16_t index)
{
    assert(buffer != NULL);

    if (count == 0) {
        return;
    }

    _vdp1_sync_put();

    scu_dma_handle_t * const dma_handle =
      &_vdp1_stride_dma_handle;

    dma_handle->dnr = CPU_CACHE_THROUGH | (uintptr_t)buffer;
    dma_handle->dnw = VDP1_CMD_TABLE(index, cmdt_index);
    dma_handle->dnc = count * sizeof(uint16_t);

    _vdp1_dma_transfer(dma_handle);
}

/* #890. The command tables the SCU's DMA is counted to send in a line. The
 * native sends 107 (2 bytes a cycle of the SH-2, 1708 of them a line at 320
 * dots, 24-12-2026).
 *? The console's rate isn't measured: this is under a sixth of that */
#define VDP1_LINE_CMDTS     16
/* VCNT jumps in the V blank, from the last lines of the display's count to the
 * end of its 9 bits: from here up, the lines to VBLANK-OUT are 512 less it */
#define VDP1_VCNT_JUMPED    400
#define VDP1_VCNT_END       512
/* The least lines of a field, NTSC's */
#define VDP1_FIELD_LINES    262
#define VDP1_FIELD_LINES_PAL 312
/* A count that goes back by more than this is a new field: the jump takes the
 * count below back by a line on NTSC and by about fifty on PAL */
#define VDP1_VCNT_BACK      100

bool
vdp1_sync_draw_wait(uint16_t count)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    if ((_state.vdp1.interval_mode != VDP1_INTERVAL_MODE_AUTO) || (_state.vdp1.auto_draws == 0)) {
        return true;
    }

    /* In double-density interlace VCNT holds the line a bit up (vdp2_tvmd_vcount_wait) */
    const uint16_t shift =
      (((vdp2_ioregs->tvmd >> VDP2_TVMD_LSMD_SHIFT) & VDP2_TVMD_LSMD_MASK) == VDP2_TVMD_LSMD_DOUBLE) ? 1 : 0;
    /* A line for the DMA's setup, and one for the line this one started in */
    const uint32_t lines_needed = (count / VDP1_LINE_CMDTS) + 2;

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(0);

    uint32_t fields = 0;
    uint32_t last_line = 0;
    bool idle = false;

    while (fields < 2) {
        vdp2_tvmd_extern_latch();

        const uint32_t vcnt = vdp2_tvmd_vcount_get() >> shift;
        /* From VBLANK-OUT on, one count up to the next one */
        const uint32_t line = (vcnt >= VDP1_VCNT_JUMPED) ? (vcnt - VDP1_VCNT_END + VDP1_FIELD_LINES) : vcnt;

        if ((line + VDP1_VCNT_BACK) < last_line) {
            fields++;
        }
        last_line = line;

        /* Under the change's line CEF can still be the last field's (_vdp1_change_wait). A PAL field's 51 lines more, and
         * the exclusive monitor's, are counted as gone before the jump: it can wait a field more than it must there */
        if (line < VDP1_CHANGE_DONE_LINE) {
            continue;
        }

        const vdp1_transfer_status_t status = vdp1_transfer_status_get();

        if ((status.cef != 0) && ((line + lines_needed) <= VDP1_FIELD_LINES)) {
            idle = true;
            break;
        }

        /* The last field's drawing was cut by its change (BEF, ST-013-R3 p. 54): this list takes more than a field, so
         * the VDP1 has no rest to wait for, and each field waited is one the program loses */
        if ((status.cef == 0) && (status.bef == 0)) {
            break;
        }
    }

    cpu_intc_mask_set(sr_mask);

    return idle;
}

void
vdp1_sync_put_wait(void)
{
    /* The level first, whatever the flags say: the VBLANK-OUT that ends a sync clears the request of a put made before
     * it too, whose transfer may still be going (#1126) */
    scu_dma_level_wait(SCU_DMA_LEVEL_VDP1);

    if ((_state.vdp1.flags & VDP1_FLAG_REQUEST_XFER_LIST) != VDP1_FLAG_REQUEST_XFER_LIST) {
        return;
    }

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(0);

    _vdp1_request_wait(VDP1_FLAG_REQUEST_XFER_LIST, VDP1_FLAG_LIST_XFERRED);

    cpu_intc_mask_set(sr_mask);
}

void
vdp1_sync_render(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    if ((_state.vdp1.flags & VDP1_FLAG_REQUEST_COMMIT_LIST) == VDP1_FLAG_REQUEST_COMMIT_LIST) {
        /* The same list again, or #1131: a list put before the sync of the one before ended. Its draw goes after that
         * list's change, which would cut it (#527), and its sync after that list's sync, which would swallow it */
        if (!_vdp1_put_unrendered || !_vdp1_sync_end_wait()) {
            return;
        }
    }

    if ((_state.vdp1.flags & VDP1_FLAG_REQUEST_XFER_LIST) != VDP1_FLAG_REQUEST_XFER_LIST) {
        if (!_vdp1_put_unrendered) {
            return;
        }

        _vdp1_put_again();
    }

    _vdp1_request_wait(VDP1_FLAG_REQUEST_XFER_LIST, VDP1_FLAG_LIST_XFERRED);
    _vdp1_put_unrendered = false;

    /* #1106. The list put may jump into commands still on their way */
    _vdp1_unread_wait();

    /* #1211. Before the draw starts, and after the transfer, which writes the polygon as the program made it */
    if (_vdp1_late_ops != NULL) {
        _vdp1_late_ops->cover();
    }

    _vdp1_sync_render_call();

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    _state.vdp1.flags |= VDP1_FLAG_REQUEST_COMMIT_LIST;

    cpu_intc_mask_set(sr_mask);

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

/* The slots below are the master's: the SCU's interrupts that call them (V-blank-in and -out, VDP1's sprite draw
 * end, SCU DMA's level ends) reach the master alone (SCU User's Manual figure 1.2, p. 3), and the rest of this file's
 * state has no guard against the other CPU either. So they are set on the master, which each setter asserts, and
 * read without callback_shared_call's lock: on the V-blank-in that lock made the handler about 200 master cycles
 * longer, enough for libsgl's slIntFunction to run past the V-blank-out in sgl_system's intf_f1_6400 (#781, #794) */
/* #1178. vdp1_time.c's and libmeter's. A program that uses neither links none of the three */
void (*__vdp1_sync_plot_hook_set(void (*hook)(void)))(void)
{
    void (* const plot)(void) = _vdp1_mode_table[VDP1_INTERVAL_MODE_FIXED].sync_render;

    _vdp1_mode_table[VDP1_INTERVAL_MODE_FIXED].sync_render = hook;
    /* Both modes' write is the same: PTMR 01B */
    _vdp1_mode_table[VDP1_INTERVAL_MODE_VARIABLE].sync_render = hook;

    return plot;
}

bool
__vdp1_sync_list_started(void)
{
    return (_state.vdp1.flags & VDP1_FLAG_REQUEST_COMMIT_LIST) == VDP1_FLAG_REQUEST_COMMIT_LIST;
}

bool
__vdp1_sprite_end_calls(scu_ic_ihr_t handler)
{
    return _vdp1_sprite_end_claimed && (_vdp1_sprite_end_previous == handler) &&
        (scu_ic_ihr_get(SCU_IC_INTERRUPT_SPRITE_END) == _vdp1_sprite_end_handler);
}

void
vdp1_sync_put_set(callback_handler_t callback_handler, void *work)
{
    assert(cpu_dual_executor_get() == CPU_MASTER);

    callback_set(&_vdp1_put_callback, callback_handler, work);
}

void
vdp1_sync_render_set(callback_handler_t callback_handler, void *work)
{
    assert(cpu_dual_executor_get() == CPU_MASTER);

    callback_set(&_vdp1_render_callback, callback_handler, work);
}

void
vdp1_sync_transfer_over_set(callback_handler_t callback_handler, void *work)
{
    assert(cpu_dual_executor_get() == CPU_MASTER);

    callback_set(&_vdp1_transfer_over_callback, callback_handler, work);
}

/* #1147. Whether a commit's registers are held from vdp2_sync() on */
static inline bool __always_inline
_vdp2_together(void)
{
    return ((_state.vdp1.change_together != 0) && (_state.vdp1.interval_mode == VDP1_INTERVAL_MODE_VARIABLE));
}

/* #1147. The frame's registers and splits, taken as they are now. With interrupts masked: the V-blank-in handler must
 * not send half of them. A second call before the V blank that applies them replaces them */
static void
_vdp2_hold(void)
{
    memcpy(&_vdp2_held_regs, &_state_vdp2()->shadow_regs, sizeof(_vdp2_held_regs));

    if (__vdp2_split_pend != NULL) {
        __vdp2_split_pend();
    }

    _vdp2_held_valid = true;
}

void
vdp2_sync(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    const bool together = _vdp2_together();

    if (!together && ((_state.flags & (SYNC_FLAG_VDP2_SYNC)) == SYNC_FLAG_VDP2_SYNC)) {
        return;
    }

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    _state.flags &= ~SYNC_FLAG_INTERLACE_SINGLE;
    _state.flags &= ~SYNC_FLAG_INTERLACE_DOUBLE;

    switch ((_state_vdp2()->shadow_regs.tvmd >> 6) & 0x3) {
    case 0x2:
        _state.flags |= SYNC_FLAG_INTERLACE_SINGLE;
        break;
    case 0x3:
        _state.flags |= SYNC_FLAG_INTERLACE_DOUBLE;
        break;
    }

    if (together) {
        _vdp2_hold();
    }

    _state.flags |= SYNC_FLAG_VDP2_SYNC;

    /* #977. The change held for this commit, when its list has ended */
    _vdp1_change_display_ask();

    cpu_intc_mask_set(sr_mask);

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

void
vdp2_sync_wait(void)
{
    WATCH_SCOPE("vdp2_sync_wait: the V-blank-in");

    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(0);

    while ((_state.flags & SYNC_FLAG_VDP2_SYNC) == SYNC_FLAG_VDP2_SYNC) {
    }

    cpu_intc_mask_set(sr_mask);

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

callback_id_t
vdp_dma_callback_add(callback_handler_t callback_handler, void *work)
{
    assert(cpu_dual_executor_get() == CPU_MASTER);

    return callback_list_callback_add(&_dma_callback_list, callback_handler, work);
}

void
vdp_dma_callback_remove(callback_id_t callback_id)
{
    assert(cpu_dual_executor_get() == CPU_MASTER);

    callback_list_callback_remove(&_dma_callback_list, callback_id);
}

void
vdp_sync_vblank_in_set(callback_handler_t callback_handler, void *work)
{
    assert(cpu_dual_executor_get() == CPU_MASTER);

    callback_set(&_vblank_in_callback, callback_handler, work);
}

void
vdp_sync_vblank_out_set(callback_handler_t callback_handler, void *work)
{
    assert(cpu_dual_executor_get() == CPU_MASTER);

    callback_set(&_vblank_out_callback, callback_handler, work);
}

void
vdp_sync_vblank_in_after_set(callback_handler_t callback_handler, void *work)
{
    assert(cpu_dual_executor_get() == CPU_MASTER);

    callback_set(&_vblank_in_after_callback, callback_handler, work);
}

static void
_dma_queue_init(void)
{
    _state.dma_queue.xfer_table = _dma_table;
    _state.dma_queue.count = 0;
    _state.dma_queue.capacity = DMA_QUEUE_REQUESTS_MAX_COUNT;
    _state.dma_queue.stride = DMA_QUEUE_STRIDE_DESTINATION;

    callback_list_init(&_dma_callback_list, _dma_callbacks, DMA_QUEUE_REQUESTS_MAX_COUNT);
}

static void __noinline
_dma_queue_transfer(void)
{
    dma_queue_t * const dma_queue = &_state.dma_queue;

    /* Indirect, each stretch of transfers with the write address add value its
     * destinations take (__dma_queue_transfer, #788) */
    __dma_queue_transfer(dma_queue, SCU_DMA_LEVEL_QUEUE);

    dma_queue_clear(dma_queue);

    /* #1264. After the transfer, which was waited for: what was queued is where it goes */
    _dma_sent_count++;

    /* Each slot taken and cleared in one step: a vdp_dma_callback_add() of a callback of this list between a slot's
     * call and a clear of the whole list was cleared without its call (#781) */
    callback_list_process_clear(&_dma_callback_list);
}

static void
_vdp1_init(void)
{
    const scu_dma_level_cfg_t dma_cfg = {
        .mode            = SCU_DMA_MODE_DIRECT,
        /* Prevent assertion */
        .xfer.direct.len = 0xFFFFFFFF,
        .xfer.direct.dst = 0xFFFFFFFF,
        .xfer.direct.src = 0xFFFFFFFF,
        .space           = SCU_DMA_SPACE_BUS_B,
        .stride          = SCU_DMA_STRIDE_2_BYTES,
        .update          = SCU_DMA_UPDATE_NONE
    };

    const scu_dma_level_cfg_t orderlist_dma_cfg = {
        .mode          = SCU_DMA_MODE_INDIRECT,
        /* Avoid assertion if pointer to indirect table is NULL */
        .xfer.indirect = (void *)0xFFFFFFFF,
        .space         = SCU_DMA_SPACE_BUS_B,
        .stride        = SCU_DMA_STRIDE_2_BYTES,
        .update        = SCU_DMA_UPDATE_NONE
    };

    const scu_dma_level_cfg_t stride_dma_cfg = {
        .mode            = SCU_DMA_MODE_DIRECT,
        /* Prevent assertion */
        .xfer.direct.len = 0xFFFFFFFF,
        .xfer.direct.dst = 0xFFFFFFFF,
        .xfer.direct.src = 0xFFFFFFFF,
        .space           = SCU_DMA_SPACE_BUS_B,
        .stride          = SCU_DMA_STRIDE_32_BYTES,
        .update          = SCU_DMA_UPDATE_WUP
    };

    callback_init(&_vdp1_put_callback);
    callback_init(&_vdp1_render_callback);
    callback_init(&_vdp1_transfer_over_callback);

    _state.vdp1.flags = VDP1_FLAG_IDLE;
    _state.vdp1.current_mode = NULL;
    _state.vdp1.field_count = 0;
    _state.vdp1.previous_fb_mode = VDP1_FB_MODE_ERASE_CHANGE;
    _state.vdp1.fb_mode = VDP1_FB_MODE_ERASE_CHANGE;
    _state.vdp1.frame_rate = 0;
    _state.vdp1.frame_count = 0;
    _state.vdp1.change_late = 0;
    _state.vdp1.change_commit = 0;
    _state.vdp1.change_together = 0;
    _state.vdp1.change_owed = VDP1_CHANGE_OWED_NONE;
    _state.vdp1.erase_asked = 0;

    _vdp1_change_late_count = 0;

    _state.vdp1.interval_mode = VDP1_INTERVAL_MODE_AUTO;

    vdp1_sync_mode_set(VDP1_SYNC_MODE_ERASE_CHANGE);
    vdp1_sync_interval_set(0);

    scu_dma_config_buffer(&_vdp1_dma_handle, &dma_cfg);
    scu_dma_config_buffer(&_vdp1_orderlist_dma_handle, &orderlist_dma_cfg);
    scu_dma_config_buffer(&_vdp1_stride_dma_handle, &stride_dma_cfg);
}

static inline void
_vdp1_transfer_over_process(void)
{
    const vdp1_transfer_status_t transfer_status =
      vdp1_transfer_status_get();

    if ((transfer_status.cef | transfer_status.bef) == 0) {
        callback_call(&_vdp1_transfer_over_callback);
    }
}

/* Waits for what was asked for to be done. The VBLANK-OUT that ends a sync clears both flags: one that came between the
 * caller's look at the request and the first look here left nothing to wait for, and the wait for the done flag alone
 * never ended (#696: the japanese_small sample, stopped there with VBLANK-OUT taken between the two) */
static inline void __always_inline
_vdp1_request_wait(uint8_t request, uint8_t done)
{
    while ((_state.vdp1.flags & (request | done)) == request) {
        WATCH_SCOPE("vdp1_sync: the list before");
    }
}

/* #1106. By DSTA: an unread put has no end callback, so it needs no interrupt */
static inline void __always_inline
_vdp1_unread_wait(void)
{
    if (_vdp1_unread_sent) {
        scu_dma_level_wait(SCU_DMA_LEVEL_VDP1);
    }
}

/* #1131. Waits for the VBLANK-OUT that ends the sync, unless it can't come: in an interrupt's handler at its level or
 * above, or in the render callback. Returns whether it has ended */
static bool
_vdp1_sync_end_wait(void)
{
    WATCH_SCOPE("vdp1_sync_render: the last sync");

    const bool can_end = (cpu_intc_mask_get() < VBLANK_OUT_INTERRUPT_LEVEL) &&
      ((_state.flags & (SYNC_FLAG_VDP1_SYNC | SYNC_FLAG_VDP1_VBLANK_OUT)) != SYNC_FLAG_VDP1_SYNC);

    if (!can_end) {
        assert(!"vdp1_sync_render() before VBLANK-OUT, for a list put before it, with VBLANK-OUT shut out");

        return false;
    }

    while ((_state.flags & SYNC_FLAG_VDP1_SYNC) == SYNC_FLAG_VDP1_SYNC) {
    }

    return true;
}

/* #1131. The put's flags, for a put that the end of the sync before it left with none. Its transfer may still be going,
 * and the flags are only good once it is over: the level is waited for. Its end handler, which calls the put callback, has
 * run by then, unless the program's mask holds it, and then it sets LIST_XFERRED again */
static void
_vdp1_put_again(void)
{
    scu_dma_level_wait(SCU_DMA_LEVEL_VDP1);

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    _state.vdp1.flags |= VDP1_FLAG_REQUEST_XFER_LIST | VDP1_FLAG_LIST_XFERRED;

    cpu_intc_mask_set(sr_mask);
}

static inline void __always_inline
_vdp1_sync_put(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    /* Wait when a previous list is still transferring, or when the VDP1 is
     * rendering. We don't have to wait for request for frame buffer change
     * as at that point, the VDP1 is idling */
    if ((_state.vdp1.flags & VDP1_FLAG_REQUEST_COMMIT_LIST) == VDP1_FLAG_REQUEST_COMMIT_LIST) {
        _vdp1_request_wait(VDP1_FLAG_REQUEST_COMMIT_LIST, VDP1_FLAG_LIST_COMMITTED);

        /* #906. A list held for the commit stays in the buffer being drawn, its commit request standing, until the
         * change: vdp1_sync_render() would find that request and draw nothing of the next list, and a draw started
         * before the change would be cut by it (#527, _vdp1_mode_variable_vblank_out). So the next list waits for the
         * sync's end, at the VBLANK-OUT after the change, which comes with the program's next VDP2 commit */
        if ((_state.vdp1.change_commit != 0) &&
            (_state.vdp1.interval_mode == VDP1_INTERVAL_MODE_VARIABLE)) {
            WATCH_SCOPE("vdp1_sync: the change of list");

            while ((_state.flags & SYNC_FLAG_VDP1_SYNC) == SYNC_FLAG_VDP1_SYNC) {
            }
        }
    }

    /* #1126. After the wait for the list, not instead of it: a put made before the list's change leaves its own
     * transfer on the level, which a second put waits for */
    if ((_state.vdp1.flags & VDP1_FLAG_REQUEST_XFER_LIST) == VDP1_FLAG_REQUEST_XFER_LIST) {
        _vdp1_request_wait(VDP1_FLAG_REQUEST_XFER_LIST, VDP1_FLAG_LIST_XFERRED);
    }

    /* #1137. The level too, request or not: the VBLANK-OUT that ends a sync clears the request of a put made before it,
     * whose transfer may still be going. Left to scu_dma_config_set()'s wait, that transfer's end was taken after the
     * flags below were this put's: LIST_XFERRED set for it with its own transfer still to start, and vdp1_sync_render()
     * drew a list half sent. Waited for here, the end comes before them. An idle level costs no read of DSTA */
    scu_dma_level_wait(SCU_DMA_LEVEL_VDP1);

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    uint8_t state_vdp1_flags;
    state_vdp1_flags = _state.vdp1.flags;

    /* #1126. LIST_COMMITTED stays: it is set only with a list's commit requested, and the V-blank-out that ends the sync
     * clears both. A put before that V-blank-out cleared it, and the next V-blank-in called the render callback a
     * second time for the same list */
    state_vdp1_flags &= ~VDP1_FLAG_LIST_XFERRED;
    state_vdp1_flags |= VDP1_FLAG_REQUEST_XFER_LIST;

    _state.vdp1.flags = state_vdp1_flags;

    _vdp1_put_unrendered = true;

    cpu_intc_mask_set(sr_mask);

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

static inline void __always_inline
_vdp1_dma_call(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    _state.vdp1.current_mode->dma();

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

static inline void __always_inline
_vdp1_sync_render_call(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    _state.vdp1.current_mode->sync_render();

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

static inline void __always_inline
_vdp1_sprite_end_call(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    /* Prevent the VBLANK-OUT interrupt from firing in case the callback
     * from the user runs long enough to be interrupted by the VBLANK-OUT
     * interrupt */
    _state.flags &= ~SYNC_FLAG_VDP1_VBLANK_OUT;

    _state.vdp1.current_mode->sprite_end();

    _state.flags |= SYNC_FLAG_VDP1_VBLANK_OUT;

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

/* No DEBUG_PRINTF here: it would hold VBE past its place (#977) */
static inline bool __always_inline
_vdp1_vblank_in_call(void)
{
    return _state.vdp1.current_mode->vblank_in();
}

static inline void __always_inline
_vdp1_vblank_out_call(void)
{
    _state.vdp1.current_mode->vblank_out();
}

static void
_vdp1_mode_auto_dma(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    vdp1_ioregs->ptmr = VDP1_PTMR_AUTO;

    _state.vdp1.auto_draws = 1;

    _state.vdp1.flags |= VDP1_FLAG_LIST_XFERRED;

    callback_call(&_vdp1_put_callback);
}

static void
_vdp1_mode_auto_sync_render(void)
{
}

static void
_vdp1_mode_auto_sprite_end(void)
{
    _state.vdp1.flags |= VDP1_FLAG_LIST_COMMITTED;

    callback_call(&_vdp1_render_callback);
}

static bool
_vdp1_mode_auto_vblank_in(void)
{
    /* Once a list: a VBLANK-OUT held past line 0 by a long callback leaves the
     * sync to the next one, and this VBLANK-IN came first (#437) */
    return ((_state.vdp1.flags & (VDP1_FLAG_REQUEST_COMMIT_LIST | VDP1_FLAG_LIST_COMMITTED)) ==
            VDP1_FLAG_REQUEST_COMMIT_LIST);
}

static void
_vdp1_mode_auto_vblank_out(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    /* A list synced inside the V blank, after VBLANK-IN, has had no render
     * callback yet: it ends at the VBLANK-OUT after the next VBLANK-IN, which
     * calls it. It ended here without one (19 calls for 20 lists, #79's test)
     * (#437) */
    const uint8_t state_vdp1_flags = _state.vdp1.flags;

    if (((state_vdp1_flags & VDP1_FLAG_REQUEST_COMMIT_LIST) == VDP1_FLAG_REQUEST_COMMIT_LIST) &&
        ((state_vdp1_flags & VDP1_FLAG_LIST_COMMITTED) != VDP1_FLAG_LIST_COMMITTED)) {
        return;
    }

    /* Going from manual to 1-cycle mode requires the FCM and FCT bits to be
     * cleared. Otherwise, we get weird behavior from the VDP1.
     *
     * However, VDP1(FBCR) must not be entirely cleared. This caused a lot
     * of glitching when in double-density interlace mode */
    vdp1_ioregs->fbcr = VDP1_FBCR_NONE | _fbcr_field();

    switch (_state.vdp1.fb_mode) {
    case VDP1_FB_MODE_ERASE_CHANGE:
        vdp1_ioregs->fbcr = VDP1_FBCR_NONE | _fbcr_field();
        break;
    case VDP1_FB_MODE_CHANGE_ONLY:
        vdp1_ioregs->fbcr = VDP1_FBCR_FCM_FCT | _fbcr_field();
        break;
    }

    /* Wait until scanline #0 is reached to avoid the frame buffer change
     * from aborting plotting, resulting in a soft lock */
    _vdp1_line_0_wait();

    _vdp1_transfer_over_process();

    _state.flags &= ~SYNC_FLAG_VDP1_SYNC;

    _state.vdp1.flags &= ~VDP1_FLAG_MASK;
}

static void
_vdp1_mode_fixed_dma(void)
{
    _state.vdp1.flags |= VDP1_FLAG_LIST_XFERRED;

    callback_call(&_vdp1_put_callback);
}

static void
_vdp1_mode_fixed_sync_render(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    vdp1_ioregs->ptmr = VDP1_PTMR_PLOT;
}

static void
_vdp1_mode_fixed_sprite_end(void)
{
    uint8_t state_vdp1_flags;
    state_vdp1_flags = _state.vdp1.flags;

    if ((state_vdp1_flags & VDP1_FLAG_LIST_COMMITTED) != VDP1_FLAG_LIST_COMMITTED) {
        state_vdp1_flags |= VDP1_FLAG_LIST_COMMITTED;

        _state.vdp1.flags = state_vdp1_flags;

        callback_call(&_vdp1_render_callback);
    }
}

/* #977. VBE is 0 in this mode, whose erase is FCM's written alone a field before the change, and the console takes FCM
 * and FCT from anywhere in the V blank (#604): the place of these writes in it doesn't matter */
static bool
_vdp1_mode_fixed_vblank_in(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    /* Cache the state to avoid multiple loads */
    uint8_t state_vdp1_flags;
    state_vdp1_flags = _state.vdp1.flags;

    if ((state_vdp1_flags & VDP1_FLAG_REQUEST_COMMIT_LIST) != VDP1_FLAG_REQUEST_COMMIT_LIST) {
        return false;
    }

    /* A change asked for in the display comes in this V blank, and the
     * VBLANK-OUT after it ends the sync: nothing to count or write (#437). The
     * render callback has run, but for a list that vdp1_sync_interval_set()
     * found synced (#1060, _vdp1_interval_state_set) */
    if ((state_vdp1_flags & VDP1_FLAG_REQUEST_CHANGE) == VDP1_FLAG_REQUEST_CHANGE) {
        _state.vdp1.change_late = 0;

        return ((state_vdp1_flags & VDP1_FLAG_LIST_COMMITTED) != VDP1_FLAG_LIST_COMMITTED);
    }

    const vdp1_transfer_status_t transfer_status =
      vdp1_transfer_status_get();

    const bool list_committed =
      ((state_vdp1_flags & VDP1_FLAG_LIST_COMMITTED) == VDP1_FLAG_LIST_COMMITTED);

    /* The sprite end (the render callback) comes after the change's write,
     * as in the variable mode (#527, #553) */
    bool sprite_end;
    sprite_end = (transfer_status.cef && !list_committed);

    if ((_state.vdp1.frame_count + 1) == _state.vdp1.frame_rate) {
        /* One frame before matching the frame rate, call to erase the
         * display frame buffer so that by the next frame we can call to
         * change frame buffers */
        if (_state.vdp1.fb_mode == VDP1_FB_MODE_ERASE_CHANGE) {
            _state_vdp1()->shadow_ioregs.tvmr &= ~VDP1_TVMR_VBE;

            vdp1_ioregs->tvmr = _state_vdp1()->shadow_ioregs.tvmr;
            vdp1_ioregs->fbcr = VDP1_FBCR_FCM | _fbcr_field();
        }
    } else if (_state.vdp1.frame_count == _state.vdp1.frame_rate) {
        /* Undo the increment at the end of function */
        _state.vdp1.frame_count = -1;

        /* Force stop plotting */
        if (!list_committed && !transfer_status.cef) {
            vdp1_ioregs->ptmr = VDP1_PTMR_IDLE;

            sprite_end = true;
        }

        state_vdp1_flags |= VDP1_FLAG_REQUEST_CHANGE;

        vdp1_ioregs->fbcr = VDP1_FBCR_FCM_FCT | _fbcr_field();

        _vdp1_change_requested();
    }

    _state.vdp1.flags = state_vdp1_flags;

    _state.vdp1.frame_count++;

    /* The render callback after the change's write (#553): FCM and FCT are
     * taken at the field change (VDP1 User's Manual ST-013-R3, 4.2, p.38),
     * somewhere in this V blank, and a callback that ran before the write
     * (libgame2d's VDP2 commit, or a user's of any length) moved it past the
     * native's change, one line after VBLANK-IN: the change came a field late,
     * under the next list, and cut it. */
    return sprite_end;
}

static void
_vdp1_mode_fixed_vblank_out(void)
{
    uint8_t state_vdp1_flags;
    state_vdp1_flags = _state.vdp1.flags;

    if ((state_vdp1_flags & VDP1_FLAG_CHANGED) == VDP1_FLAG_CHANGED) {
        return;
    }

    if ((state_vdp1_flags & VDP1_FLAG_REQUEST_CHANGE) != VDP1_FLAG_REQUEST_CHANGE) {
        return;
    }

    /* The change comes at this field's end (#437) */
    if (_state.vdp1.change_late) {
        return;
    }

    /* Wait until scanline #0 is reached to avoid the frame buffer change
     * from aborting plotting, resulting in a soft lock.
     *
     * This is for the case when a request to plot is started immediately
     * following the VBLANK-OUT interrupt */
    _vdp1_line_0_wait();

    _vdp1_transfer_over_process();

    _state.flags &= ~SYNC_FLAG_VDP1_SYNC;

    state_vdp1_flags &= ~VDP1_FLAG_MASK;

    _state.vdp1.flags = state_vdp1_flags;
}

static void
_vdp1_mode_variable_dma(void)
{
    _state.vdp1.flags |= VDP1_FLAG_LIST_XFERRED;

    callback_call(&_vdp1_put_callback);
}

static void
_vdp1_mode_variable_sync_render(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    vdp1_ioregs->ptmr = VDP1_PTMR_PLOT;
}

static void
_vdp1_mode_variable_sprite_end(void)
{
    _state.vdp1.flags |= VDP1_FLAG_LIST_COMMITTED;

    callback_call(&_vdp1_render_callback);
}

static bool
_vdp1_mode_variable_vblank_in(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    const uint8_t state_vdp1_flags = _state.vdp1.flags;

    if ((state_vdp1_flags & VDP1_FLAG_REQUEST_COMMIT_LIST) != VDP1_FLAG_REQUEST_COMMIT_LIST) {
        return false;
    }

    /* The sprite end mode's callback isn't called more than once a list */
    const bool list_committed =
      ((state_vdp1_flags & VDP1_FLAG_LIST_COMMITTED) == VDP1_FLAG_LIST_COMMITTED);

    if ((state_vdp1_flags & VDP1_FLAG_REQUEST_CHANGE) == VDP1_FLAG_REQUEST_CHANGE) {
        /* A change asked for in the display comes in this V blank (#437), and the render callback of one held for the
         * commit hasn't run yet (#977). VBE again, for a program that called vdp1_env_set() since, which writes TVMR
         * without it, or vdp1_sync_mode_set() */
        _state.vdp1.change_late = 0;

        _vdp1_mode_variable_vbe_write();

        return !list_committed;
    }

    /* #906. This V-blank-in applies a VDP2 commit the program asked for before it: the handler commits after this
     * step (_vblank_in_handler) */
    const bool change_commit = (_state.vdp1.change_commit != 0);
    const bool commit_now =
      change_commit && ((_state.flags & SYNC_FLAG_VDP2_SYNC) == SYNC_FLAG_VDP2_SYNC);

    if (!list_committed && !vdp1_transfer_status_get().cef) {
        /* #1147. With VDP1_SYNC_CHANGE_TOGETHER the commit is not applied over the list: nothing is owed to it */
        if (commit_now && (_state.vdp1.change_together == 0)) {
            /* #906. The commit comes while the list still draws: its layers show over the last list until this one
             * ends, and the buffers change at the V blank after that, late */
            _state.vdp1.change_owed = VDP1_CHANGE_OWED_DRAWING;
        }

        _state.vdp1.frame_count++;

        return false;
    }

    const int8_t frame_rate = _state.vdp1.frame_rate;
    const int8_t frame_count = _state.vdp1.frame_count;

    if (commit_now || (_state.vdp1.change_owed != VDP1_CHANGE_OWED_NONE)) {
        /* #906. The list has ended: its change comes with the commit, or now if a commit already came while it drew.
         * And in either option, the change the last V blank left (#977) */
        _vdp1_change_vblank_ask(commit_now);
    } else if (change_commit) {
        /* No frame rate cap is counted, and no FCM is written alone: the program's commits pace the change */
    } else if ((frame_count + 1) == frame_rate) {
        if (_state.vdp1.fb_mode == VDP1_FB_MODE_ERASE_CHANGE) {
            _state_vdp1()->shadow_ioregs.tvmr &= ~VDP1_TVMR_VBE;

            vdp1_ioregs->tvmr = _state_vdp1()->shadow_ioregs.tvmr;
            vdp1_ioregs->fbcr = VDP1_FBCR_FCM | _fbcr_field();

            _state.vdp1.erase_asked = 1;
        }
    } else if ((frame_rate == 0) || (frame_count >= frame_rate)) {
        _vdp1_change_vblank_ask(false);
    }

    /* The fields since the change, counted while it is still to be asked for: the count starts again only when the list
     * has ended, because the next VBLANK-IN has to ask for the change */
    if ((_state.vdp1.flags & VDP1_FLAG_REQUEST_CHANGE) != VDP1_FLAG_REQUEST_CHANGE) {
        _state.vdp1.frame_count = frame_count + 1;
    }

    /* The render callback after the change's write (#527): FCM and FCT
     * are taken at the field change (VDP1 User's Manual ST-013-R3, 4.2,
     * p.38), which the console makes at this blank's VBLANK-OUT (#604) and
     * the native one line after VBLANK-IN, and the callback (libgame2d's
     * VDP2 commit, or a user's of any length) written before it moved the
     * write past the native's change: the change then came a field late,
     * under the next list, and cut it. */
    return !list_committed;
}

/* #977. The V blank's erase of the change asked for. The console looks at VBE once in the blank (VDP1_VBE_DOTS) */
static void
_vdp1_mode_variable_vbe_write(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    uint16_t tvmr;
    tvmr = _state_vdp1()->shadow_ioregs.tvmr & ~VDP1_TVMR_VBE;

    if (_state.vdp1.fb_mode == VDP1_FB_MODE_ERASE_CHANGE) {
        tvmr |= VDP1_TVMR_VBE;
    }

    _state_vdp1()->shadow_ioregs.tvmr = tvmr;

    vdp1_ioregs->tvmr = tvmr;
}

/* #977. Until where in the V blank's first line VBE may still be written, in dots from the V counter's step to that
 * line: 270 of a 320 line's 427, or of a 352 one's 455.
 *
 * The manual has a change of VBE take effect after the display of one line past the V-blank-in interrupt (VDP1 User's
 * Manual ST-013-R3, p. 35), and the console looks at it sooner: of two builds of OutRunners that wrote it at a median
 * of 0.67 and 0.81 lines after V-BLANK-IN, 13 and 94 % of the writes past 0.75, the first left no trail and the second
 * erased nothing (US Model 2, 22-12-2026, #977). That fits the first H-blank-in, 0.75 of a line in: 320 and 341 dots.
 *
 * A write made on this answer lands 40 to 44 dots after the counters' latch, three reads of the VDP2 and what is worked
 * out of them (#1035: 12,500 writes of the samples' programs on the native): at 314 at the latest. They were counted as
 * 30 and were 60 to 76, with the write a call away, and now and then one came after the console's look.
 *
 * The answer to #906's question, whether a VBE written after the V blank's callbacks still erases: it doesn't. */
//? #977: the exact dot is the console's to say, with sdk/tests/vdp1_vbe_sweep. A bound past it brings the trails back
//? in the frames whose handler comes between the two; one short of it costs those frames a field they had no need to
//? wait.
#define VDP1_VBE_DOTS          270

/* The H counter isn't 0 where the V counter steps. It counts the display's dots from 0, goes on through the right
 * border, and steps the V counter there; from the step to the display's first dot it reads the top of its nine bits,
 * 1B0H to 1FFH (saturn-chevoz#273: the console read 435 and 436 a few dots past a step, in a line of 427; Mednafen's
 * layout gives them that place). So a count's dots from the step are the count and these 50H, in nine bits. */
//? The step's exact count is one pair of readings on the console.
#define VDP2_HCNT_STEP_DOTS    (0x0050)
#define VDP2_HCNT_DOTS_MASK    (0x01FF)

/* TVMD's VRESO in its place, bits 5-4: 16 lines a step from 224 (ST-058-R2, TVMD, p. 17), the bits' own weight. And
 * HRESO's bit 2, the exclusive monitor modes, which ignore it */
#define VDP2_TVMD_LINES_MIN    (224)
#define VDP2_TVMD_LINES_MASK   (0x0030)
#define VDP2_TVMD_EXCLUSIVE    (0x0004)

/* #977. Writes VBE, if it is still in time for the erase it is for: in the display, for the V blank at its end, or in
 * the blank's first line up to VDP1_VBE_DOTS. Returns whether the change can be asked for: false, with nothing written,
 * when it is too late. The write isn't held back when the change needs no VBE, because it erases nothing or because FCM
 * alone erased a field before; waiting there would do harm, FCM left alone in FBCR a field more, the erased buffer on
 * the screen. Nor when the counters can't say: with a Stunner (EXTEN's EXLTEN) they hold its shot, which a latch here
 * would drop, and the exclusive monitor modes have other lines.
 *
 * The answer is good for the write that comes right after it (#1035): what the write needs is made before the latch,
 * and between the two there is no call, whose code would come from memory, and no access but the counters'. TVMD comes
 * from its shadow, which differs from the register only while a new screen mode waits for its commit, and TVSTAT, which
 * a latch from EXTEN leaves EXLTFG in, is read after the write (_vdp1_change_vblank_ask). */
static inline bool __always_inline
_vdp1_vbe_blank_write(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    const uint16_t tvmd = _state_vdp2()->shadow_regs.tvmd;

    if ((_state.vdp1.fb_mode != VDP1_FB_MODE_ERASE_CHANGE) || (_state.vdp1.erase_asked != 0) ||
        ((__vdp2_exten & VDP2_EXTEN_EXLTEN) != 0) || ((tvmd & VDP2_TVMD_EXCLUSIVE) != 0)) {
        _vdp1_mode_variable_vbe_write();

        return true;
    }

    /* In double-density interlace VCNT holds the line a bit up (vdp2_tvmd_vcount_wait) */
    uint16_t blank_line = VDP2_TVMD_LINES_MIN + (tvmd & VDP2_TVMD_LINES_MASK);
    uint16_t line_mask = UINT16_MAX;

    if (((tvmd >> VDP2_TVMD_LSMD_SHIFT) & VDP2_TVMD_LSMD_MASK) == VDP2_TVMD_LSMD_DOUBLE) {
        blank_line += blank_line;
        line_mask = (uint16_t)~1;
    }

    const uint16_t tvmr = _state_vdp1()->shadow_ioregs.tvmr | VDP1_TVMR_VBE;

    /* With EXLTEN at 0, EXTEN's read latches both counters (ST-058-R2, EXTEN) */
    (void)vdp2_ioregs->exten;

    /* HCNT holds the count a bit up, or half dots in the high resolutions (ST-058-R2, HCNT): dots of the 320 or 352
     * line in both */
    const uint16_t dot = ((vdp2_tvmd_hcount_get() >> 1) + VDP2_HCNT_STEP_DOTS) & VDP2_HCNT_DOTS_MASK;

    const uint16_t line = vdp2_tvmd_vcount_get() & line_mask;

    if ((line > blank_line) || ((line == blank_line) && (dot >= VDP1_VBE_DOTS))) {
        return false;
    }

    vdp1_ioregs->tvmr = tvmr;

    _state_vdp1()->shadow_ioregs.tvmr = tvmr;

    return true;
}

/* Asks for the variable mode's change, with the list ended and VBE written, which goes first: it is the one with a
 * place to be in time for (#977). FCM|FCT the console takes at this blank's VBLANK-OUT when written anywhere in the
 * V blank, and at the next one's when written in the display (#604). Returns whether it is a late one, and counts it:
 * owed since a blank where VBE was too late, or since a commit applied while the list drew, unless another commit comes
 * with it (#906) */
static bool
_vdp1_change_ask(bool commit_now)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    vdp1_ioregs->fbcr = VDP1_FBCR_FCM_FCT | _fbcr_field();

    _vdp1_change_requested();

    const uint8_t change_owed = _state.vdp1.change_owed;

    _state.vdp1.flags |= VDP1_FLAG_REQUEST_CHANGE;
    _state.vdp1.change_owed = VDP1_CHANGE_OWED_NONE;
    _state.vdp1.erase_asked = 0;
    _state.vdp1.frame_count = 0;

    const bool late = (change_owed == VDP1_CHANGE_OWED_ERASE) ||
      ((change_owed == VDP1_CHANGE_OWED_DRAWING) && !commit_now);

    if (late) {
        _vdp1_change_late_count++;
    }

    return late;
}

/* #977. The change asked for by the V-blank-in handler, if VBE is still in time for this blank's erase. If it isn't,
 * the change is left for the next blank, asked for at the start of the display (_vdp1_mode_variable_vblank_out), and
 * counted as late. Waiting is the better of the two, because the other one lasts: a change without its erase brings
 * back a buffer with an old frame in it, and the new sprites drawn over it stay on the screen, and in the buffer, until
 * an erase gets them, while a change a blank later costs one field, once.
 *
 * It waits once: a change that found no display to be asked for in (DISP at 0, where TVSTAT's VBLANK is always 1, or
 * double-density interlace, _vdp1_change_pending) and a second handler just as late is written as it is, without its
 * erase, rather than never. */
static void
_vdp1_change_vblank_ask(bool commit_now)
{
    bool ask = true;

    if (_state.vdp1.change_owed != VDP1_CHANGE_OWED_ERASE) {
        ask = _vdp1_vbe_blank_write();
    } else {
        _vdp1_mode_variable_vbe_write();
    }

    if (!ask) {
        /* #1211. The blank may still have time for a change with no erase */
        if ((_vdp1_late_ops == NULL) || !_vdp1_late_ops->vblank(commit_now)) {
            _state.vdp1.change_owed = VDP1_CHANGE_OWED_ERASE;
        }
    } else if (!_vdp1_change_ask(commit_now) && (_state.vdp1.change_late != 0)) {
        /* A handler so late that it wrote in the display: the change comes at that field's end (#437) */
        _vdp1_change_late_count++;
    }

    /* The latch's EXLTFG is nobody's shot (vdp2_tvmd_extern_latch) */
    if ((__vdp2_exten & VDP2_EXTEN_EXLTEN) == 0) {
        (void)vdp2_tvmd_tvstat_get();

        __vdp2_tvstat_latched &= ~VDP2_TVSTAT_EXLTFG;
    }
}

/* #977. Whether there is a change to ask for before the next V-blank-in: a synced list that has ended, and the commit
 * its change waits for, or a change owed. Not in double-density interlace: FBCR carries the field the next drawing is
 * for (_fbcr_field, #128), which is read in the V blank the change comes in, and a display before it is of the other
 * parity. */
static bool
_vdp1_change_pending(void)
{
    if (_state.vdp1.interval_mode != VDP1_INTERVAL_MODE_VARIABLE) {
        return false;
    }

    const uint8_t state_flags = _state.flags;

    if ((state_flags & (SYNC_FLAG_VDP1_SYNC | SYNC_FLAG_INTERLACE_DOUBLE)) != SYNC_FLAG_VDP1_SYNC) {
        return false;
    }

    const bool commit_now =
      (_state.vdp1.change_commit != 0) && ((state_flags & SYNC_FLAG_VDP2_SYNC) == SYNC_FLAG_VDP2_SYNC);

    if (!commit_now && (_state.vdp1.change_owed == VDP1_CHANGE_OWED_NONE)) {
        return false;
    }

    const uint8_t state_vdp1_flags = _state.vdp1.flags;

    if ((state_vdp1_flags & (VDP1_FLAG_REQUEST_COMMIT_LIST | VDP1_FLAG_REQUEST_CHANGE)) !=
        VDP1_FLAG_REQUEST_COMMIT_LIST) {
        return false;
    }

    return (((state_vdp1_flags & VDP1_FLAG_LIST_COMMITTED) == VDP1_FLAG_LIST_COMMITTED) ||
            vdp1_transfer_status_get().cef);
}

/* #977. The change asked for in the display, for the V blank at its end: VBE is there before the blank starts, whatever
 * the V-blank-in handler waits for (an interrupt masked by the program, a transfer that holds the bus). The V-blank-in
 * handler then has nothing to write, and applies the VDP2 commit in the same blank.
 *
 * Only while TVSTAT's VBLANK is 0. In the V blank a commit asked for after the handler's look is the next blank's, and
 * FCM and FCT written there would change the buffers in this one, a field before its layers (#604); the V blank's end
 * asks again (_vdp1_mode_variable_vblank_out). In the display's first two lines they wait for the third, or they would
 * still be the last blank's (#1263). A blank that starts between that read and the writes finds them in its first dots,
 * in time.
 *
 * Masked: the V-blank-in handler, or the sprite draw end, must not find half of it. */
static void
_vdp1_change_display_ask(void)
{
    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    if (_vdp1_change_pending() && vdp2_tvmd_vblank_out()) {
        _vdp1_change_line_wait();
        _vdp1_mode_variable_vbe_write();

        (void)_vdp1_change_ask((_state.flags & SYNC_FLAG_VDP2_SYNC) == SYNC_FLAG_VDP2_SYNC);
    }

    cpu_intc_mask_set(sr_mask);
}

/* Whether the change waits for a commit at all (#906), asked before the check so that a V blank without it doesn't
 * fetch it (#1001). */
static inline bool __always_inline
_vdp1_change_commit_held(void)
{
    return ((_state.vdp1.interval_mode == VDP1_INTERVAL_MODE_VARIABLE) && (_state.vdp1.change_commit != 0));
}

/* #906. Called by the V-blank-in handler after each of its callbacks: a commit asked for in the render callback or in
 * the V-blank-in callback (#617), after the variable mode's step looked at it, takes the change here, in the same
 * V blank if VBE is still in time and at the next one if it isn't (#977). With the commit asked for before the
 * V-blank-in the change has been asked for already. */
static void __noinline
_vdp1_change_commit_check(void)
{
    /* The flags as they are now, after the callback (#617) */
    if ((_state.flags & (SYNC_FLAG_MASK_V1SVBI | SYNC_FLAG_VDP2_SYNC)) !=
        (SYNC_FLAG_MASK_V1SVBI | SYNC_FLAG_VDP2_SYNC)) {
        return;
    }

    const uint8_t state_vdp1_flags = _state.vdp1.flags;

    /* No list rendered, or its change already asked for */
    if ((state_vdp1_flags & (VDP1_FLAG_REQUEST_COMMIT_LIST | VDP1_FLAG_REQUEST_CHANGE)) !=
        VDP1_FLAG_REQUEST_COMMIT_LIST) {
        return;
    }

    /* This same blank already found VBE too late: the step asks for whatever an earlier one left */
    if (_state.vdp1.change_owed == VDP1_CHANGE_OWED_ERASE) {
        return;
    }

    const bool list_committed =
      ((state_vdp1_flags & VDP1_FLAG_LIST_COMMITTED) == VDP1_FLAG_LIST_COMMITTED);

    if (!list_committed && !vdp1_transfer_status_get().cef) {
        if (_state.vdp1.change_together == 0) {
            _state.vdp1.change_owed = VDP1_CHANGE_OWED_DRAWING;
        }

        return;
    }

    _vdp1_change_vblank_ask(true);

    /* A list that ended after the step looked at it: its render callback once, after the change's write, as the
     * handler calls it (#527). With the change left for the next blank, the next V-blank-in finds it due */
    if (!list_committed &&
        ((_state.vdp1.flags & VDP1_FLAG_REQUEST_CHANGE) == VDP1_FLAG_REQUEST_CHANGE)) {
        _vdp1_sprite_end_call();
    }
}

/* #1147. Whether this V blank's commit waits: VDP1_SYNC_CHANGE_TOGETHER, with a synced list rendered whose change
 * this blank doesn't have, because it still draws or VBE was too late for it, or has at the end of its field
 * (change_late). The commit stays asked for, so the sprite draw end, or a later V blank, asks for the change, and this
 * passes in the blank before it. Asked after the callbacks, by what was done: the change asked for, not CEF, which may
 * have risen since. */
static inline bool __always_inline
_vdp2_commit_waits(void)
{
    if (!_vdp2_together() || ((_state.flags & SYNC_FLAG_VDP1_SYNC) == 0)) {
        return false;
    }

    const uint8_t state_vdp1_flags = _state.vdp1.flags;

    return (((state_vdp1_flags & VDP1_FLAG_REQUEST_COMMIT_LIST) != 0) &&
            (((state_vdp1_flags & VDP1_FLAG_REQUEST_CHANGE) == 0) || (_state.vdp1.change_late != 0)));
}

/* #977. VDP1's sprite draw end, for a commit asked for while the list still draws: the change is asked for as the list
 * ends. The program's handler, or libmeter's, is called after it. The vector is the program's to use too: one that sets
 * its own handler after vdp1_sync_change_set() takes this one off, and its late lists' change is asked for by the
 * V-blank-in handler, as before. Called with interrupts masked. */
static void
_vdp1_sprite_end_claim(void)
{
    const scu_ic_ihr_t set = scu_ic_ihr_get(SCU_IC_INTERRUPT_SPRITE_END);

    /* Once: a handler set over this one (libmeter's) may call it, and taken as the previous one it would call for
     * ever */
    if (_vdp1_sprite_end_claimed || (set == _vdp1_sprite_end_handler)) {
        return;
    }

    /* The BIOS gives a vector with no handler its own default one, which can't be called: clearing it shows which it
     * is (vdp1_time.c does the same) */
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_SPRITE_END);

    _vdp1_sprite_end_previous = (set != scu_ic_ihr_get(SCU_IC_INTERRUPT_SPRITE_END)) ? set : NULL;
    _vdp1_sprite_end_claimed = true;

    scu_ic_ihr_set(SCU_IC_INTERRUPT_SPRITE_END, _vdp1_sprite_end_handler);
    scu_ic_mask_chg(SCU_IC_MASK_ALL & ~SCU_IC_MASK_SPRITE_END, SCU_IC_MASK_NONE);
}

/* Back to the handler that was there. One set over this one meanwhile stays, and may go on calling it: it does nothing
 * without VDP1_SYNC_CHANGE_COMMIT. Called with interrupts masked. */
static void
_vdp1_sprite_end_release(void)
{
    if (!_vdp1_sprite_end_claimed || (scu_ic_ihr_get(SCU_IC_INTERRUPT_SPRITE_END) != _vdp1_sprite_end_handler)) {
        return;
    }

    if (_vdp1_sprite_end_previous != NULL) {
        scu_ic_ihr_set(SCU_IC_INTERRUPT_SPRITE_END, _vdp1_sprite_end_previous);
    } else {
        scu_ic_mask_chg(SCU_IC_MASK_ALL, SCU_IC_MASK_SPRITE_END);
        scu_ic_ihr_clear(SCU_IC_INTERRUPT_SPRITE_END);
    }

    _vdp1_sprite_end_previous = NULL;
    _vdp1_sprite_end_claimed = false;
}

static void
_vdp1_sprite_end_handler(void)
{
    /* A list that ends before vdp1_sync_render() has marked it (an empty one) isn't pending yet: vdp1_sync() or
     * vdp2_sync() after it, or the V-blank-in, asks for its change */
    _vdp1_change_display_ask();

    /* #1211. In the V blank, where the call above asks for nothing */
    if (_vdp1_late_ops != NULL) {
        _vdp1_late_ops->draw_end();
    }

    if (_vdp1_sprite_end_previous != NULL) {
        _vdp1_sprite_end_previous();
    }
}

/* #1211. A list that ends just after V-blank-in: the console still takes FCM and FCT written in that V blank (#604),
 * though not VBE, which it looked at in the first line (VDP1_VBE_DOTS, #977). vdp1_sync_late_set() asks for the change
 * there, without the erase, and the next list covers the whole screen (#1034).
 *
 * How late: the console changes on a write anywhere in the V blank, its last line included (#604, measured at 224 lines on
 * NTSC). The write is asked for while the blank has VDP1_LATE_LINES_LEFT lines left, the one under the beam counted: one
 * line whole after it, for what is between the look and the write. With lines of the field counted from the display's
 * first: V-blank-in at 224 or 240 (256 on PAL) and a field of 263 lines on NTSC, 313 on PAL (ST-013-R3, Table 4.4), so
 * the latest line is 261 or 311, or 260 and 310 in interlace's shorter field:
 *
 *     lines       NTSC 224   NTSC 240   PAL 224   PAL 240   PAL 256
 *     after V-blank-in, the latest one: 37         21        87        71        55
 *
 * (a line is some 63.6 us). Past the V counter's jump, which reads the field's last lines as up to 511 (#604's VCNT 224
 * to 232, then 489 to 511), the lines left are 512 less the count.
 *? #1211: only 224 lines on NTSC have been measured on the console (#604). The other modes are the rule's. */
#define VDP1_LATE_LINES_LEFT   2
/* VDP1_SYNC_CHANGE_TOGETHER's registers and splits, sent by the SCU after the change is asked for: 0x120 bytes of the
 * registers, far under a line
 *? #1211: a line is more than the console needs, and isn't measured */
#define VDP1_LATE_REGS_LINES   1

/* Whether the V blank is under way, with lines_left of it at least, the current one included. Not with the exclusive
 * monitor's lines, nor with a Stunner, whose shot a latch would drop (_vdp1_vbe_blank_write) */
static bool
_vdp1_late_blank_left(uint32_t lines_left)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    const uint16_t tvmd = _state_vdp2()->shadow_regs.tvmd;

    if (((__vdp2_exten & VDP2_EXTEN_EXLTEN) != 0) || ((tvmd & VDP2_TVMD_EXCLUSIVE) != 0)) {
        return false;
    }

    /* With EXLTEN at 0, EXTEN's read latches both counters (ST-058-R2, EXTEN) */
    (void)vdp2_ioregs->exten;

    uint32_t line = vdp2_tvmd_vcount_get();

    (void)vdp2_tvmd_tvstat_get();

    __vdp2_tvstat_latched &= ~VDP2_TVSTAT_EXLTFG;

    /* In double-density interlace VCNT holds the line a bit up (vdp2_tvmd_vcount_wait) */
    if (((tvmd >> VDP2_TVMD_LSMD_SHIFT) & VDP2_TVMD_LSMD_MASK) == VDP2_TVMD_LSMD_DOUBLE) {
        line >>= 1;
    }

    if (line < (uint32_t)(VDP2_TVMD_LINES_MIN + (tvmd & VDP2_TVMD_LINES_MASK))) {
        return false;
    }

    /* The shorter of interlace's two fields */
    const uint32_t field_lines = (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL)
        ? VDP1_FIELD_LINES_PAL : VDP1_FIELD_LINES;

    const uint32_t left = (line >= VDP1_VCNT_JUMPED) ? (VDP1_VCNT_END - line) : (field_lines - line);

    return (left >= lines_left);
}

/* Asks for the change of the list that has ended, without VBE, if this V blank has time for it. With interrupts masked */
static bool
_vdp1_late_take(bool commit_now)
{
    const bool together = _vdp2_together() && ((_state.flags & SYNC_FLAG_VDP2_SYNC) == SYNC_FLAG_VDP2_SYNC);

    const uint32_t lines = VDP1_LATE_LINES_LEFT +
        (together ? (VDP1_LATE_REGS_LINES + _vdp1_late.config.commit_lines) : 0);

    if (!_vdp1_late.on || !_vdp1_late_blank_left(lines)) {
        return false;
    }

    /* A change whose erase FCM alone made a field before, or one that never erases, leaves nothing to cover */
    if ((_state.vdp1.fb_mode == VDP1_FB_MODE_ERASE_CHANGE) && (_state.vdp1.erase_asked == 0)) {
        _vdp1_late.uncovered = true;
    }

    (void)_vdp1_change_ask(commit_now);

    _vdp1_late.count++;

    return true;
}

/* VDP1_SYNC_CHANGE_TOGETHER's commit, applied in the blank its V-blank-in left it for: what the handler does with it */
static void
_vdp1_late_commit(void)
{
    _vdp2_sync_commit();
    _vdp2_sync_commit_wait();

    if (__vdp2_split_vblank_in != NULL) {
        __vdp2_split_vblank_in();
    }

    if (__loading_vblank_in != NULL) {
        __loading_vblank_in();
    }

    _vdp2_committed = true;
    _state.flags &= ~SYNC_FLAG_VDP2_SYNC;

    if (_vdp1_late.config.committed != NULL) {
        _vdp1_late.config.committed(_vdp1_late.config.work);
    }
}

/* VDP1's sprite draw end in the V blank, past its V-blank-in, which comes first (a higher level) and found the list
 * drawing. Masked, and the render callback with it, as the V-blank-in handler calls it: a VBLANK-OUT taken inside would
 * leave the sync to the next one */
static void
_vdp1_late_draw_end(void)
{
    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    const uint8_t state_vdp1_flags = _state.vdp1.flags;

    bool take = (_state.vdp1.interval_mode == VDP1_INTERVAL_MODE_VARIABLE) &&
        ((_state.flags & SYNC_FLAG_VDP1_SYNC) == SYNC_FLAG_VDP1_SYNC) &&
        ((state_vdp1_flags & (VDP1_FLAG_REQUEST_COMMIT_LIST | VDP1_FLAG_REQUEST_CHANGE)) ==
         VDP1_FLAG_REQUEST_COMMIT_LIST) &&
        (((state_vdp1_flags & VDP1_FLAG_LIST_COMMITTED) == VDP1_FLAG_LIST_COMMITTED) ||
         vdp1_transfer_status_get().cef);

    /* The commit the change waits for, if it waits for one (#906, #1147) */
    bool commit_now = false;

    if (_state.vdp1.change_commit != 0) {
        if (_state.vdp1.change_together != 0) {
            commit_now = ((_state.flags & SYNC_FLAG_VDP2_SYNC) == SYNC_FLAG_VDP2_SYNC);
            take = take && commit_now;
        } else {
            /* The commit went over the list while it drew. The one this blank applied is not late */
            commit_now = _vdp2_committed;
            take = take && (_state.vdp1.change_owed == VDP1_CHANGE_OWED_DRAWING);
        }
    } else if (_state.vdp1.frame_rate != 0) {
        /* The V-blank-in that found the list drawing counted its field: the cap is judged as it judged it */
        take = take && (_state.vdp1.frame_count > _state.vdp1.frame_rate);
    }

    if (take && _vdp1_late_take(commit_now)) {
        if ((_state.vdp1.flags & VDP1_FLAG_LIST_COMMITTED) != VDP1_FLAG_LIST_COMMITTED) {
            _vdp1_sprite_end_call();
        }

        if (_vdp2_together() && ((_state.flags & SYNC_FLAG_VDP2_SYNC) == SYNC_FLAG_VDP2_SYNC)) {
            _vdp1_late_commit();
        }
    }

    cpu_intc_mask_set(sr_mask);
}

/* The covering polygon's two top corners, in the list about to be drawn: at the screen's first row when the buffer it
 * draws into wasn't erased, at the erase's last row otherwise. Both are written each time, whatever the program's
 * transfer left there */
static void
_vdp1_late_cover(void)
{
    const bool uncovered = _vdp1_late.uncovered;

    _vdp1_late.uncovered = false;

    /* The other modes' lists are the program's: in the automatic one the VDP1 is drawing this one */
    if ((_state.vdp1.interval_mode == VDP1_INTERVAL_MODE_VARIABLE) &&
        (_vdp1_late.config.cover_index != VDP1_SYNC_LATE_SELF_CLEARING)) {
        volatile vdp1_cmdt_t * const cmdt =
            (volatile vdp1_cmdt_t *)VDP1_VRAM(_vdp1_late.config.cover_index * sizeof(vdp1_cmdt_t));

        const int16_t top =
            (int16_t)((uncovered ? 0 : __vdp1_erase_cover_top_get()) - _vdp1_late.config.cover_origin.y);

        cmdt->cmd_ya = top;
        cmdt->cmd_yb = top;
    }

    /* Turned off with a list still to cover: that was it */
    if (!_vdp1_late.on) {
        _vdp1_late_ops = NULL;
    }
}

void
vdp1_sync_late_set(const vdp1_sync_late_t *late)
{
    static const vdp1_late_ops_t ops = {
        .draw_end = _vdp1_late_draw_end,
        .vblank   = _vdp1_late_take,
        .cover    = _vdp1_late_cover
    };

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    _vdp1_late.on = (late != NULL);
    _vdp1_late.count = 0;

    if (late != NULL) {
        _vdp1_late.config = *late;
        _vdp1_late_ops = &ops;

        _vdp1_sprite_end_claim();
    } else {
        if (!_vdp1_late.uncovered) {
            _vdp1_late_ops = NULL;
        }

        if (_state.vdp1.change_commit == 0) {
            _vdp1_sprite_end_release();
        }
    }

    cpu_intc_mask_set(sr_mask);
}

uint32_t
vdp1_sync_change_blank_get(void)
{
    return _vdp1_late.count;
}

static void
_vdp1_mode_variable_vblank_out(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    uint8_t state_vdp1_flags;
    state_vdp1_flags = _state.vdp1.flags;

    if ((state_vdp1_flags & VDP1_FLAG_CHANGED) == VDP1_FLAG_CHANGED) {
        return;
    }

    if ((state_vdp1_flags & VDP1_FLAG_REQUEST_CHANGE) != VDP1_FLAG_REQUEST_CHANGE) {
        /* #977. A change this V blank couldn't take: asked for in the display that starts, it is in time for the next
         * one whatever the next V-blank-in handler waits for. Past VDP1_CHANGE_DONE_LINE, where a write is the next
         * blank's beyond doubt (#604) */
        if (_vdp1_change_pending()) {
            _vdp1_change_wait();
            _vdp1_change_display_ask();
        }

        return;
    }

    /* The change, and the erase VBE asked for with it, come at this field's
     * end: VBE stays (#437) */
    if (_state.vdp1.change_late) {
        return;
    }

    /* #604. The console makes the change asked for in this blank at
     * VBLANK-OUT, within its first H-blank-in (_vdp1_change_wait): read here at
     * once, CEF still held the list's 1 at every change (#554's O-554), the
     * sync was kept a field more and every frame took two fields (the Pong at
     * 30). The wait goes first, and also keeps the next list from starting
     * before the change, which would cut it.
     *
     * #527. The change asked for clears CEF and was asked for with CEF at 1,
     * the list ended (ST-013-R3 4.6, p.52). Past the change's line, CEF and a
     * mark in the frame buffer see the change at the same line on the console
     * (sdk/tests/vdp1_change), so CEF still at 1 there is a change still to
     * come: the sync ended now would let the next list start under it, and a
     * list it found unfinished is cut, no draw end, CEF never set, the sync
     * waiting for ever (game2d's text_edges with A down, on the native with
     * #428's VDP1 times). The VBLANK-OUT after the change ends it, VBE kept
     * until then as for a late change. */
    _vdp1_change_wait();

    if (vdp1_transfer_status_get().cef) {
        return;
    }

    /* #593. The change has come: VBE goes now, so no blank without a change
     * sees it. A blank with VBE and no change erases the frame buffer on the
     * screen (#46's L-46 hold and #111's rows9, 08-12-2026), which the CEF read
     * before the change kept for a field in two. */
    _state_vdp1()->shadow_ioregs.tvmr &= ~VDP1_TVMR_VBE;

    vdp1_ioregs->tvmr = _state_vdp1()->shadow_ioregs.tvmr;

    _state.flags &= ~SYNC_FLAG_VDP1_SYNC;

    state_vdp1_flags &= ~VDP1_FLAG_MASK;

    _state.vdp1.flags = state_vdp1_flags;
}

static void
_vdp1_dma_transfer(const scu_dma_handle_t *dma_handle)
{
    /* DxW is the destination in direct mode and the table's address in
     * indirect mode, so it is never 0. DxR and DxC count only in direct mode:
     * in indirect mode DxR has no meaning (SCU User's Manual, p. 41) and the
     * table's entries give each transfer's byte number and addresses (p. 19-21),
     * so scu_dma_config_buffer leaves both 0 and the order list's handle has
     * them 0 (#759) */
    assert((dma_handle->dnw & ~CPU_ADDRESS_PARTITION_MASK) != 0x00000000);
    assert(((dma_handle->dnmd & SCU_DMA_DNMD_MOD) != 0) ||
      ((dma_handle->dnr & ~CPU_ADDRESS_PARTITION_MASK) != 0x00000000));
    assert(((dma_handle->dnmd & SCU_DMA_DNMD_MOD) != 0) || (dma_handle->dnc != 0));

    /* #1106. After an unread put, which this waits for: with interrupts masked from the registers to the start, so that
     * the unread one's end, if it is still to be taken, finds this transfer on the level and is ignored (#851). Taken
     * between the callback's set and the start it would be this transfer's end, before it began */
    if (_vdp1_unread_sent) {
        _vdp1_unread_sent = false;

        scu_dma_config_start(SCU_DMA_LEVEL_VDP1, dma_handle, _vdp1_dma_level_end_handler, NULL);

        return;
    }

    scu_dma_config_set(SCU_DMA_LEVEL_VDP1, SCU_DMA_START_FACTOR_ENABLE, dma_handle, NULL);
    scu_dma_level_end_set(SCU_DMA_LEVEL_VDP1, _vdp1_dma_level_end_handler, NULL);

    /* #938. No purge of the cache: the SCU only reads work RAM here, and the SH-2's cache writes through (SH7604
     * Hardware Manual 8.4.2, p. 219), so memory already holds what the program wrote. What writes work RAM behind the
     * cache (a DMA, the other CPU) purges its own lines */
    scu_dma_level_fast_start(SCU_DMA_LEVEL_VDP1);
}

static void
_vdp2_init(void)
{
    _state.vdp2.flags = VDP2_FLAG_IDLE;
}

static void
_vdp2_sync_commit(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    uint8_t state_vdp2_flags;
    state_vdp2_flags = _state.vdp2.flags;

    if ((state_vdp2_flags & VDP2_FLAG_REQUEST_COMMIT_REGS) == VDP2_FLAG_REQUEST_COMMIT_REGS) {
        return;
    }

    state_vdp2_flags &= ~VDP2_FLAG_REGS_COMMITTED;
    state_vdp2_flags |= VDP2_FLAG_REQUEST_COMMIT_REGS;

    _state.vdp2.flags = state_vdp2_flags;

    /* #1147. The registers vdp2_sync() held, or the shadow's as they are */
    if (_vdp2_held_valid) {
        _vdp2_held_valid = false;

        __vdp2_commit_regs(2, &_vdp2_held_regs);

        if (__vdp2_split_release != NULL) {
            __vdp2_split_release();
        }
    } else {
        __vdp2_commit(2);
    }

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

void
_vdp2_sync_commit_wait(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    uint8_t state_vdp2_flags;
    state_vdp2_flags = _state.vdp2.flags;

    if ((state_vdp2_flags & VDP2_FLAG_REQUEST_COMMIT_REGS) != VDP2_FLAG_REQUEST_COMMIT_REGS) {
        return;
    }

    __vdp2_commit_wait(2);

    state_vdp2_flags &= ~VDP2_FLAG_REQUEST_COMMIT_REGS;
    state_vdp2_flags |= VDP2_FLAG_REGS_COMMITTED;

    _state.vdp2.flags = state_vdp2_flags;

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

static void
_vdp1_dma_level_end_handler(void *work __unused)
{
    scu_dma_level_end_set(SCU_DMA_LEVEL_VDP1, NULL, NULL);

    _vdp1_dma_call();
}

// The SMPC's peripheral collection starts here: its INTBACK has to go out between 300 us before
// VBLANK-IN and VBLANK-OUT (ST-169-R1 p. 56, without acquisition time optimization; #744 on the console),
// and this handler is the one place a frame always passes through at VBLANK-IN without taking the
// program's own callback (#36). The reference is weak, so a program that never calls
// smpc_peripheral_init() links none of it. A program that asks for its INTBACK after the two callbacks
// (smpc_peripheral_intback_t's after_callbacks, #835) gets it from the second one, at the handler's end.
extern uint32_t __smpc_peripheral_vblank_in(uint16_t vblank_in_frc) __weak;
extern void __smpc_peripheral_vblank_in_after(uint32_t field) __weak;

// The background reads' (cd-block_read.c), which keep the bus free at the next ones for this handler (#982). Weak as the
// SMPC's: a program that reads nothing in the background links none of it.
extern void __cd_read_vblank_in(uint16_t vblank_in_frc) __weak;

// #914. liblayer2d's loading screen (loading.h), linked only by a program that uses it: no callback of the program's
// is taken for it.
/* Declared with the late option above too */
extern void __loading_vblank_in(void) __weak;

/* #1182. liblayer2d's draw_list_show() in the automatic interval: writes table 0's CMDLINK here, and true when it did.
 * A program that doesn't link draw_list has no such call */
extern bool __draw_list_vblank_in(void) __weak;

/* The two callbacks of a V blank that finds a list ended (#906, below in the handler). Apart from it, as every step a
 * V blank may not have (#1001): the handler runs with a cold cache and pays 8 to 16 cycles a line it fetches on the
 * native, those of code it jumps over among them, and the program's work after it waits for that. The second goes by
 * callback_call: the first is the program's, and may have lowered the interrupt mask. */
static void __noinline
_vblank_in_render_call(void)
{
    _vdp1_sprite_end_call();

    if (_vdp1_change_commit_held()) {
        _vdp1_change_commit_check();
    }

    callback_call(&_vblank_in_callback);
}

static void
_vblank_in_handler(void)
{
    // First of all, the VDP1's change (#977): the console looks at VBE about three quarters of a line from here
    // (VDP1_VBE_DOTS), and the SMPC's step takes 0.6 to 1.2 lines, so VBE written after it erased nothing. The render
    // callback the step finds due comes after the SMPC's, below. FRC before it: the SMPC's window is counted from here
    // (#835).
    //
    // Its two bytes read as cpu_frt_count_get does, without its mask: the handler comes at level 15, so no interrupt
    // takes TEMP between them, and a read the program was in the middle of is masked in the program (#837, #1001).
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
    const uint8_t vblank_in_frch = cpu_ioregs->frch;
    const uint16_t vblank_in_frc = (uint16_t)((vblank_in_frch << 8) | cpu_ioregs->frcl);

    bool sprite_end = false;
    if ((_state.flags & SYNC_FLAG_MASK_V1SVBI) == SYNC_FLAG_MASK_V1SVBI) {
        sprite_end = _vdp1_vblank_in_call();
    }

    if (__cd_read_vblank_in != NULL) {
        __cd_read_vblank_in(vblank_in_frc);
    }

    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    // The SMPC's step before the two callbacks (#813): the program sets both, so their length is its own, and
    // INTBACK's window ends at VBLANK-OUT (ST-169-R1 p. 17 and figure 2.5, p. 18; p. 56 for both
    // collections), as the guns' ID check and EXLE need the V blank. A program that wants its callbacks'
    // work before the peripheral read asks for after_callbacks (#835): the guns still go first, and the
    // INTBACK goes at the handler's end, in the window or not at all.
    uint32_t smpc_field = 0;
    if (__smpc_peripheral_vblank_in != NULL) {
        smpc_field = __smpc_peripheral_vblank_in(vblank_in_frc);
    }

    DEBUG_PRINTF("_state.vdp1.flags: 0x%02X\n", _state.vdp1.flags);

    /* #906. The change held for the commit, with a commit asked for in the render callback or in the V-blank-in one:
     * both run after the VDP1's step looked at the flags. After each, so a commit of the first doesn't wait for the
     * second: the change is in time for this blank's erase, or it isn't (#977) */
    if (sprite_end) {
        _vblank_in_render_call();
    } else {
        callback_masked_call(&_vblank_in_callback);
    }

    if (_vdp1_change_commit_held()) {
        _vdp1_change_commit_check();
    }

    /* VBLANK-IN interrupt runs at the first line after the active display:
     * #224 with 224 lines (vdp2/tvmd.h's diagram) */
    //? With 240 or 256 lines it should be #240 or #256, on NTSC and PAL alike:
    //? inferred from the diagram, not measured (#37).
    /* The flags as they are after the callbacks (#617): a vdp2_sync() asked
     * for in the callback, or in the render callback the VDP1's V-blank-in
     * work calls, is committed in this V blank. The copy taken above was
     * written back over them: the request was lost, and so was any other
     * flag the callbacks changed. */
    /* #1182. Before the look at the commit, with nothing of the program's between the two: a draw_list_show() and a
     * vdp2_sync() made together with interrupts masked are both taken by one V blank.
     *
     * The registers asked for then wait for the next one. The CMDLINK written here is read by the drawing that starts at
     * this blank's end (ST-013-R3 §4.2, p. 38), which the change that follows displays, two fields from here; registers
     * sent in this blank show in the next field, a field before the list's sprites (tests/draw_list_auto). They are
     * held as they are in this blank (_vdp2_hold, unused by the automatic interval otherwise). VRAM and color RAM
     * queued go in this blank */
    const bool linked = ((__draw_list_vblank_in != NULL) && __draw_list_vblank_in());
    const bool late = _vdp2_late;

    if (late) {
        _vdp2_late = false;
        _vdp2_sync_commit();
        _vdp2_sync_commit_wait();
    }

    /* #1147. Decided once: what stays asked for below is what wasn't sent here */
    const bool commit_asked = ((_state.flags & SYNC_FLAG_VDP2_SYNC) == SYNC_FLAG_VDP2_SYNC);
    const bool commit_waits = (commit_asked && _vdp2_commit_waits());

    const bool commit_now = (commit_asked && !commit_waits && !linked);

    _vdp2_committed = (commit_now || late);

    if (commit_now) {
        _vdp2_sync_commit();
    }

    if (dma_queue_count_get(&_state.dma_queue) != 0) {
        _dma_queue_transfer();
    }

    _vdp2_sync_commit_wait();

    if (linked && commit_asked && !commit_waits) {
        _vdp2_hold();
        _vdp2_late = true;
    }

    /* #1147. One that waits stays asked for */
    if (!commit_waits) {
        _state.flags &= ~SYNC_FLAG_VDP2_SYNC;
    }

    /* #1097. After the commit too: the split screens' registers for this field, under the loading screen's */
    if (__vdp2_split_vblank_in != NULL) {
        __vdp2_split_vblank_in();
    }

    /* After the commit, which would put the shadow's registers over its own */
    if (__loading_vblank_in != NULL) {
        __loading_vblank_in();
    }

    /* Last, after the VDP2 registers' commit (#547): the callback may lower
     * the interrupt mask, and by then this handler's own work is done. */
    callback_call(&_vblank_in_after_callback);

    if (smpc_field != 0) {
        __smpc_peripheral_vblank_in_after(smpc_field);
    }

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

static void
_vblank_out_handler(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    /* VBLANK-OUT interrupt runs at scanline #511 */

    /* #128: in the automatic change (FCM 0) the frame buffers change every
     * field whether or not the program synced this one, so DIE and the
     * field's DIL go to FBCR every field, not only when a list was synced: a
     * program whose loop takes two fields would otherwise draw one field
     * only. */
    if (((_state.flags & SYNC_FLAG_INTERLACE_DOUBLE) == SYNC_FLAG_INTERLACE_DOUBLE) &&
        (_state.vdp1.interval_mode == VDP1_INTERVAL_MODE_AUTO)) {
        volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

        vdp1_ioregs->fbcr = VDP1_FBCR_NONE | _fbcr_field();
    }

    if ((_state.flags & SYNC_FLAG_MASK_V1SVBO) == SYNC_FLAG_MASK_V1SVBO) {
        _vdp1_vblank_out_call();
    }

    callback_call(&_vblank_out_callback);

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

void
__vdp1_sync_still(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    /* In the manual modes nothing changes unless it is written, and a change already written is to a drawing that
     * ended. In the automatic one the buffers change every field: one change is asked for, taken at this field's end
     * (ST-013-R3 4.2, p. 38), and no more. So it is for a change whose erase was written alone (#977), or the erase
     * would take the picture and no change would follow */
    const bool change = ((_state.vdp1.interval_mode == VDP1_INTERVAL_MODE_AUTO) || (_state.vdp1.erase_asked != 0));

    /* In the automatic mode the buffer to show is the one being drawn, from the VBLANK-OUT on: asked for in the V
     * blank, when a list that fits a field has ended. Right after the VBLANK-OUT it is empty, the drawing not even
     * started (sdk/tests/notices_halt).
     * //? A list that takes more than a field is shown cut, as the automatic mode shows it. */
    if (_state.vdp1.interval_mode == VDP1_INTERVAL_MODE_AUTO) {
        while (!vdp2_tvmd_vblank_get()) {
        }
    }

    _state_vdp1()->shadow_ioregs.tvmr &= ~VDP1_TVMR_VBE;
    vdp1_ioregs->tvmr = _state_vdp1()->shadow_ioregs.tvmr;
    vdp1_ioregs->ptmr = 0x0000;

    if (change) {
        vdp1_ioregs->fbcr = VDP1_FBCR_FCM_FCT | _fbcr_field();
    }
}
