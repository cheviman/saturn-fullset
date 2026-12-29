/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>
#include <stdio.h>

#include <cpu/intc.h>

#include "internal.h"

/* No transfer to wait on. The fields are unsigned (cpu_dmac_channel_t and
 * scu_dma_level_t are uint32_t), so this is past CPU_DMAC_CHANNEL_COUNT and
 * SCU_DMA_LEVEL_COUNT and gst_put_wait skips it. Without it the static state
 * starts at zero and gst_put_wait, before any gst_put, waited on CPU DMAC
 * channel 0 and SCU DMA level 0, whatever the program had them doing (#113) */
#define GST_TRANSFER_NONE ((uint32_t)-1)

/* The most bytes of one transfer on SCU DMA level 1: its byte count has 12 bits in direct mode, 0 standing for 1000H
 * (Sega Saturn Technical Bulletin #39; scu/dma.h, scu_dma_transfer). Level 0 takes 100000H */
#define GST_SCU_SMALL_LEN_MAX 0x1000

#define GST_SOURCE_MESSAGE_SIZE 112

#ifndef NDEBUG
/* Tables in memory neither path reads (#1195): until then nothing was sent and nothing said. Out of __gst_put, whose
 * two paths don't pay for the message's room on the stack */
static void __noreturn __noinline
_source_refused(const void *source __unused)
{
    const char *why = "";

    __janus_assert_words(
        static char message[GST_SOURCE_MESSAGE_SIZE];

        (void)snprintf(message, sizeof(message),
            "gst_put: no DMA of libmic3d's reads the Gouraud tables at 0x%08lX (work RAM or the A-bus)",
            (unsigned long)source);
        why = message;
    )

    /* What assert calls, picolibc's name for it (#48) */
    __janus_assert_fail("__gst_put", why);
}
#endif /* !NDEBUG */

void
__gst_init(void)
{
    gst_t * const gst = __state.gst;

    gst->dma_level = GST_TRANSFER_NONE;
    gst->dma_channel = GST_TRANSFER_NONE;

    gst_unset();
}

void
gst_set(vdp1_vram_t vram_base)
{
    POSTED_CHECK();

    gst_t * const gst = __state.gst;

    gst->vram_base = vram_base;
    gst->slot_base = vram_base >> 3;
}

void
gst_unset(void)
{
    POSTED_CHECK();

    gst_set(0x00000000);
}

void
gst_put(const vdp1_gouraud_table_t *gouraud_tables, uint32_t put_count)
{
    POSTED_CHECK();

    gst_t * const gst = __state.gst;

    __gst_put(gouraud_tables, gst->vram_base, put_count);
}

/* Waits for the transfers gst_put (and the lights' __light_gst_put) started
 * since the last wait: one on the CPU's DMAC, one on the SCU's DMA, or both
 * when tables came from low work RAM and from work RAM-H or the A-bus. A
 * transfer it has waited for is forgotten, so the next wait without a gst_put returns at once (#113) */
void
gst_put_wait(void)
{
    POSTED_CHECK();

    gst_t * const gst = __state.gst;

    if (gst->dma_channel < CPU_DMAC_CHANNEL_COUNT) {
        cpu_dmac_transfer_wait(gst->dma_channel);
    }

    if (gst->dma_level < SCU_DMA_LEVEL_COUNT) {
        scu_dma_transfer_wait(gst->dma_level);
    }

    gst->dma_channel = GST_TRANSFER_NONE;
    gst->dma_level = GST_TRANSFER_NONE;
}

void
__gst_put(const vdp1_gouraud_table_t *gouraud_tables, vdp1_vram_t vram_base, uint32_t put_count)
{
    if (put_count == 0) {
        return;
    }

    gst_t * const gst = __state.gst;

    /* The low 27 bits, the memory whatever the partition, cached or cache-through (scu/dma_rules.h). Until #1195 bits
     * 20 to 23 alone were looked at, which took the A-bus at 22000000H for work RAM-H and sent nothing from the 4 MB
     * RAM cartridge at 22400000H */
    const uintptr_t source = (uintptr_t)gouraud_tables & SCU_DMA_ADDRESS_MASK;

    /* The SCU's DMA, started from the main CPU, reaches Work RAM-H, the
     * A-Bus and the B-Bus, not Work RAM-L (SCU User's Manual, third version,
     * 1994, 2.1 DMA Transfer, page 17, Figure 2.2): tables in low work RAM go
     * with the CPU's DMAC. The B-bus is where the VDP1 is, and the SCU needs
     * two buses
     * //? The CPU's DMAC from the B-bus to the VDP1 isn't tried, so tables there are refused */
    /* Work RAM-H is the top of the 27 bits, one compare; an address below a range's first wraps past its size */
    if ((source >= SCU_DMA_WORK_RAM_H_FIRST) ||
        ((source - SCU_DMA_BUS_A_FIRST) < (SCU_DMA_BUS_A_END - SCU_DMA_BUS_A_FIRST))) {
        const size_t len = put_count * sizeof(vdp1_gouraud_table_t);

        /* gst_put_wait waits for one SCU level: a put before this one, not yet waited for, is waited for here, so only
         * one stays (#113) */
        if (gst->dma_level < SCU_DMA_LEVEL_COUNT) {
            scu_dma_transfer_wait(gst->dma_level);
        }

        /* Level 1 when it is the free one (#828), level 0 being busy; else level 0, which waits for it to be free
         * (scu_dma_config_set). Not level 2: it waits for level 1 before it starts (Sega Saturn Technical Bulletin,
         * SCU, No. 35). The V-blank-in runs the frame's list on level 1 and replaces the level's registers if it comes
         * between their write and the start, so a put there is chosen and started with interrupts masked (on the
         * native over 600 fields, copies started on level 1 unmasked were lost, one a field at worst, and none masked).
         * Level 0 may have to be waited for, and is waited for unmasked, its end interrupt taken */
        /* Since #838 scu_dma_transfer waits unmasked, then masks from the registers to the start itself */
        const uint32_t sr_mask = cpu_intc_mask_get();
        cpu_intc_mask_set(15);
        const uint32_t unused = (uint32_t)scu_dma_level_unused_get();
        gst->dma_level = ((unused == 1) && (len <= GST_SCU_SMALL_LEN_MAX)) ? 1 : 0;

        if (gst->dma_level == 0) {
            cpu_intc_mask_set(sr_mask);
        }

        scu_dma_transfer(gst->dma_level, (void *)vram_base, gouraud_tables, len);
        cpu_intc_mask_set(sr_mask);
    } else if ((source - LWRAM(0)) < LWRAM_SIZE) {
        gst->dma_channel = 0;

        cpu_dmac_transfer(gst->dma_channel, (void *)vram_base, gouraud_tables, put_count * sizeof(vdp1_gouraud_table_t));
    }
#ifndef NDEBUG
    else {
        _source_refused(gouraud_tables);
    }
#endif /* !NDEBUG */
}
