/**
 *    Name:         dma-queue.h
 *    Description:  Stands in for Janus's sys/dma-queue.h on the PC (sprite_vram_test): the queue's first length,
 *                  Janus's value (kernel/sys/dma-queue.h), the capacity the test's queue has.
 *    Version:      0.1.2
 *    Created:      21-11-2026
 *    Modified:     14-12-2026 (0.1.1: sprite_vram.c asks the capacity, vdp_dma_capacity_get, #788)
 *                  15-12-2026 (0.1.2: sprite_vram.c passes vdp_dma_enqueue's answer on, #809)
 *    Author:       Sebastian Toyos
 */

#ifndef SPRITE_VRAM_TEST_DMA_QUEUE_H
#define SPRITE_VRAM_TEST_DMA_QUEUE_H

#define DMA_QUEUE_REQUESTS_MAX_COUNT (16)

#endif
