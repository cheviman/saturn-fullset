/**
 *    Name:         rotated.c
 *    Description:  drawSpriteRotated (#719): the Cheviman Ports logo (logo.png, 144 x 96) drawn in five cases, turned
 *                  and scaled about its centre, the last one off the screen. rotated.py reads the four distorted
 *                  sprites' corners from VDP1 VRAM against the manual's geometry worked out apart, and the frame of
 *                  the first one (no turn, its own size) against logo.png dot by dot.
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The control: ANGLE_SHIFT 1024 turns every case 1024 steps more (5.6 degrees), which rotated.py must see in the
 *    corners.
 */

#include <game2d.h>

#include "logo.h"

#ifndef ANGLE_SHIFT
#define ANGLE_SHIFT	0
#endif

// rotated.py names the same cases, in the same order.
typedef struct turn_case {
	int x;
	int y;
	int angle;
	int scale;
	Flip flip;
} turn_case_t;

static const turn_case_t _cases[] = {
	// Its own size, no turn: the frame shows logo.png as it is.
	{ 80, 60, 0, GAME_SCALE_ONE, FLIP_NONE },
	// An eighth of a turn, half size.
	{ 240, 60, GAME_TURN / 8, GAME_SCALE_ONE / 2, FLIP_NONE },
	// A quarter turn and three steps of the sine table (64 angle steps each), three quarters, turned over across.
	{ 80, 170, (GAME_TURN / 4) + (3 * 64), (3 * GAME_SCALE_ONE) / 4, FLIP_HORIZONTAL },
	// A negative angle, taken modulo a turn, and larger than its size.
	{ 240, 170, -(GAME_TURN / 16), (5 * GAME_SCALE_ONE) / 4, FLIP_NONE },
	// Off the screen: no command.
	{ 900, 100, GAME_TURN / 8, GAME_SCALE_ONE, FLIP_NONE }
};

#define CASES_COUNT	(sizeof(_cases) / sizeof(_cases[0]))

static const SpriteAsset _logo_asset = SPRITE_ASSET_RGB(logo, LOGO);

void
main(void)
{
	initGame();

	const Sprite logo_sprite = loadSprite(&_logo_asset);

	for (;;) {
		for (unsigned int i = 0; i < CASES_COUNT; i++) {
			const turn_case_t *c = &_cases[i];

			drawSpriteRotated(logo_sprite, 0, c->x, c->y, c->angle + ANGLE_SHIFT, c->scale, c->flip);
		}
		endFrame();
	}
}
