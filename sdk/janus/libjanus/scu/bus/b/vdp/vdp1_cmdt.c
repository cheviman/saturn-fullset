/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>
#include <stdbool.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

#include <cpu/cache.h>
#include <cpu/instructions.h>

#include <vdp1/cmdt.h>
#include <vdp1/vram.h>

#include <gamemath/uint32.h>

#include "vdp-internal.h"

vdp1_cmdt_list_t *
vdp1_cmdt_list_alloc(uint16_t count)
{
    assert(count > 0);

    vdp1_cmdt_list_t *cmdt_list;
    cmdt_list = malloc(sizeof(vdp1_cmdt_list_t));
    assert(cmdt_list != NULL);

    vdp1_cmdt_t *cmdts;
    cmdts = memalign(sizeof(vdp1_cmdt_t), count * sizeof(vdp1_cmdt_t));
    assert(cmdts != NULL);

    vdp1_cmdt_list_init(cmdt_list, cmdts);

    return cmdt_list;
}

void
vdp1_cmdt_list_free(vdp1_cmdt_list_t *cmdt_list)
{
    assert(cmdt_list != NULL);
    assert(cmdt_list->cmdts != NULL);

    cmdt_list->count = 0;

    free(cmdt_list->cmdts);
    free(cmdt_list);
}

void
vdp1_cmdt_list_init(vdp1_cmdt_list_t *cmdt_list, vdp1_cmdt_t *cmdts)
{
    assert(cmdt_list != NULL);
    assert(cmdts != NULL);

    cmdt_list->cmdts = cmdts;
    cmdt_list->count = 0;
}

/* The smallest boundary an SCU indirect table starts on: 32 bytes for a table
 * of 24 bytes or less, and the power of two its size rounds up to above that
 * (Sega's list of SCU specification changes, "the SCU bulletin", item 25) */
#define ORDERLIST_BOUNDARY_MIN 32

vdp1_cmdt_orderlist_t *
vdp1_cmdt_orderlist_alloc(uint16_t count)
{
    assert(count > 0);

    /* The block holds the count entries vdp1_cmdt_orderlist_init writes
     * (#726: it held one), and starts on the boundary of the power of two
     * the table's size rounds up to, ORDERLIST_BOUNDARY_MIN at the least
     * (the SCU bulletin, item 25) */
    const uint32_t size = count * sizeof(vdp1_cmdt_orderlist_t);

    uint32_t boundary;
    boundary = uint32_pow2_round_next(size);

    if (boundary < ORDERLIST_BOUNDARY_MIN) {
        boundary = ORDERLIST_BOUNDARY_MIN;
    }

    vdp1_cmdt_orderlist_t * const cmdt_orderlist = memalign(boundary, size);
    assert(cmdt_orderlist != NULL);

    vdp1_cmdt_orderlist_init(cmdt_orderlist, count);

    return cmdt_orderlist;
}

void
vdp1_cmdt_orderlist_free(vdp1_cmdt_orderlist_t *cmdt_orderlist)
{
    assert(cmdt_orderlist != NULL);

    free(cmdt_orderlist);
}

void
vdp1_cmdt_orderlist_init(vdp1_cmdt_orderlist_t *cmdt_orderlist, uint16_t count)
{
    assert(cmdt_orderlist != NULL);
    assert(count > 0);

    scu_dma_xfer_t *xfer_table;
    xfer_table = (scu_dma_xfer_t *)cmdt_orderlist;

    for (uint32_t i = 0; i < count; i++) {
        xfer_table->len = sizeof(vdp1_cmdt_t);
        xfer_table->dst = 0x00000000;
        xfer_table->src = 0x00000000;

        xfer_table++;
    }
}

void
vdp1_cmdt_orderlist_vram_patch(vdp1_cmdt_orderlist_t *cmdt_orderlist,
  const vdp1_cmdt_t *cmdt_base, uint16_t count)
{
    assert(cmdt_orderlist != NULL);
    assert(count > 0);

    scu_dma_xfer_t * const xfer_table = (scu_dma_xfer_t *)cmdt_orderlist;

    for (uint32_t i = 0; i < count; i++) {
        xfer_table[i].dst = (uintptr_t)cmdt_base + (i * sizeof(vdp1_cmdt_t));
    }

    /* The end bit is bit 31 of the last entry's read address, its source word
     * (the SCU bulletin, item 25), as vdp1_cmdt_orderlist_end sets it (#727:
     * it was set in the byte count, which the SCU does not read for it) */
    xfer_table[count - 1].src |= SCU_DMA_INDIRECT_TABLE_END;
}
