/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <gamemath/defs.h>

#include "internal.h"

#define ADDRESS_SPACE_REGION(x) ((((uintptr_t)(x)) >> 20) & 0x0F)

/* No transfer to wait on. The fields are unsigned (cpu_dmac_channel_t and
 * scu_dma_level_t are uint32_t), so this is past CPU_DMAC_CHANNEL_COUNT and
 * SCU_DMA_LEVEL_COUNT and gst_put_wait skips it. Without it the static state
 * starts at zero and gst_put_wait, before any gst_put, waited on CPU DMAC
 * channel 0 and SCU DMA level 0, whatever the program had them doing (#113) */
#define GST_TRANSFER_NONE ((uint32_t)-1)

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
    gst_t * const gst = __state.gst;

    gst->vram_base = vram_base;
    gst->slot_base = vram_base >> 3;
}

void
gst_unset(void)
{
    gst_set(0x00000000);
}

void
gst_put(const vdp1_gouraud_table_t *gouraud_tables, uint32_t put_count)
{
    gst_t * const gst = __state.gst;

    __gst_put(gouraud_tables, gst->vram_base, put_count);
}

/* Waits for the transfers gst_put (and the lights' __light_gst_put) started
 * since the last wait: one on the CPU's DMAC, one on the SCU's DMA, or both
 * when tables came from both work RAMs. A transfer it has waited for is
 * forgotten, so the next wait without a gst_put returns at once (#113) */
void
gst_put_wait(void)
{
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

    const uint32_t address_space = ADDRESS_SPACE_REGION(gouraud_tables);

    /* The SCU's DMA, started from the main CPU, reaches Work RAM-H, the
     * A-Bus and the B-Bus, not Work RAM-L (SCU User's Manual, third version,
     * 1994, 2.1 DMA Transfer, page 17, Figure 2.2): tables in low work RAM go
     * with the CPU's DMAC */
    if (address_space == ADDRESS_SPACE_REGION(HWRAM(0))) {
        gst->dma_level = max(0, (int32_t)scu_dma_level_unused_get());

        scu_dma_transfer(gst->dma_level, (void *)vram_base, gouraud_tables, put_count * sizeof(vdp1_gouraud_table_t));
    } else if (address_space == ADDRESS_SPACE_REGION(LWRAM(0))) {
        gst->dma_channel = 0;

        cpu_dmac_transfer(gst->dma_channel, (void *)vram_base, gouraud_tables, put_count * sizeof(vdp1_gouraud_table_t));
    }
}
