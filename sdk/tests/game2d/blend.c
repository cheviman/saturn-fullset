/**
 *    Name:         blend.c
 *    Description:  drawSpriteBlend (#721): a 256-colour sprite blended over a tile map and over the back screen at
 *                  two shares, and drawn whole beside them with drawSpriteFrame. blend.py works each dot out from the
 *                  manual's formula and the colours, and reads the frame.
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 *
 *    FIELD 1 runs it with setFrameSync(FRAME_SYNC_FIELD); FOUR 1 loads the map four times, all behind the sprites, so
 *    the blended sprites' number is the one over the sprites' (game2d-internal.h). The control: CONTROL 1 the first
 *    sprite's share 8 32nds more (one 32nd moves a 5-bit channel by less than a level), which blend.py must see.
 */

#include <game2d.h>

#include "glow.h"
#include "ground.h"

#ifndef FIELD
#define FIELD		0
#endif

#ifndef FOUR
#define FOUR		0
#endif

#ifndef CONTROL
#define CONTROL		0
#endif

// blend.py names the same numbers. The map covers the screen's left half; the right half is the back screen's.
#define BACK		COLOR_RGB(4, 24, 8)
#define SHARE_MAP	((CONTROL == 1) ? 20 : 12)
#define SHARE_BACK	20
#define LEFT_X		40
#define RIGHT_X		240
#define BLEND_Y		40
#define WHOLE_Y		140

static const SpriteAsset _glow_asset = SPRITE_ASSET(glow, GLOW);
static const TileMapAsset _ground_asset = TILE_MAP_ASSET(ground, GROUND);

void
main(void)
{
	initGame();
	if (FIELD) {
		setFrameSync(FRAME_SYNC_FIELD);
	}
	clearBackground(BACK);

	const Sprite glow_sprite = loadSprite(&_glow_asset);
	TileMap maps[GAME_TILE_MAPS_MAX];
	const int count = FOUR ? GAME_TILE_MAPS_MAX : 1;

	for (int i = 0; i < count; i++) {
		maps[i] = loadTileMap(&_ground_asset);
	}

	for (;;) {
		for (int i = 0; i < count; i++) {
			drawTileMap(maps[i], 0, 0);
		}
		drawSpriteBlend(glow_sprite, 0, LEFT_X, BLEND_Y, SHARE_MAP, FLIP_NONE);
		drawSpriteBlend(glow_sprite, 0, RIGHT_X, BLEND_Y, SHARE_BACK, FLIP_NONE);
		drawSpriteFrame(glow_sprite, 0, LEFT_X, WHOLE_Y, FLIP_NONE);
		drawSpriteFrame(glow_sprite, 0, RIGHT_X, WHOLE_Y, FLIP_NONE);
		endFrame();
	}
}
