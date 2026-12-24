/**
 *    Name:         loading_screen.c
 *    Description:  libgame2d's loading screens (#914): the frame on the screen moved by liblayer2d's loading.h while the
 *                  game waits on the drive. The pieces that are a tile map's are filled in tile_map.c.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <vdp.h>

#include "../liblayer2d/loading.h"

#include "game2d-internal.h"

void
loadingSpritesBlink(struct loading_piece *piece, int fields)
{
	assert((piece != NULL) && (fields >= 1) && "loadingSpritesBlink: no piece, or a step of no fields");

	*piece = (loading_piece_t)LOADING_BLINK(VDP2_SCRN_SPRITE, (uint16_t)fields);
}

void
loadingSpriteColors(struct loading_piece *piece, Sprite sprite, int first, int count, int fields)
{
	assert((piece != NULL) && (fields >= 1) && "loadingSpriteColors: no piece, or a step of no fields");
	assert((sprite.bpp == BPP_256) && "loadingSpriteColors: a sprite of 256 colours only");
	assert((first >= 0) && (count >= 2) && ((first + count) <= GAME_SPRITE_PALETTE_SIZE) &&
	    "loadingSpriteColors: colours outside the sprite's palette");

	*piece = (loading_piece_t)LOADING_COLOURS(VDP2_CRAM_ADDR(CRAM_SPRITES_FIRST +
	    (sprite.palette * GAME_SPRITE_PALETTE_SIZE) + (uint32_t)first), (uint16_t)count, (uint16_t)fields);
}

void
startLoading(struct loading_piece *pieces, int count)
{
	GAME2D_READY("startLoading");
	assert((count >= 1) && "startLoading: no pieces");

	// FRAME_SYNC_FIELD keeps the last frame's registers for the next endFrame, and there is none until the load ends:
	// they are committed now, over the frame before's, which are on the screen.
	if (__game2d.sync == FRAME_SYNC_FIELD) {
		__game2d_regs_fresh();
		vdp2_sync();
		vdp2_sync_wait();
	}
	loading_start(pieces, (uint32_t)count);
}

void
stopLoading(void)
{
	loading_stop();
}
