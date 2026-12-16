/**
 *    Name:         vdp.h
 *    Description:  Stands in for Janus's vdp.h on the PC (sprite_vram_test): the DMA queue's one call
 *                  sprite_vram.c makes, declared as vdp.h declares it; the test defines it over a
 *                  queue of its own.
 *    Version:      0.1.4
 *    Created:      21-11-2026
 *    Modified:     15-12-2026 (0.1.3: the transfer's limit 100000H, #796)
 *                  15-12-2026 (0.1.4: vdp_dma_enqueue says whether it queued, the only call the layer makes, #809)
 *    Author:       Sebastian Toyos
 */

#ifndef SPRITE_VRAM_TEST_VDP_H
#define SPRITE_VRAM_TEST_VDP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool vdp_dma_enqueue(void *dst, const void *src, size_t len);

#endif
