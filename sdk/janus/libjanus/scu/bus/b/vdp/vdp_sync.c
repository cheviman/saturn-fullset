/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <sys/cdefs.h>

#include <string.h>

#include <cpu/cache.h>
#include <cpu/dmac.h>
#include <cpu/dual.h>
#include <cpu/intc.h>

#include <scu/ic.h>

#include <vdp.h>

#include <sys/dma-queue-internal.h>
#include <sys/callback-list-internal.h>

#include "vdp-internal.h"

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
    /* #906. A commit was applied while the synced list still drew: its change is owed, at the first V-blank-in that
     * finds the list ended */
    unsigned int commit_owed:1;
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

/* #906. The changes held for a commit that came after it, at a later V-blank-in, because the list still drew at the
 * commit's: vdp1_sync_change_late_get() */
static volatile uint32_t _vdp1_change_late_count;

static scu_dma_handle_t _vdp1_dma_handle;
static scu_dma_handle_t _vdp1_orderlist_dma_handle;
static scu_dma_handle_t _vdp1_stride_dma_handle;

static void _dma_queue_init(void);
static void _dma_queue_transfer(void);

static callback_t _vdp1_put_callback;
static callback_t _vdp1_render_callback;
static callback_t _vdp1_transfer_over_callback;
static callback_t _vblank_in_callback;
static callback_t _vblank_in_after_callback;
static callback_t _vblank_out_callback;
static callback_list_t *_dma_callback_list;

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
static void
_vdp1_change_wait(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    /* In double-density interlace VCNT holds the line a bit up (vdp2_tvmd_vcount_wait) */
    const uint16_t shift =
      (((vdp2_ioregs->tvmd >> VDP2_TVMD_LSMD_SHIFT) & VDP2_TVMD_LSMD_MASK) == VDP2_TVMD_LSMD_DOUBLE) ? 1 : 0;

    /* Until the line or past it, not for the line itself as
     * vdp2_tvmd_vcount_wait does: a handler held past the line by another
     * interrupt would wait a whole field. __vdp2_tvmd_vcount_blank latches the
     * counter that vdp2_tvmd_vcount_get reads. */
    while (__vdp2_tvmd_vcount_blank() || ((vdp2_tvmd_vcount_get() >> shift) < VDP1_CHANGE_DONE_LINE)) {
    }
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
 * mark, and the VBLANK-OUT after it ends the sync.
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
static void _vdp1_mode_auto_sync_render(void);
static void _vdp1_mode_auto_sprite_end(void);
static void _vdp1_mode_auto_vblank_in(void);
static void _vdp1_mode_auto_vblank_out(void);

static void _vdp1_mode_fixed_dma(void);
static void _vdp1_mode_fixed_sync_render(void);
static void _vdp1_mode_fixed_sprite_end(void);
static void _vdp1_mode_fixed_vblank_in(void);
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
 * #906. With the change held for the commit (vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT)), step 4 also waits for a
 *    V-blank-in that applies a VDP2 commit (SYNC_FLAG_VDP2_SYNC as the V-blank-in handler commits it), and no frame
 *    rate cap is counted: the program's commits pace the frames. A commit that finds the list still drawing leaves
 *    the change owed (commit_owed), and the first V-blank-in that finds the list ended asks for it, late, counted in
 *    _vdp1_change_late_count. A commit asked for in the render callback or in the V-blank-in callback (#617) is
 *    found by _vdp1_change_commit_check(), after both. The next list's put waits for the sync's end (step 5): before
 *    it, vdp1_sync_render() finds this list's commit request and draws nothing. */
static void _vdp1_mode_variable_dma(void);
static void _vdp1_mode_variable_sync_render(void);
static void _vdp1_mode_variable_sprite_end(void);
static void _vdp1_mode_variable_vblank_in(void);
static void _vdp1_mode_variable_vblank_out(void);

static void _vdp1_mode_variable_change_write(void);
static void _vdp1_change_commit_taken(bool commit_now);
static void _vdp1_change_commit_check(void);

/* Interface to either of the three modes */
static const struct vdp1_mode_table {
    vdp1_mode_func_t dma;
    vdp1_mode_func_t sync_render;
    vdp1_mode_func_t sprite_end;
    vdp1_mode_func_t vblank_in;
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

static inline __always_inline void _vdp1_sync_put(void);
static inline __always_inline void _vdp1_dma_call(void);
static inline __always_inline void _vdp1_sync_render_call(void);
static inline __always_inline void _vdp1_sprite_end_call(void);
static inline __always_inline void _vdp1_vblank_in_call(void);
static inline __always_inline void _vdp1_vblank_out_call(void);

static void _vdp1_dma_transfer(const scu_dma_handle_t *dma_handle);

static void _vdp2_init(void);

static void _vdp1_dma_level_end_handler(void *work);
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

bool
vdp_dma_xfer_enqueue(void *dst, const void *src, size_t len)
{
    return (dma_queue_enqueue(&_state.dma_queue, dst, src, len) == 0);
}

bool
vdp_dma_capacity_set(uint16_t capacity)
{
    return __dma_queue_capacity_set(&_state.dma_queue, capacity);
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

    if ((_state.flags & SYNC_FLAG_VDP1_SYNC) == SYNC_FLAG_VDP1_SYNC) {
        return;
    }

    if ((_state.vdp1.flags & VDP1_FLAG_REQUEST_XFER_LIST) != VDP1_FLAG_REQUEST_XFER_LIST) {
        return;
    }

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    _state.flags |= SYNC_FLAG_MASK_V1SVBI | SYNC_FLAG_MASK_V1SVBO;

    cpu_intc_mask_set(sr_mask);

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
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

void
vdp1_sync_wait(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(0);

    while ((_state.flags & SYNC_FLAG_VDP1_SYNC) == SYNC_FLAG_VDP1_SYNC) {
    }

    cpu_intc_mask_set(sr_mask);

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

void
vdp1_sync_interval_set(int8_t interval)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    _state_vdp1()->shadow_ioregs.tvmr &= ~VDP1_TVMR_VBE;

    vdp1_ioregs->tvmr = _state_vdp1()->shadow_ioregs.tvmr;

    uint8_t mode;

    if (interval == 0) {
        mode = VDP1_INTERVAL_MODE_AUTO;

        vdp1_ioregs->fbcr = VDP1_FBCR_NONE;
    } else if (interval < 0) {
        mode = VDP1_INTERVAL_MODE_VARIABLE;

        /* Normalize the frame rate:
         *  0: no frame rate cap
         *  n: at most one frame every n + 1 fields (_vdp1_mode_variable_vblank_in
         *     changes frame buffers when the count reaches n), so 1 caps at 30 Hz on
         *     NTSC and 25 Hz on PAL, 2 at 20 and 16.7 Hz, 5 at 10 and 8.3 Hz. The cap
         *     counts fields, never 60 Hz: vdp2_tvmd_refresh_rate_get() gives the
         *     rate (#37). */
        _state.vdp1.frame_rate = -interval - 1;
        _state.vdp1.frame_count = 0;

        vdp2_tvmd_vblank_in_next_wait(1);
        vdp1_ioregs->ptmr = VDP1_PTMR_IDLE;
        vdp1_ioregs->fbcr = VDP1_FBCR_FCM_FCT;
        vdp2_tvmd_vcount_wait(0);
    } else {
        mode = VDP1_INTERVAL_MODE_FIXED;

        _state.vdp1.frame_rate = interval;
        _state.vdp1.frame_count = 0;

        vdp1_ioregs->fbcr = VDP1_FBCR_FCM_FCT;
    }

    _state.vdp1.interval_mode = mode;
    _state.vdp1.change_late = 0;
    _state.vdp1.commit_owed = 0;

    _state.vdp1.current_mode = &_vdp1_mode_table[mode];
}

vdp_sync_mode_t
vdp1_sync_mode_get(void)
{
    return _state.vdp1.fb_mode;
}

void
vdp1_sync_mode_set(vdp_sync_mode_t mode)
{
    _state.vdp1.fb_mode = mode;
}

void
vdp1_sync_change_set(vdp1_sync_change_t change)
{
    /* The V-blank-in handler writes the same word of the state (its bit fields): masked, neither write is lost */
    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    _state.vdp1.change_commit = (change == VDP1_SYNC_CHANGE_COMMIT) ? 1 : 0;
    _state.vdp1.commit_owed = 0;
    _state.vdp1.frame_count = 0;

    _vdp1_change_late_count = 0;

    cpu_intc_mask_set(sr_mask);
}

vdp1_sync_change_t
vdp1_sync_change_get(void)
{
    return (_state.vdp1.change_commit != 0) ? VDP1_SYNC_CHANGE_COMMIT : VDP1_SYNC_CHANGE_DRAWN;
}

uint32_t
vdp1_sync_change_late_get(void)
{
    return _vdp1_change_late_count;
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

    _vdp1_sync_put();

    scu_dma_handle_t * const dma_handle = &_vdp1_dma_handle;

    dma_handle->dnr = CPU_CACHE_THROUGH | (uintptr_t)cmdts;
    dma_handle->dnw = VDP1_VRAM(index * sizeof(vdp1_cmdt_t));
    dma_handle->dnc = count * sizeof(vdp1_cmdt_t);

    _vdp1_dma_transfer(dma_handle);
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

void
vdp1_sync_put_wait(void)
{
    if ((_state.vdp1.flags & VDP1_FLAG_REQUEST_XFER_LIST) != VDP1_FLAG_REQUEST_XFER_LIST) {
        return;
    }

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(0);

    while ((_state.vdp1.flags & VDP1_FLAG_LIST_XFERRED) != VDP1_FLAG_LIST_XFERRED) {
    }

    cpu_intc_mask_set(sr_mask);
}

void
vdp1_sync_render(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    if ((_state.vdp1.flags & VDP1_FLAG_REQUEST_COMMIT_LIST) == VDP1_FLAG_REQUEST_COMMIT_LIST) {
        return;
    }

    if ((_state.vdp1.flags & VDP1_FLAG_REQUEST_XFER_LIST) != VDP1_FLAG_REQUEST_XFER_LIST) {
        return;
    }

    while ((_state.vdp1.flags & VDP1_FLAG_LIST_XFERRED) != VDP1_FLAG_LIST_XFERRED) {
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

void
vdp2_sync(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    if ((_state.flags & (SYNC_FLAG_VDP2_SYNC)) == SYNC_FLAG_VDP2_SYNC) {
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

    _state.flags |= SYNC_FLAG_VDP2_SYNC;

    cpu_intc_mask_set(sr_mask);

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
}

void
vdp2_sync_wait(void)
{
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

    return callback_list_callback_add(_dma_callback_list, callback_handler, work);
}

void
vdp_dma_callback_remove(callback_id_t callback_id)
{
    assert(cpu_dual_executor_get() == CPU_MASTER);

    callback_list_callback_remove(_dma_callback_list, callback_id);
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
    __dma_queue_init(&_state.dma_queue);

    _dma_callback_list = __callback_list_alloc(DMA_QUEUE_REQUESTS_MAX_COUNT);
}

static void
_dma_queue_transfer(void)
{
    dma_queue_t * const dma_queue = &_state.dma_queue;

    if (dma_queue_count_get(dma_queue) == 0) {
        return;
    }

    /* Indirect, each stretch of transfers with the write address add value its
     * destinations take (__dma_queue_transfer, #788) */
    __dma_queue_transfer(dma_queue, SCU_DMA_LEVEL_QUEUE);

    dma_queue_clear(dma_queue);

    /* Each slot taken and cleared in one step: a vdp_dma_callback_add() of a callback of this list between a slot's
     * call and a clear of the whole list was cleared without its call (#781) */
    callback_list_process_clear(_dma_callback_list);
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
    _state.vdp1.commit_owed = 0;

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

static inline void __always_inline
_vdp1_sync_put(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    /* Wait when a previous list is still transferring, or when the VDP1 is
     * rendering. We don't have to wait for request for frame buffer change
     * as at that point, the VDP1 is idling */
    if ((_state.vdp1.flags & VDP1_FLAG_REQUEST_COMMIT_LIST) == VDP1_FLAG_REQUEST_COMMIT_LIST) {
        while ((_state.vdp1.flags & VDP1_FLAG_LIST_COMMITTED) != VDP1_FLAG_LIST_COMMITTED) {
        }

        /* #906. A list held for the commit stays in the buffer being drawn, its commit request standing, until the
         * change: vdp1_sync_render() would find that request and draw nothing of the next list, and a draw started
         * before the change would be cut by it (#527, _vdp1_mode_variable_vblank_out). So the next list waits for the
         * sync's end, at the VBLANK-OUT after the change, which comes with the program's next VDP2 commit */
        if ((_state.vdp1.change_commit != 0) &&
            (_state.vdp1.interval_mode == VDP1_INTERVAL_MODE_VARIABLE)) {
            while ((_state.flags & SYNC_FLAG_VDP1_SYNC) == SYNC_FLAG_VDP1_SYNC) {
            }
        }
    } else if ((_state.vdp1.flags & VDP1_FLAG_REQUEST_XFER_LIST) == VDP1_FLAG_REQUEST_XFER_LIST) {
        while ((_state.vdp1.flags & VDP1_FLAG_LIST_XFERRED) != VDP1_FLAG_LIST_XFERRED) {
        }
    }

    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    uint8_t state_vdp1_flags;
    state_vdp1_flags = _state.vdp1.flags;

    state_vdp1_flags &= ~VDP1_FLAG_LIST_XFERRED;
    state_vdp1_flags &= ~VDP1_FLAG_LIST_COMMITTED;
    state_vdp1_flags |= VDP1_FLAG_REQUEST_XFER_LIST;

    _state.vdp1.flags = state_vdp1_flags;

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

static inline void __always_inline
_vdp1_vblank_in_call(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    _state.vdp1.current_mode->vblank_in();

    DEBUG_PRINTF("%s: Exit L%i\n", __function_name, __LINE__);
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

static void
_vdp1_mode_auto_vblank_in(void)
{
    if ((_state.vdp1.flags & VDP1_FLAG_REQUEST_COMMIT_LIST) != VDP1_FLAG_REQUEST_COMMIT_LIST) {
        return;
    }

    /* Once a list: a VBLANK-OUT held past line 0 by a long callback leaves the
     * sync to the next one, and this VBLANK-IN came first (#437) */
    if ((_state.vdp1.flags & VDP1_FLAG_LIST_COMMITTED) == VDP1_FLAG_LIST_COMMITTED) {
        return;
    }

    _vdp1_sprite_end_call();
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

static void
_vdp1_mode_fixed_vblank_in(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    /* Cache the state to avoid multiple loads */
    uint8_t state_vdp1_flags;
    state_vdp1_flags = _state.vdp1.flags;

    if ((state_vdp1_flags & VDP1_FLAG_REQUEST_COMMIT_LIST) != VDP1_FLAG_REQUEST_COMMIT_LIST) {
        return;
    }

    /* A change asked for in the display comes in this V blank, and the
     * VBLANK-OUT after it ends the sync: nothing to count or write (#437) */
    if ((state_vdp1_flags & VDP1_FLAG_REQUEST_CHANGE) == VDP1_FLAG_REQUEST_CHANGE) {
        _state.vdp1.change_late = 0;

        return;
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

    /* The render callback after the change's write (#553): FCM and FCT are
     * taken at the field change (VDP1 User's Manual ST-013-R3, 4.2, p.38),
     * somewhere in this V blank, and a callback that ran before the write
     * (libgame2d's VDP2 commit, or a user's of any length) moved it past the
     * native's change, one line after VBLANK-IN: the change came a field late,
     * under the next list, and cut it. */
    if (sprite_end) {
        _state.vdp1.flags = state_vdp1_flags;

        _vdp1_sprite_end_call();

        /* The sprite end sets VDP1_FLAG_LIST_COMMITTED in _state, and the copy
         * is written back below: without reading it again the flag is lost and
         * the render callback runs again at the next VBLANK-IN (#79) */
        state_vdp1_flags = _state.vdp1.flags;
    }

    _state.vdp1.flags = state_vdp1_flags;

    _state.vdp1.frame_count++;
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

static void
_vdp1_mode_variable_vblank_in(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    /* Cache the state to avoid multiple loads */
    uint8_t state_vdp1_flags;
    state_vdp1_flags = _state.vdp1.flags;

    if ((state_vdp1_flags & VDP1_FLAG_REQUEST_COMMIT_LIST) != VDP1_FLAG_REQUEST_COMMIT_LIST) {
        return;
    }

    if ((state_vdp1_flags & VDP1_FLAG_REQUEST_CHANGE) == VDP1_FLAG_REQUEST_CHANGE) {
        /* A change asked for in the display comes in this V blank (#437) */
        _state.vdp1.change_late = 0;

        return;
    }

    const int8_t frame_rate = _state.vdp1.frame_rate;
    int8_t frame_count;
    frame_count = _state.vdp1.frame_count;

    const vdp1_transfer_status_t transfer_status =
      vdp1_transfer_status_get();

    const bool list_committed =
      ((state_vdp1_flags & VDP1_FLAG_LIST_COMMITTED) == VDP1_FLAG_LIST_COMMITTED);

    /* #906. This V-blank-in applies a VDP2 commit the program asked for before it: the handler commits after this
     * step (_vblank_in_handler) */
    const bool change_commit = (_state.vdp1.change_commit != 0);
    const bool commit_now =
      change_commit && ((_state.flags & SYNC_FLAG_VDP2_SYNC) == SYNC_FLAG_VDP2_SYNC);

    if (transfer_status.cef || list_committed) {
        if (change_commit) {
            /* #906. The list has ended: its change comes with the commit, or now if a commit already came while it
             * drew. No frame rate cap is counted, and no FCM is written alone: the program's commits pace it */
            if (commit_now || (_state.vdp1.commit_owed != 0)) {
                frame_count = -1;

                state_vdp1_flags |= VDP1_FLAG_REQUEST_CHANGE;

                _vdp1_mode_variable_change_write();
                _vdp1_change_commit_taken(commit_now);
            }
        } else if ((frame_count + 1) == frame_rate) {
            if (_state.vdp1.fb_mode == VDP1_FB_MODE_ERASE_CHANGE) {
                _state_vdp1()->shadow_ioregs.tvmr &= ~VDP1_TVMR_VBE;

                vdp1_ioregs->tvmr = _state_vdp1()->shadow_ioregs.tvmr;
                vdp1_ioregs->fbcr = VDP1_FBCR_FCM | _fbcr_field();
            }
            /* Resetting (-1 for undoing the increment at the end of
             * function) the frame count only when the list has been
             * committed is important because on the next VBLANK-IN, we need
             * to request to change frame buffers */
        } else if ((frame_rate == 0) || (frame_count >= frame_rate)) {
            frame_count = -1;

            state_vdp1_flags |= VDP1_FLAG_REQUEST_CHANGE;

            _vdp1_mode_variable_change_write();
        }

        /* The render callback after the change's write (#527): FCM and FCT
         * are taken at the field change (VDP1 User's Manual ST-013-R3, 4.2,
         * p.38), which the console makes at this blank's VBLANK-OUT (#604) and
         * the native one line after VBLANK-IN, and the callback (libgame2d's
         * VDP2 commit, or a user's of any length) written before it moved the
         * write past the native's change: the change then came a field late,
         * under the next list, and cut it.
         *
         * Avoid calling the sprite end mode callback more than once */
        if (!list_committed) {
            _state.vdp1.flags = state_vdp1_flags;

            _vdp1_sprite_end_call();

            /* VDP1_FLAG_LIST_COMMITTED, as in the fixed mode: with a frame rate
             * cap (-2 and lower) this VBLANK-IN doesn't change the frame
             * buffers, and the next one called the render callback again
             * (#79) */
            state_vdp1_flags = _state.vdp1.flags;
        }
    } else if (commit_now) {
        /* #906. The commit comes while the list still draws: its layers show over the last list until the first
         * V-blank-in that finds this one ended, which changes the buffers then, late */
        _state.vdp1.commit_owed = 1;
    }

    frame_count++;

    _state.vdp1.flags = state_vdp1_flags;
    _state.vdp1.frame_count = frame_count;
}

/* The variable mode's change, asked for at a V-blank-in: VBE for the erase, and FCM|FCT, which the console takes at
 * this blank's VBLANK-OUT when written anywhere in the V blank (#604). The caller sets VDP1_FLAG_REQUEST_CHANGE */
static void
_vdp1_mode_variable_change_write(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    _state_vdp1()->shadow_ioregs.tvmr &= ~VDP1_TVMR_VBE;

    /* VBE written here, at VBLANK-IN, reaches the erase of this
     * blank's change on the console: libgame2d clears lines 0 to 175
     * with this erase alone, VBE is 0 again at the next line 2, and
     * neither the Pong's ball leaves a trail nor the hold probe's
     * counter piles up there (SD folders 4-604 pong and 6-593 hold,
     * 8392bc8, 12-12-2026). */
    //? #906: from _vdp1_change_commit_check() VBE is written later in the V blank, after the V-blank-in and render
    //? callbacks; whether the console's erase still reaches as many lines then is not measured.
    if (_state.vdp1.fb_mode == VDP1_FB_MODE_ERASE_CHANGE) {
        _state_vdp1()->shadow_ioregs.tvmr |= VDP1_TVMR_VBE;
    }

    vdp1_ioregs->tvmr = _state_vdp1()->shadow_ioregs.tvmr;
    vdp1_ioregs->fbcr = VDP1_FBCR_FCM_FCT | _fbcr_field();

    _vdp1_change_requested();
}

/* #906. A change held for the commit has been asked for: late when no commit is applied at this V-blank-in, the
 * commit having come at an earlier one while the list drew */
static void
_vdp1_change_commit_taken(bool commit_now)
{
    if (!commit_now) {
        _vdp1_change_late_count++;
    }

    _state.vdp1.commit_owed = 0;
}

/* #906. Called by the V-blank-in handler after its callbacks, with a VDP2 commit due in this V blank and a VDP1 sync
 * running: a commit asked for in the render callback, which the variable mode's step calls after its own look at the
 * commit, or in the V-blank-in callback (#617), takes the change here, in the same V blank. With the commit asked for
 * before the V-blank-in the step has already taken it, and this finds the change asked for. */
static void
_vdp1_change_commit_check(void)
{
    if ((_state.vdp1.interval_mode != VDP1_INTERVAL_MODE_VARIABLE) || (_state.vdp1.change_commit == 0)) {
        return;
    }

    uint8_t state_vdp1_flags;
    state_vdp1_flags = _state.vdp1.flags;

    /* No list rendered, or its change already asked for */
    if ((state_vdp1_flags & (VDP1_FLAG_REQUEST_COMMIT_LIST | VDP1_FLAG_REQUEST_CHANGE)) !=
        VDP1_FLAG_REQUEST_COMMIT_LIST) {
        return;
    }

    const bool list_committed =
      ((state_vdp1_flags & VDP1_FLAG_LIST_COMMITTED) == VDP1_FLAG_LIST_COMMITTED);

    if (!list_committed && !vdp1_transfer_status_get().cef) {
        _state.vdp1.commit_owed = 1;

        return;
    }

    state_vdp1_flags |= VDP1_FLAG_REQUEST_CHANGE;

    _state.vdp1.flags = state_vdp1_flags;
    _state.vdp1.frame_count = 0;

    _vdp1_mode_variable_change_write();
    _vdp1_change_commit_taken(true);

    /* A list that ended after the step looked at it: its render callback once, after the change's write, as the step
     * calls it (#527) */
    if (!list_committed) {
        _vdp1_sprite_end_call();
    }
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

    scu_dma_config_set(SCU_DMA_LEVEL_VDP1, SCU_DMA_START_FACTOR_ENABLE, dma_handle, NULL);
    scu_dma_level_end_set(SCU_DMA_LEVEL_VDP1, _vdp1_dma_level_end_handler, NULL);

    cpu_cache_purge();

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

    __vdp2_commit(2);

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
extern uint32_t __smpc_peripheral_vblank_in(void) __weak;
extern void __smpc_peripheral_vblank_in_after(uint32_t field) __weak;

static void
_vblank_in_handler(void)
{
    DEBUG_PRINTF("%s: Enter L%i\n", __function_name, __LINE__);

    // First, before the two callbacks (#813): the program sets both, so their length is its own, and
    // INTBACK's window ends at VBLANK-OUT (ST-169-R1 p. 17 and figure 2.5, p. 18; p. 56 for both
    // collections), as the guns' ID check and EXLE need the V blank. A program that wants its callbacks'
    // work before the peripheral read asks for after_callbacks (#835): the guns still go first, and the
    // INTBACK goes at the handler's end, in the window or not at all.
    uint32_t smpc_field = 0;
    if (__smpc_peripheral_vblank_in != NULL) {
        smpc_field = __smpc_peripheral_vblank_in();
    }

    DEBUG_PRINTF("_state.vdp1.flags: 0x%02X\n", _state.vdp1.flags);

    uint8_t state_flags;
    state_flags = _state.flags;

    if ((state_flags & SYNC_FLAG_MASK_V1SVBI) == SYNC_FLAG_MASK_V1SVBI) {
        _vdp1_vblank_in_call();
    }

    callback_call(&_vblank_in_callback);

    /* #906. The change held for the commit, with a commit asked for in the render callback or in the callback above:
     * both run after the VDP1's step looked at the flags. Read as they are now (#617) */
    if ((_state.vdp1.change_commit != 0) &&
        ((_state.flags & (SYNC_FLAG_MASK_V1SVBI | SYNC_FLAG_VDP2_SYNC)) ==
         (SYNC_FLAG_MASK_V1SVBI | SYNC_FLAG_VDP2_SYNC))) {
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
    if ((_state.flags & SYNC_FLAG_VDP2_SYNC) == SYNC_FLAG_VDP2_SYNC) {
        _vdp2_sync_commit();
    }

    _dma_queue_transfer();

    _vdp2_sync_commit_wait();

    _state.flags &= ~SYNC_FLAG_VDP2_SYNC;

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
