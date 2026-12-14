/**
 *    Name:         vdp_frame.c
 *    Description:  A frame's pacing and its V-blank hand-over (#582): the count, the wait for the frame's end, and
 *                  the V-blank-in and V-blank-out steps, each an option (vdp_frame.h)
 *    Version:      0.2.0
 *    Created:      09-12-2026
 *    Modified:     14-12-2026 (0.2.0: vdp_frame_out_set, #486)
 *    Author:       Sebastian Toyos
 *
 *    What each step does and why it is where it is: vdp_frame.h. The steps run from Janus's V-blank handlers
 *    (vdp_sync.c) through its three callbacks, so a program that doesn't call vdp_frame_start runs none of this.
 */

#include <assert.h>
#include <stddef.h>

#include <cpu/intc.h>

#include <scu/dma.h>
#include <scu/ic.h>

#include <vdp.h>
#include <vdp_frame.h>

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

static void _frame_vblank_in(void *work);
static void _frame_vblank_in_after(void *work);
static void _frame_vblank_out(void *work);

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
        .regs            = VDP_FRAME_REGS_DMA,
        .regs_level      = VDP_FRAME_REGS_LEVEL,
        .regs_wait       = true,
        .rotation        = VDP_FRAME_ROTATION_WITH_REGS,
        .after_mask      = VDP_FRAME_MASK_KEEP,
        .after_ist_write = false,
        .after_ist       = 0,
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

    const uint8_t mask = cpu_intc_mask_get();

    cpu_intc_mask_set(VDP_FRAME_MASK_ALL);

    frame->vblank_ins = 0;
    frame->vblank_outs = 0;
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

/* The late rule now: double-density interlace is TVMD's LSMD at 11 (ST-058-R2, p. 17), read in the shadow, the mode
 * the program set, which the registers' step takes to VDP2. */
static vdp_frame_late_t
_frame_late(const vdp_frame_t *frame)
{
    const uint16_t tvmd = _state_vdp2()->shadow_regs.tvmd;
    const bool interlaced = (((tvmd >> VDP2_TVMD_LSMD_SHIFT) & VDP2_TVMD_LSMD_MASK) == VDP2_TVMD_LSMD_DOUBLE);

    return (vdp_frame_late_t)(interlaced ? frame->late_interlaced : frame->late);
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

bool
vdp_frame_wait(vdp_frame_t *frame)
{
    assert(frame != NULL);

    const int8_t count = frame->count;
    const uint8_t fields = frame->fields;

    if (frame->close != NULL) {
        frame->close(frame->close_work);
    }

    /* What the program wrote for this frame (the shadow, its list) is in memory before the handlers see it due. */
    __asm__ volatile ("" : : : "memory");

    frame->regs_due = true;

    if (count < 0) {
        frame->count = (int8_t)(count + fields);

        return false;
    }

    frame->list_due = true;

    if (!((count == 0) && _frame_count_stays(frame) && vdp2_tvmd_vblank_in())) {
        const uint32_t target = frame->vblank_ins + (uint32_t)count + 1;

        while ((int32_t)(frame->vblank_ins - target) < 0) {
        }
    }

    const uint32_t out = frame->vblank_outs;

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

static void
_frame_vblank_in(void *work)
{
    vdp_frame_t * const frame = work;
    const bool regs = frame->regs_due;

    if (regs) {
        vdp_frame_regs_send((vdp_frame_regs_t)frame->regs, frame->regs_level, frame->regs_wait);

        frame->regs_due = false;
    }

    if ((frame->rotation == VDP_FRAME_ROTATION_EACH) ||
        ((frame->rotation == VDP_FRAME_ROTATION_WITH_REGS) && regs)) {
        vdp2_scrn_rotation_tables_sync();
    }

    _frame_count_step(frame);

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

    if (frame->after_mask != VDP_FRAME_MASK_KEEP) {
        cpu_intc_mask_set(frame->after_mask);
    }

    handler(frame->after_work);

    if (frame->after_ist_write) {
        scu_ic_status_set(frame->after_ist);
    }

    cpu_intc_mask_set(mask);
}

static void
_frame_vblank_out(void *work)
{
    vdp_frame_t * const frame = work;

    if (frame->fbcr_write) {
        MEMORY_WRITE(16, VDP1(FBCR), frame->fbcr);
    }

    if (frame->list_due) {
        if (frame->list != NULL) {
            frame->list(frame->list_work);
        }

        frame->list_due = false;
    }

    if (frame->out != NULL) {
        frame->out(frame->out_work);
    }

    frame->vblank_outs++;
}
