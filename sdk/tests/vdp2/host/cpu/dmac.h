/**
 *    Name:         dmac.h
 *    Description:  Stands in for Janus's cpu/dmac.h when vdp2_vram.c is built on the PC (vdp2_test, #187):
 *                  vdp2_vram.c takes only cpu_dmac_memset from it, for __vdp2_vram_init's VRAM clear, and
 *                  the real header brings in the SH-2's on-chip registers. vdp2_test.c defines the function.
 *    Version:      0.1.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VDP2_TEST_CPU_DMAC_H
#define VDP2_TEST_CPU_DMAC_H

#include <stddef.h>
#include <stdint.h>

// As in Janus's cpu/dmac.h.
typedef uint32_t cpu_dmac_channel_t;

extern void cpu_dmac_memset(cpu_dmac_channel_t ch, void *dst, uint32_t value, size_t size);

#endif
