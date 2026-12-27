/**
 *    Name:         main.c
 *    Description:  A 2D game to start from (janus new --2d, #20): a sprite from a PNG, moved with the pad, on libgame2d.
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     27-12-2026 (0.2.0: the saved game and the screens every game needs, #1095), 21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>
#include <notice.h>
#include <save.h>

// What the build makes of player.png (saturn_add_asset, in CMakeLists.txt): its dots, its colours and its sizes.
#include "player.h"

#define SKY_TOP		COLOR_RGB(2, 3, 12)
#define SKY_BOTTOM	COLOR_RGB(12, 6, 16)

// Dots a frame, and frames each picture of the wings stays.
#define SPEED		2
#define FLAP_TICKS	4

// The saved game: its file's name in the backup memory, up to 11 letters, and what it keeps.
#define SAVE_NAME	"MYGAME"

static save_work_t save_work;
static uint32_t progress;

static const SpriteAsset player_asset = SPRITE_ASSET(player, PLAYER);

int
main(void)
{
	initGame();

	// What every game looks at before it starts. A backup memory that isn't formatted or that fails is told to the player,
	// who presses A and plays all the same; with no saved game yet, or with one, nothing shows. save_write's status goes
	// through notice_save_ask too: that is how a full memory is told. A file that can't be read ends in
	// notice_stop(notice_text_get(NOTICE_DISC)), and a game that needs a RAM cartridge calls notice_cartridge_need first.
	save_init(&save_work);
	notice_save_ask(save_read(SAVE_DEVICE_INTERNAL, SAVE_NAME, &progress, sizeof(progress), NULL));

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
