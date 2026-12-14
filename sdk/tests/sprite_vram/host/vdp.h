/**
 *    Name:         vdp.h
 *    Description:  Stands in for Janus's vdp.h on the PC (sprite_vram_test): the DMA queue's three calls
 *                  sprite_vram.c makes, declared as vdp.h declares them; the test defines them over a
 *                  queue of its own; and the transfer's limit, as vdp.h gives it (#198).
 *    Version:      0.1.2
 *    Created:      21-11-2026
 *    Modified:     14-12-2026 (0.1.2: vdp_dma_capacity_get, #788)
 *    Author:       Sebastian Toyos
 */

#ifndef SPRITE_VRAM_TEST_VDP_H
#define SPRITE_VRAM_TEST_VDP_H

#include <stddef.h>
#include <stdint.h>

/* As vdp.h defines them: a transfer of the queue moves at most 4 KB, so a copy takes that many requests. */
#define VDP_DMA_XFER_MAX (0x1000)
#define VDP_DMA_XFER_COUNT(len) (((len) + VDP_DMA_XFER_MAX - 1) / VDP_DMA_XFER_MAX)

void vdp_dma_enqueue(void *dst, const void *src, size_t len);
uint32_t vdp_dma_count_get(void);
uint32_t vdp_dma_capacity_get(void);

#endif
