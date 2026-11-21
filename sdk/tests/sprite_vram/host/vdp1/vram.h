/**
 *    Name:         vram.h
 *    Description:  Stands in for Janus's vdp1/vram.h on the PC (sprite_vram_test): the partitions' structure
 *                  with the fields sprite_vram.c reads, as vdp1/vram.h has them (its command table and
 *                  table types as void pointers, since the test never reads through them), and the getter
 *                  the test defines.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SPRITE_VRAM_TEST_VDP1_VRAM_H
#define SPRITE_VRAM_TEST_VDP1_VRAM_H

#include <stdint.h>

typedef struct vdp1_vram_partitions {
	void *cmdt_base;
	uint32_t cmdt_size;

	void *texture_base;
	uint32_t texture_size;

	void *gouraud_base;
	uint32_t gouraud_size;

	void *clut_base;
	uint32_t clut_size;

	void *remaining_base;
	uint32_t remaining_size;
} vdp1_vram_partitions_t;

void vdp1_vram_partitions_get(vdp1_vram_partitions_t *vram_partitions);

#endif
