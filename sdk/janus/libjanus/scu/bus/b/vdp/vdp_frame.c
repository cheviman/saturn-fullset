/**
 *    Name:         vdp_frame.c
 *    Description:  A frame's pacing and its V-blank hand-over (#582): the count, the wait for the frame's end, and
 *                  the V-blank-in and V-blank-out steps, each an option (vdp_frame.h)
 *    Version:      0.10.0
 *    Created:      09-12-2026
 *    Modified:     14-12-2026 (0.2.0: vdp_frame_out_set, #486)
 *                  15-12-2026 (0.3.0: the rotation tables in the registers' SCU DMA, #804)
 *                  16-12-2026 (0.4.0: the frame's V-blank-out counted from its V-blank-in, not from the wait, #835)
 *                  24-12-2026 (0.5.0: the transfer's tables kept from one V-blank-in to the next, #1001)
 *                  24-12-2026 (0.6.0: regs_each, the registers of a program that ends no frame, #933)
 *                  25-12-2026 (0.7.0: the rotation tables only with a rotation screen on, #1041)
 *                  25-12-2026 (0.8.0: after_pass, and the callback's IST written at the handler's mask, #1045)
 *                  29-12-2026 (0.9.0: the count stepped at the V-blank-out, and a list left waiting by every wait,
 *                              both options, #550)
 *                  29-12-2026 (0.10.0: the frame buffer change by the frame's fields, by the drawing's end and by the
 *                              interlaced field, and vdp_frame_change_wait, #1206)
 *    Author:       Sebastian Toyos
 *
 *    What each step does and why it is where it is: vdp_frame.h. The steps run from Janus's V-blank handlers
 *    (vdp_sync.c) through its three callbacks, so a program that doesn't call vdp_frame_start runs none of this.
 */

#include <assert.h>
#include <stddef.h>

#include <cpu/cache.h>
#include <cpu/intc.h>

#include <scu/dma.h>
#include <scu/ic.h>

#include <vdp.h>
#include <vdp_frame.h>
#include <vdp2/fields.h>
#include <watch.h>

#include "vdp-internal.h"

/* The interrupt mask at which the callbacks change: 15, every interrupt but the NMI held (SR's I3-I0, SH7604
 * Hardware Manual 2.1.2, p. 16). */
#define VDP_FRAME_MASK_ALL      15
/* The SCU DMA levels, 0 to 2 (SCU User's Manual 2.1, p. 16). */
#define VDP_FRAME_LEVEL_LAST    2
/* The registers' level by default: 2, the highest of the three priorities (SCU User's Manual, 3.2 DMA Control
 * Registers, p. 41), so their transfer goes ahead of a lower level's in the V blank. Janus's own transfers use 0
 * (VDP1) and 1 (the queue, vdp_sync.c). */
#define VDP_FRAME_REGS_LEVEL    2
/* The fewest fields at which VDP_FRAME_LATE_MADE_UP makes up a late frame, by default: 1, every frame's. */
#define VDP_FRAME_LATE_FIELDS   1
/* VDP2's 144 registers, the shadow's words (vdp2_ioregs_t). */
#define VDP_FRAME_REGS_BYTES    (sizeof(vdp2_ioregs_t))
#define VDP_FRAME_REGS_WORDS    (VDP_FRAME_REGS_BYTES / sizeof(uint16_t))
/* The rotation parameter tables, A and B: 60H bytes of each go to VRAM, B 80H after A (vdp2_vram_tables.c; ST-058-R2
 * 6.3, Figures 6.2 and 6.3). */
#define VDP_FRAME_ROTATION_TABLES   2
#define VDP_FRAME_ROTATION_BYTES    (VDP2_FIELDS_RPT_LONGS * sizeof(uint32_t))
/* The transfer table of steps 1 and 2 by DMA (#804): the registers, table A, table B. Its base on the boundary of its
 * size's power of two, 36 bytes to 64, or the level locks up (scu/dma.h, scu_dma_level_cfg_t). */
#define VDP_FRAME_XFERS_MAX         3
#define VDP_FRAME_XFERS_ALIGN       64
#define VDP_FRAME_ROTATION_ALIGN    32
/* A longword's address: its low two bits 0 (SH7604 Hardware Manual 2.2.2, p. 18). */
#define VDP_FRAME_LONG_MASK         3UL
/* FBCR's words (VDP1 User's Manual ST-013-R3, 4.2, p. 38-43): FCM bit 1, FCT bit 0, DIL bit 2, DIE bit 3. */
#define VDP_FRAME_FBCR_ONE_CYCLE    0x0000
#define VDP_FRAME_FBCR_ERASE        0x0002
#define VDP_FRAME_FBCR_CHANGE       0x0003
#define VDP_FRAME_FBCR_DIL          0x0004
#define VDP_FRAME_FBCR_DIE          0x0008
#define VDP_FRAME_FBCR_MODE         (VDP_FRAME_FBCR_ERASE | 0x0001)
/* EDSR's CEF, bit 1: the drawing has ended (ST-013-R3 4.6). */
#define VDP_FRAME_EDSR_CEF          0x0002

static void _frame_vblank_in(void *work);
static void _frame_vblank_in_after(void *work);
static void _frame_vblank_out(void *work);
static bool _frame_wait_out(vdp_frame_t *frame, uint8_t fields);
static uint8_t _frame_change(const vdp_frame_t *frame);

/* The transfer's two tables: with the registers, and the rotation tables alone, whose base is on the boundary of 24
 * bytes' power of two, 32. Filled when the program gives other tables, not at each V-blank-in (#1001): nothing in them
 * changes from one to the next, and the SCU doesn't write to them. The SCU reads them from memory, which holds what the
 * CPU wrote, since the SH-2's cache writes through (SH7604 Hardware Manual 8.4.2, p. 219). */
static struct {
    scu_dma_xfer_t all[VDP_FRAME_XFERS_MAX] __aligned(VDP_FRAME_XFERS_ALIGN);
    scu_dma_xfer_t rotation[VDP_FRAME_ROTATION_TABLES] __aligned(VDP_FRAME_ROTATION_ALIGN);
} _frame_xfers;

void
vdp_frame_init(vdp_frame_t *frame, uint8_t fields)
{
    assert(frame != NULL);
    assert(fields > 0);

    *frame = (vdp_frame_t){
        .fields          = fields,
        .count           = (int8_t)(fields - 1),
        .late            = VDP_FRAME_LATE_KEPT,
        .late_interlaced = VDP_FRAME_LATE_RELOAD,
        .late_fields     = VDP_FRAME_LATE_FIELDS,
        .reload          = (int8_t)(fields - 1),
        .count_at        = VDP_FRAME_COUNT_VBLANK_IN,
        .list_each_wait  = false,
        .regs            = VDP_FRAME_REGS_DMA,
        .regs_level      = VDP_FRAME_REGS_LEVEL,
        .regs_wait       = true,
        .regs_each       = false,
        .rotation        = VDP_FRAME_ROTATION_WITH_REGS,
        .after_mask      = VDP_FRAME_MASK_KEEP,
        .after_pass      = SCU_IC_MASK_NONE,
        .after_ist_write = false,
        .after_ist       = 0,
        .change          = VDP_FRAME_CHANGE_FIXED,
        .change_interlaced = VDP_FRAME_CHANGE_FIXED,
        .fbcr_write      = false,
        .fbcr            = 0,
        .close           = NULL,
        .after           = NULL,
        .out             = NULL,
        .list            = NULL
    };
}

void
vdp_frame_start(vdp_frame_t *frame)
{
    assert(frame != NULL);
    assert(frame->regs_level <= VDP_FRAME_LEVEL_LAST);
    /* The change by the count reads it before the V-blank-out's step, which needs the step there */
    assert(((frame->change != VDP_FRAME_CHANGE_FIELDS) && (frame->change != VDP_FRAME_CHANGE_DRAWN)) ||
        (frame->count_at == VDP_FRAME_COUNT_VBLANK_OUT));

    const uint8_t mask = cpu_intc_mask_get();

    cpu_intc_mask_set(VDP_FRAME_MASK_ALL);

    frame->one_cycle = false;
    frame->held = false;
    frame->vblank_ins = 0;
    frame->vblank_outs = 0;
    frame->vblank_in_outs = 0;
    frame->regs_due = false;
    frame->list_due = false;

    vdp_sync_vblank_in_set(_frame_vblank_in, frame);
    vdp_sync_vblank_in_after_set(_frame_vblank_in_after, frame);
    vdp_sync_vblank_out_set(_frame_vblank_out, frame);

    cpu_intc_mask_set(mask);
}

void
vdp_frame_stop(void)
{
    const uint8_t mask = cpu_intc_mask_get();

    cpu_intc_mask_set(VDP_FRAME_MASK_ALL);

    vdp_sync_vblank_in_clear();
    vdp_sync_vblank_in_after_clear();
    vdp_sync_vblank_out_clear();

    cpu_intc_mask_set(mask);
}

/* Double-density interlace is TVMD's LSMD at 11 (ST-058-R2, p. 17), read in the shadow, the mode the program set,
 * which the registers' step takes to VDP2. */
static bool
_frame_interlaced(void)
{
    const uint16_t tvmd = _state_vdp2()->shadow_regs.tvmd;

    return (((tvmd >> VDP2_TVMD_LSMD_SHIFT) & VDP2_TVMD_LSMD_MASK) == VDP2_TVMD_LSMD_DOUBLE);
}

/* The late rule now. */
static vdp_frame_late_t
_frame_late(const vdp_frame_t *frame)
{
    return (vdp_frame_late_t)(_frame_interlaced() ? frame->late_interlaced : frame->late);
}

/* The change rule now. The mode is read only where the two rules differ, so a frame with one rule pays nothing for
 * it at its V-blank-outs. */
static uint8_t
_frame_change(const vdp_frame_t *frame)
{
    if (frame->change == frame->change_interlaced) {
        return frame->change;
    }

    return _frame_interlaced() ? frame->change_interlaced : frame->change;
}

static void
_frame_fbcr_write(vdp_frame_t *frame, uint16_t fbcr)
{
    MEMORY_WRITE(16, VDP1(FBCR), fbcr);
    frame->one_cycle = ((fbcr & VDP_FRAME_FBCR_MODE) == VDP_FRAME_FBCR_ONE_CYCLE);
}

static bool
_frame_drawn(void)
{
    return (MEMORY_READ(16, VDP1(EDSR)) & VDP_FRAME_EDSR_CEF) != 0;
}

/* Whether the count, at 0, stays there at the next V-blank-in. */
static bool
_frame_count_stays(const vdp_frame_t *frame)
{
    switch (_frame_late(frame)) {
    case VDP_FRAME_LATE_MADE_UP:
        return (frame->fields < frame->late_fields);
    case VDP_FRAME_LATE_RELOAD:
        return (frame->reload == 0);
    case VDP_FRAME_LATE_KEPT:
    default:
        return true;
    }
}

static void
_frame_count_step(vdp_frame_t *frame)
{
    const int8_t count = frame->count;

    if (count > 0) {
        frame->count = (int8_t)(count - 1);

        return;
    }

    switch (_frame_late(frame)) {
    case VDP_FRAME_LATE_MADE_UP:
        if ((frame->fields >= frame->late_fields) && (count > INT8_MIN)) {
            frame->count = (int8_t)(count - 1);
        }
        break;
    case VDP_FRAME_LATE_RELOAD:
        frame->count = frame->reload;
        break;
    case VDP_FRAME_LATE_KEPT:
    default:
        break;
    }
}

/* The wait with the count stepped at the V-blank-out. The count is read, the list asked for and the target taken with
 * the interrupts masked, so that no V-blank-out steps the count between them. */
static bool
_frame_wait_out(vdp_frame_t *frame, uint8_t fields)
{
    const uint8_t mask = cpu_intc_mask_get();

    cpu_intc_mask_set(VDP_FRAME_MASK_ALL);

    const int8_t count = frame->count;

    if ((count >= 0) || frame->list_each_wait) {
        frame->list_due = true;
    }

    if (count < 0) {
        frame->count = (int8_t)(count + fields);

        cpu_intc_mask_set(mask);

        return false;
    }

    const uint32_t target = frame->vblank_outs + (uint32_t)count + 1;

    cpu_intc_mask_set(mask);

    while ((int32_t)(frame->vblank_outs - target) < 0) {
    }

    /* With the change that waits for the drawing's end, the frame lasts until its list has gone */
    while (frame->list_due && (_frame_change(frame) == VDP_FRAME_CHANGE_DRAWN)) {
    }

    frame->count = (int8_t)(fields - 1);

    return true;
}

bool
vdp_frame_wait(vdp_frame_t *frame)
{
    assert(frame != NULL);

    WATCH_SCOPE("vdp_frame_wait: the frame");

    const bool counted_out = (frame->count_at == VDP_FRAME_COUNT_VBLANK_OUT);
    const int8_t count = frame->count;
    const uint8_t fields = frame->fields;

    /* The list that waits is withdrawn before the close writes over what it is sent from: the one the close leaves
     * takes its place. */
    if (frame->list_each_wait) {
        frame->list_due = false;
    }

    if (frame->close != NULL) {
        frame->close(frame->close_work);
    }

    /* What the program wrote for this frame (the shadow, its list) is in memory before the handlers see it due. */
    __asm__ volatile ("" : : : "memory");

    frame->regs_due = true;

    if (counted_out) {
        return _frame_wait_out(frame, fields);
    }

    if (frame->list_each_wait) {
        frame->list_due = true;
    }

    if (count < 0) {
        frame->count = (int8_t)(count + fields);

        return false;
    }

    frame->list_due = true;

    uint32_t out;

    if (!((count == 0) && _frame_count_stays(frame) && vdp2_tvmd_vblank_in())) {
        const uint32_t target = frame->vblank_ins + (uint32_t)count + 1;

        while ((int32_t)(frame->vblank_ins - target) < 0) {
        }

        /* The V-blank-out after that V-blank-in. A V-blank-in's handler that lasts past it, its interrupt held until
         * the handler ends, has that V-blank-out run before the program goes on: counted from the V-blank-in, not
         * from here, it isn't waited for again (#835) */
        out = frame->vblank_in_outs;
    } else {
        out = frame->vblank_outs;
    }

    while (frame->vblank_outs == out) {
    }

    frame->count = (int8_t)(fields - 1);

    return true;
}

void
vdp_frame_close_set(vdp_frame_t *frame, callback_handler_t handler, void *work)
{
    assert(frame != NULL);

    frame->close = handler;
    frame->close_work = work;
}

void
vdp_frame_out_set(vdp_frame_t *frame, callback_handler_t handler, void *work)
{
    assert(frame != NULL);

    const uint8_t mask = cpu_intc_mask_get();

    cpu_intc_mask_set(VDP_FRAME_MASK_ALL);

    frame->out = handler;
    frame->out_work = work;

    cpu_intc_mask_set(mask);
}

void
vdp_frame_after_set(vdp_frame_t *frame, callback_handler_t handler, void *work)
{
    assert(frame != NULL);

    const uint8_t mask = cpu_intc_mask_get();

    cpu_intc_mask_set(VDP_FRAME_MASK_ALL);

    frame->after = handler;
    frame->after_work = work;

    cpu_intc_mask_set(mask);
}

void
vdp_frame_list_set(vdp_frame_t *frame, callback_handler_t handler, void *work)
{
    assert(frame != NULL);

    const uint8_t mask = cpu_intc_mask_get();

    cpu_intc_mask_set(VDP_FRAME_MASK_ALL);

    frame->list = handler;
    frame->list_work = work;

    cpu_intc_mask_set(mask);
}

/* Step 1: the shadow to VDP2's registers (vdp_frame_regs_t). */
void
vdp_frame_regs_send(vdp_frame_regs_t regs, uint8_t level, bool wait)
{
    const uint16_t * const shadow = _state_vdp2()->shadow_regs.buffer;

    switch (regs) {
    case VDP_FRAME_REGS_CPU: {
        volatile uint16_t * const vdp2_regs = (volatile uint16_t *)VDP2(0);

        for (uint32_t k = 0; k < VDP_FRAME_REGS_WORDS; k++) {
            vdp2_regs[k] = shadow[k];
        }
        break;
    }
    case VDP_FRAME_REGS_DMA:
        assert(level <= VDP_FRAME_LEVEL_LAST);

        /* Janus's transfer (scu_dma.c), which waits first for a transfer still running on the level, whose
         * registers can't be written while it runs (SCU User's Manual 3.2, p. 43), and on level 2 for level 1's.
         * Janus's own commit (vdp-internal.c) purges the shadow's lines from the cache before it: not here. The
         * transfer reads memory, which holds what the CPU wrote, since the SH-2's cache writes through (SH7604
         * Hardware Manual 8.4.2, p. 219); and the purge runs uncached, about 600 master cycles of the handler on
         * the native (sgl_handover.py, 09-12-2026). */
        scu_dma_transfer((scu_dma_level_t)level, (void *)VDP2(0), (const void *)shadow, VDP_FRAME_REGS_BYTES);

        if (wait) {
            scu_dma_transfer_wait((scu_dma_level_t)level);
        }
        break;
    case VDP_FRAME_REGS_NONE:
    default:
        break;
    }
}

/* The two transfer tables for the program's rotation tables: false where they can't go by DMA (_frame_dma_send). Apart
 * from the step, which runs it once, so that the V-blank-in doesn't fetch it. */
static bool __noinline
_frame_xfers_fill(vdp2_vram_t vram, const vdp2_scrn_rotation_table_t *tables)
{
    if ((((uintptr_t)vram & VDP_FRAME_LONG_MASK) != 0) || (((uintptr_t)tables & VDP_FRAME_LONG_MASK) != 0)) {
        return false;
    }

    for (uint32_t t = 0; t < VDP_FRAME_ROTATION_TABLES; t++) {
        _frame_xfers.rotation[t].len = VDP_FRAME_ROTATION_BYTES;
        _frame_xfers.rotation[t].dst = (uint32_t)vram + (t * VDP2_FIELDS_RPT_B_OFFSET);
        _frame_xfers.rotation[t].src = (uint32_t)tables[t];
    }

    /* The last entry's end bit, or the level locks up (scu/dma.h, SCU_DMA_INDIRECT_TABLE_END) */
    _frame_xfers.rotation[VDP_FRAME_ROTATION_TABLES - 1].src |= SCU_DMA_INDIRECT_TABLE_END;

    _frame_xfers.all[0].len = VDP_FRAME_REGS_BYTES;
    _frame_xfers.all[0].dst = VDP2(0);
    _frame_xfers.all[0].src = (uint32_t)_state_vdp2()->shadow_regs.buffer;

    for (uint32_t t = 0; t < VDP_FRAME_ROTATION_TABLES; t++) {
        _frame_xfers.all[t + 1] = _frame_xfers.rotation[t];
    }

    return true;
}

/* Steps 1 and 2 as one SCU DMA, indirect, on the registers' level (#804): the shadow when the registers are due, then
 * 60H bytes of table A and of table B, from the tables vdp2_scrn_rotation_tables_set keeps. The 96 word writes of
 * vdp2_scrn_rotation_tables_sync kept the CPU 814 of the 1814 master cycles from the V-blank-in to libsgl's
 * slIntFunction function (the native, sgl_system's intf_f1_6400 disc, the mid step's first frame, 789a8822): the SCU
 * writes them beside the steps after it, as it writes the registers. Every entry goes to the B-bus, so one write
 * address add value serves the table (scu_dma_write_stride_get; DxAD is the level's, SCU User's Manual, Figure 3.5,
 * p. 42). false, and nothing sent, when there are no tables, or when table A or the tables' memory is not on a
 * longword: the CPU's copy writes them whole there.
 * //? The SCU's writes into VDP2 VRAM from an address that is a multiple of 2 but not of 4 aren't measured: those go
 * by the CPU's copy, as before.
 * //? A program that changes its tables in slIntFunction's function, or another callback after this step, while the
 * transfer still reads them, gives VRAM part of each: as with the shadow, which the transfer reads beside the
 * program's writes since #582. With regs_wait the step waits for the transfer's end.
 * //? The level could be armed before the blank and started by the V-blank-in itself (DxFT 0), with no CPU work here.
 * When it starts then, against the interrupt, is the console's to say: sdk/tests/console_probes's dma_vblank (#814). */
static bool
_frame_dma_send(const vdp_frame_t *frame, bool regs)
{
    vdp2_vram_t vram;
    const vdp2_scrn_rotation_table_t * const tables = __vdp2_scrn_rotation_tables_get(&vram);
    const scu_dma_xfer_t * const first = &_frame_xfers.rotation[0];

    if (tables == NULL) {
        return false;
    }

    /* The tables of the V-blank-in before, by the entry they were written in. Ones that can't go by DMA aren't
     * written, so they are looked at every time */
    if (((uint32_t)tables != first->src) || ((uint32_t)vram != first->dst)) {
        if (!_frame_xfers_fill(vram, tables)) {
            return false;
        }
    }

    assert(frame->regs_level <= VDP_FRAME_LEVEL_LAST);

    const scu_dma_level_t level = (scu_dma_level_t)frame->regs_level;

    __scu_dma_table_start(level, regs ? _frame_xfers.all : _frame_xfers.rotation, scu_dma_write_stride_get(VDP2(0)));

    if (frame->regs_wait) {
        scu_dma_transfer_wait(level);
    }

    return true;
}

/* Whether the VDP2 will read the rotation tables in the display that comes: the shadow's RBG0 or RBG1 is on. */
static inline bool
_frame_rotation_shown(void)
{
    return (vdp2_regs_word_get(BGON) & VDP2_FIELDS_BGON_ROTATION) != 0;
}

static void
_frame_vblank_in(void *work)
{
    vdp_frame_t * const frame = work;
    /* The count before its step: at 0 or below, a frame that lasts its fields ends at this V-blank-in */
    const bool regs = frame->regs_each ? (frame->count <= 0) : frame->regs_due;
    const bool rotation = (frame->rotation == VDP_FRAME_ROTATION_EACH) ||
        ((frame->rotation == VDP_FRAME_ROTATION_WITH_REGS) && regs) ||
        ((frame->rotation == VDP_FRAME_ROTATION_SHOWN) && _frame_rotation_shown());

    /* By DMA, the rotation tables go in the registers' transfer, or alone where no registers are due (#804) */
    const bool sent = rotation && (frame->regs == VDP_FRAME_REGS_DMA) && _frame_dma_send(frame, regs);

    if (!sent) {
        if (regs) {
            vdp_frame_regs_send((vdp_frame_regs_t)frame->regs, frame->regs_level, frame->regs_wait);
        }

        if (rotation) {
            vdp2_scrn_rotation_tables_sync();
        }
    }

    if (regs) {
        frame->regs_due = false;
    }

    if (frame->count_at == VDP_FRAME_COUNT_VBLANK_IN) {
        _frame_count_step(frame);
    }

    frame->vblank_in_outs = frame->vblank_outs;
    frame->vblank_ins++;
}

static void
_frame_vblank_in_after(void *work)
{
    vdp_frame_t * const frame = work;
    const callback_handler_t handler = frame->after;

    if (handler == NULL) {
        return;
    }

    const uint8_t mask = cpu_intc_mask_get();
    const uint8_t after_mask = (frame->after_mask != VDP_FRAME_MASK_KEEP) ? frame->after_mask : mask;

    cpu_intc_mask_set(after_mask);

    handler(frame->after_work);

    /* IMS before IST: the SCU passes a request that waited to the CPU at the IMS write that unmasks it, and one the CPU
     * has is not taken back by the IST write (#780, #1006). Both at the handler's mask, so nothing comes between them */
    cpu_intc_mask_set(mask);

    if (frame->after_pass != SCU_IC_MASK_NONE) {
        scu_ic_mask_chg(SCU_IC_MASK_ALL & ~(scu_ic_mask_t)frame->after_pass, SCU_IC_MASK_NONE);
    }

    if (frame->after_ist_write) {
        scu_ic_status_set(frame->after_ist);
    }

    if (frame->after_pass != SCU_IC_MASK_NONE) {
        /* Taken here, before the rest of the handler */
        cpu_intc_mask_set(after_mask);
        cpu_intc_mask_set(mask);
    }
}

/* Step 6, FBCR by the change rule (vdp_frame_change_t). Returns whether the list may go at this V-blank-out: with
 * VDP_FRAME_CHANGE_DRAWN it goes only with the change that shows the one before, so send comes back false unless the
 * count is 0 and the drawing has ended. */
static bool
_frame_change_step(vdp_frame_t *frame, bool send)
{
    const int8_t count = frame->count;

    switch (_frame_change(frame)) {
    case VDP_FRAME_CHANGE_FIELDS:
        if (frame->fields == 1) {
            _frame_fbcr_write(frame, VDP_FRAME_FBCR_ONE_CYCLE);
        } else if (count <= 0) {
            _frame_fbcr_write(frame, VDP_FRAME_FBCR_CHANGE);
        } else if (count == 1) {
            _frame_fbcr_write(frame, VDP_FRAME_FBCR_ERASE);
        }
        return send;
    case VDP_FRAME_CHANGE_DRAWN:
        /* EDSR is read only with the count at 0 */
        if (count != 0) {
            return false;
        }
        if (!_frame_drawn()) {
            if (frame->one_cycle) {
                _frame_fbcr_write(frame, VDP_FRAME_FBCR_CHANGE);
            }
            return false;
        }
        if (send) {
            _frame_fbcr_write(frame, VDP_FRAME_FBCR_CHANGE);
        }
        return send;
    case VDP_FRAME_CHANGE_FIELD:
        _frame_fbcr_write(frame, VDP_FRAME_FBCR_DIE |
            ((vdp2_tvmd_field_scan_get() != 0) ? VDP_FRAME_FBCR_DIL : 0));
        return send;
    case VDP_FRAME_CHANGE_FIXED:
    default:
        if (frame->fbcr_write) {
            _frame_fbcr_write(frame, frame->fbcr);
        }
        return send;
    }
}

static void
_frame_vblank_out(void *work)
{
    vdp_frame_t * const frame = work;
    const bool counted_out = (frame->count_at == VDP_FRAME_COUNT_VBLANK_OUT);

    if (!frame->held) {
        /* With the count stepped here the list goes when it runs out: at 0 or below before this V-blank-out's step */
        const bool send = _frame_change_step(frame,
            frame->list_due && (!counted_out || (frame->count <= 0)));

        if (send) {
            if (frame->list != NULL) {
                frame->list(frame->list_work);
            }

            frame->list_due = false;
        }

        if (counted_out) {
            _frame_count_step(frame);
        }
    }

    if (frame->out != NULL) {
        frame->out(frame->out_work);
    }

    frame->vblank_outs++;
}

bool
vdp_frame_change_wait(vdp_frame_t *frame, int8_t count_held)
{
    assert(frame != NULL);

    WATCH_SCOPE("vdp_frame_change_wait: the VDP1's drawing");

    if (_frame_drawn()) {
        return false;
    }

    const uint8_t mask = cpu_intc_mask_get();

    cpu_intc_mask_set(VDP_FRAME_MASK_ALL);

    frame->held = true;
    frame->count = count_held;
    _frame_fbcr_write(frame, VDP_FRAME_FBCR_CHANGE);

    cpu_intc_mask_set(mask);

    while (!_frame_drawn()) {
    }

    cpu_intc_mask_set(VDP_FRAME_MASK_ALL);

    frame->count = (int8_t)(frame->fields - 1);
    frame->held = false;

    cpu_intc_mask_set(mask);

    return true;
}
