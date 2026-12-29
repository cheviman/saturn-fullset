/**
 *    Name:         sprite_vram.h
 *    Description:  VDP1 VRAM for sprites (#121): characters, colour lookup tables and Gouraud tables placed
 *                  inside the regions vdp1_vram_partitions_set cuts, each freeable, and loaded by the
 *                  SCU DMA at VBLANK-IN through Janus's queue (vdp_dma_enqueue).
 *    Version:      0.2.3
 *    Created:      21-11-2026
 *    Modified:     18-12-2026 (0.2.2: examples under ### Example, which clangd's hover shows as a title, #867; an
 *                  example for every function, #44);
 *                  13-12-2026 (0.2.1: a doc comment for every public name, #44);
 *                  30-11-2026
 *                  29-12-2026 (0.2.3: the memories a load reads from, #1154)
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief VDP1 VRAM for sprites (#121): characters, colour lookup tables and Gouraud tables placed inside the regions
 * vdp1_vram_partitions_set cuts, each freeable, and loaded by the SCU DMA at VBLANK-IN through Janus's queue
 * (vdp_dma_enqueue).
 */

#ifndef _LAYER2D_SPRITE_VRAM_H_
#define _LAYER2D_SPRITE_VRAM_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include "vram_pool.h"

__BEGIN_DECLS

/// CMDSRCA (a character), CMDCOLR in colour mode 1 (a lookup table) and CMDGRDA (a Gouraud table) each hold
/// the VDP1 VRAM address divided by 8: VDP1 User's Manual (ST-013-R3), command table, as rules.py reads
/// CMDSRCA (#119); Janus writes them shifted by 3 (vdp1/cmdt.h:314, 347, 415) and the emulator reads them
/// shifted back (emu/src/vdp1/vdp1.cpp:913, 966, 968). So everything placed here starts on 8 bytes.
#define SPRITE_VRAM_ALIGN 8
/// A lookup table is 16 RGB1555 words (vdp1_clut_t); a Gouraud table, the 4 corners' RGB1555 words
/// (vdp1_gouraud_table_t). Each is one block of its region.
#define SPRITE_VRAM_LUT_SIZE 32
/** Size in bytes of one Gouraud table in its region: the 4 corners' RGB1555 words, 8 bytes total. */
#define SPRITE_VRAM_GOURAUD_SIZE 8
/// The characters' block: a choice, not a hardware fact. 32 bytes is an 8x8 cell at 4 bits a dot, the
/// smallest character a sprite sheet is cut into (#129); the references cost 2 bytes a block in work RAM,
/// 1/16 of the region (27646 bytes for Janus's default 0x6BFE0, vdp1/vram.h). A program whose characters
/// are not multiples of it passes SPRITE_VRAM_ALIGN, the least the hardware addresses, at 1/4 of the region.
#define SPRITE_VRAM_CHAR_BLOCK_DEFAULT 32

/**
 * The kind of a VDP1 VRAM block placed in a sprite_vram region: characters, colour lookup tables, or Gouraud tables.
 */
typedef enum sprite_vram_kind {
	/** Characters' region: the sprite sheet's pixel data, cut into blocks of char_block_size bytes. */
	SPRITE_VRAM_CHAR,
	/** Colour lookup tables' region: each table is 16 RGB1555 words (32 bytes) for CMDCOLR in colour mode 1. */
	SPRITE_VRAM_LUT,
	/** Gouraud tables' region: each table is 4 corners' RGB1555 words (8 bytes) for CMDGRDA. */
	SPRITE_VRAM_GOURAUD,
	/** Number of kinds, used to iterate over all regions. */
	SPRITE_VRAM_KIND_COUNT
} sprite_vram_kind_t;

/// Cuts the texture, Gouraud and lookup table regions vdp1_vram_partitions_get gives, after
/// vdp1_vram_partitions_set (Janus calls it with vdp1/vram.h's defaults at start). Again after a new
/// vdp1_vram_partitions_set: what was placed before is forgotten, and the regions are cleared. Returns 0,
/// or -1 when char_block_size is not a multiple of SPRITE_VRAM_ALIGN, and then what was cut before stays
/// as it was. A region too small for one block places nothing.
///
/// @param char_block_size The size in bytes of one character block; must be a non-zero multiple of SPRITE_VRAM_ALIGN.
/// @return 0 on success, -1 when char_block_size is not a valid multiple and the previous cut stays.
///
/// ### Example
/// @code{.c}
/// if (sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT) != 0) {
/// 	// the block isn't a multiple of SPRITE_VRAM_ALIGN
/// }
/// @endcode
int sprite_vram_init(uint32_t char_block_size);
/**
 * Releases the pools cut by sprite_vram_init and clears the cut flags.
 *
 * ### Example
 * @code{.c}
 * sprite_vram_deinit();
 * @endcode
 */
void sprite_vram_deinit(void);

/// Places size bytes of a kind: its VDP1 VRAM address, aligned as its command table field counts it.
/// NULL when it doesn't fit, with fail (if not NULL) saying what was asked and what is free.
///
/// @param kind The region to allocate from.
/// @param size The number of bytes to place in the region.
/// @param fail When not NULL, filled with the requested size and the free and largest contiguous bytes when the
/// 	        allocation fails.
/// @return The VDP1 VRAM address of the allocated block, or NULL when it does not fit.
///
/// ### Example
/// @code{.c}
/// vram_pool_fail_t fail;
/// void *lut = sprite_vram_alloc(SPRITE_VRAM_LUT, SPRITE_VRAM_LUT_SIZE, &fail); // after sprite_vram_init
/// if (lut == NULL) {
/// 	// fail says why
/// }
/// @endcode
void *sprite_vram_alloc(sprite_vram_kind_t kind, uint32_t size, vram_pool_fail_t *fail);

/// Frees what sprite_vram_alloc gave; -1 for an address it didn't give.
///
/// @param kind The region the address belongs to.
/// @param addr The address sprite_vram_alloc returned.
/// @return 0 when freed, -1 for an address the region did not give.
///
/// ### Example
/// @code{.c}
/// void *lut = sprite_vram_alloc(SPRITE_VRAM_LUT, SPRITE_VRAM_LUT_SIZE, NULL); // after sprite_vram_init
/// if (lut != NULL) {
/// 	sprite_vram_free(SPRITE_VRAM_LUT, lut);
/// }
/// @endcode
int sprite_vram_free(sprite_vram_kind_t kind, void *addr);

/// The bytes free in the regions sprite_vram_init cut, all together, for what shows the memory in use (#29). False
/// when it has cut none. A region too small for one block counts as used.
///
/// @param free Receives the total bytes free across all cut regions.
/// @return true when at least one region has been cut, false when none has.
///
/// ### Example
/// @code{.c}
/// uint32_t free_bytes;
/// if (sprite_vram_free_get(&free_bytes)) {
/// 	// free_bytes is what the cut regions have free
/// }
/// @endcode
bool sprite_vram_free_get(uint32_t *free);

/// Queues the copy of size bytes from src to dst (in VDP1 VRAM) for the next VBLANK-IN. src is read then,
/// not now, so it must stay as it is until that VBLANK-IN has passed. false when Janus's queue hasn't room for it
/// this frame, and nothing is queued.
///
/// src is read by the SCU's DMA, which reaches work RAM-H and the A-bus (a cartridge), not low work RAM (SCU User's
/// Manual, Figure 2.2, p. 17), and it can't be on the B-bus, where dst is (the VDP1's, VDP2's and sound memories):
/// the call asserts, naming them (vdp_dma_enqueue, scu/dma_rules.h). Neither end has an alignment to keep, and size
/// has no limit here: Janus splits a load past what one transfer holds. What is in low work RAM is copied to VRAM by
/// the CPU instead, or to work RAM-H first.
///
/// @param dst The VDP1 VRAM address to copy to.
/// @param src The source address to copy from; must remain valid until the next VBLANK-IN.
/// @param size The number of bytes to copy.
/// @return true when the whole load was queued, false when the DMA queue hasn't room for it.
///
/// ### Example
/// @code{.c}
/// extern const uint8_t sheet[SPRITE_VRAM_CHAR_BLOCK_DEFAULT]; // the program's characters
/// void *chars = sprite_vram_alloc(SPRITE_VRAM_CHAR, sizeof sheet, NULL); // after sprite_vram_init
/// if ((chars != NULL) && !sprite_vram_load(chars, sheet, sizeof sheet)) {
/// 	// the queue was full this frame: load again the next one
/// }
/// @endcode
bool sprite_vram_load(void *dst, const void *src, uint32_t size);

__END_DECLS

#endif /* !_LAYER2D_SPRITE_VRAM_H_ */
