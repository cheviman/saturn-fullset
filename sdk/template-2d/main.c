/**
 *    Name:         main.c
 *    Description:  A 2D game to start from (janus new --2d, #20): a sprite from a PNG, moved with the pad, on libgame2d.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>

// What the build makes of player.png (saturn_add_asset, in CMakeLists.txt): its dots, its colours and its sizes.
#include "player.h"

#define SKY_TOP		COLOR_RGB(2, 3, 12)
#define SKY_BOTTOM	COLOR_RGB(12, 6, 16)

// Dots a frame, and frames each picture of the wings stays.
#define SPEED		2
#define FLAP_TICKS	4

static const SpriteAsset player_asset = SPRITE_ASSET(player, PLAYER);

int
main(void)
{
	initGame();
	clearBackgroundGradient(SKY_TOP, SKY_BOTTOM);

	const Sprite moth = loadSprite(&player_asset);
	Animation flap = {
		.first = 0,
		.count = (unsigned short)moth.frames,
		.ticks = FLAP_TICKS,
		.loop = true
	};
	int x = (GAME_WIDTH - moth.width) / 2;
	int y = (GAME_HEIGHT - moth.height) / 2;
	Flip flip = FLIP_NONE;

	for (;;) {
		// Update: the pad moves it, inside the screen.
		if (isButtonDown(BUTTON_LEFT) && x > 0) {
			x -= SPEED;
			flip = FLIP_HORIZONTAL;
		}
		if (isButtonDown(BUTTON_RIGHT) && x < GAME_WIDTH - moth.width) {
			x += SPEED;
			flip = FLIP_NONE;
		}
		if (isButtonDown(BUTTON_UP) && y > 0) {
			y -= SPEED;
		}
		if (isButtonDown(BUTTON_DOWN) && y < GAME_HEIGHT - moth.height) {
			y += SPEED;
		}
		// It flaps while it moves.
		if (isButtonDown(BUTTON_LEFT | BUTTON_RIGHT | BUTTON_UP | BUTTON_DOWN)) {
			updateAnimation(&flap);
		} else {
			resetAnimation(&flap);
		}

		// Draw.
		drawAnimation(moth, &flap, x, y, flip);
		drawText("Move it with the pad", 8, 8, COLOR_WHITE);
		endFrame();
	}
}
