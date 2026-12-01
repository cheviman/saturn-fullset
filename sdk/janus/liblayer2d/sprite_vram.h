/**
 *    Name:         sprite_vram.h
 *    Description:  VDP1 VRAM for sprites (#121): characters, colour lookup tables and Gouraud tables placed
 *                  inside the regions vdp1_vram_partitions_set cuts, each freeable, and loaded by the
 *                  SCU DMA at VBLANK-IN through Janus's queue (vdp_dma_enqueue).
 *    Version:      0.2.0
 *    Created:      21-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _LAYER2D_SPRITE_VRAM_H_
#define _LAYER2D_SPRITE_VRAM_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include "vram_pool.h"

__BEGIN_DECLS

// CMDSRCA (a character), CMDCOLR in colour mode 1 (a lookup table) and CMDGRDA (a Gouraud table) each hold
// the VDP1 VRAM address divided by 8: VDP1 User's Manual (ST-013-R3), command table, as rules.py reads
// CMDSRCA (#119); Janus writes them shifted by 3 (vdp1/cmdt.h:314, 347, 415) and the emulator reads them
// shifted back (emu/src/vdp1/vdp1.cpp:913, 966, 968). So everything placed here starts on 8 bytes.
#define SPRITE_VRAM_ALIGN 8
// A lookup table is 16 RGB1555 words (vdp1_clut_t); a Gouraud table, the 4 corners' RGB1555 words
// (vdp1_gouraud_table_t). Each is one block of its region.
#define SPRITE_VRAM_LUT_SIZE 32
#define SPRITE_VRAM_GOURAUD_SIZE 8
// The characters' block: a choice, not a hardware fact. 32 bytes is an 8x8 cell at 4 bits a dot, the
// smallest character a sprite sheet is cut into (#129); the references cost 2 bytes a block in work RAM,
// 1/16 of the region (27646 bytes for Janus's default 0x6BFE0, vdp1/vram.h). A program whose characters
// are not multiples of it passes SPRITE_VRAM_ALIGN, the least the hardware addresses, at 1/4 of the region.
#define SPRITE_VRAM_CHAR_BLOCK_DEFAULT 32

typedef enum sprite_vram_kind {
	SPRITE_VRAM_CHAR,
	SPRITE_VRAM_LUT,
	SPRITE_VRAM_GOURAUD,
	SPRITE_VRAM_KIND_COUNT
} sprite_vram_kind_t;

// Cuts the texture, Gouraud and lookup table regions vdp1_vram_partitions_get gives, after
// vdp1_vram_partitions_set (Janus calls it with vdp1/vram.h's defaults at start). Again after a new
// vdp1_vram_partitions_set: what was placed before is forgotten, and the regions are cleared. Returns 0,
// or -1 when char_block_size is not a multiple of SPRITE_VRAM_ALIGN, and then what was cut before stays
// as it was. A region too small for one block places nothing.
int sprite_vram_init(uint32_t char_block_size);
void sprite_vram_deinit(void);

// Places size bytes of a kind: its VDP1 VRAM address, aligned as its command table field counts it.
// NULL when it doesn't fit, with fail (if not NULL) saying what was asked and what is free.
void *sprite_vram_alloc(sprite_vram_kind_t kind, uint32_t size, vram_pool_fail_t *fail);

// Frees what sprite_vram_alloc gave; -1 for an address it didn't give.
int sprite_vram_free(sprite_vram_kind_t kind, void *addr);

// The bytes free in the regions sprite_vram_init cut, all together, for what shows the memory in use (#29). False
// when it has cut none. A region too small for one block counts as used.
bool sprite_vram_free_get(uint32_t *free);

// Queues the copy of size bytes from src to dst (in VDP1 VRAM) for the next VBLANK-IN. src is read then,
// not now, so it must stay as it is until that VBLANK-IN has passed. false when Janus's queue is full
// this frame, and nothing is queued.
bool sprite_vram_load(void *dst, const void *src, uint32_t size);

__END_DECLS

#endif /* !_LAYER2D_SPRITE_VRAM_H_ */
