/**
 *    Name:         vdp.h
 *    Description:  Stands in for Janus's vdp.h on the PC (sprite_vram_test): the DMA queue's two calls
 *                  sprite_vram.c makes, declared as vdp.h declares them; the test defines them over a
 *                  queue of its own.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SPRITE_VRAM_TEST_VDP_H
#define SPRITE_VRAM_TEST_VDP_H

#include <stddef.h>
#include <stdint.h>

void vdp_dma_enqueue(void *dst, const void *src, size_t len);
uint32_t vdp_dma_count_get(void);

#endif
