/**
 *    Name:         main.c
 *    Description:  The primitives sample (#46): everything libgame2d draws, on one screen, a sound and a button.
 *                  sdk/tests/game2d/primitives.py reads drawScene's calls from this file, works out every dot they
 *                  must draw, and checks the frame against them.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>
#include <text.h>

#include "beep.h"
#include "letters.h"
#include "sheet4.h"
#include "sheet8.h"
#include "sheet16.h"

// What the checks' control discs change (sdk/tests/game2d/CMakeLists.txt), each in a disc of its own. The check
// takes the values here, so it must fail on them.
#ifndef RECTANGLE_X
#define RECTANGLE_X 8
#endif
#ifndef LINE_END_X
#define LINE_END_X 152
#endif
#ifndef CIRCLE_RADIUS
#define CIRCLE_RADIUS 16
#endif
#ifndef TEXT_COLOR
#define TEXT_COLOR COLOR_YELLOW
#endif
#ifndef SPRITE_FRAME
#define SPRITE_FRAME 1
#endif
#ifndef CAMERA_X
#define CAMERA_X 1000
#endif
#ifndef CAMERA_Y
#define CAMERA_Y 500
#endif

static const SpriteAsset _sheet4_asset = SPRITE_ASSET(sheet4, SHEET4);
static const SpriteAsset _sheet8_asset = SPRITE_ASSET(sheet8, SHEET8);
static const SpriteAsset _sheet16_asset = SPRITE_ASSET_RGB(sheet16, SHEET16);
static const SoundAsset _beep_asset = SOUND_ASSET(beep, BEEP);
static const text_font_t _letters_font = TEXT_FONT(letters, LETTERS, letters_widths);

// The dots between two letters of the sample's own font.
#define LETTERS_SPACING 1

static Sprite _ship4;
static Sprite _ship8;
static Sprite _ship16;
static Sound _beep;
static Font _letters;

// One statement a line, and only draw calls and the button's if: what primitives.py reads.
static void
drawScene(void)
{
	clearBackground(COLOR_RGB(3, 5, 10));

	// Rectangles: one over another, a black one, one of one dot, and two that the screen cuts.
	drawText("RECTANGLES", 8, 4, COLOR_WHITE);
	drawRectangle(RECTANGLE_X, 16, 48, 24, COLOR_RED);
	drawRectangle(40, 28, 32, 20, COLOR_GREEN);
	drawRectangle(80, 16, 16, 16, COLOR_BLACK);
	drawRectangle(84, 40, 1, 1, COLOR_WHITE);
	drawRectangle(-10, 52, 14, 6, COLOR_ORANGE);
	drawRectangle(310, -5000, 200, 5004, COLOR_ORANGE);

	// Lines: level, upright, both diagonals, a dot, three on other slopes, one that the screen cuts and one that
	// is off it.
	drawText("LINES", 112, 4, COLOR_WHITE);
	drawLine(112, 16, LINE_END_X, 16, COLOR_WHITE);
	drawLine(112, 20, 112, 48, COLOR_WHITE);
	drawLine(118, 20, 146, 48, COLOR_CYAN);
	drawLine(146, 22, 120, 48, COLOR_MAGENTA);
	drawLine(150, 20, 150, 20, COLOR_YELLOW);
	drawLine(158, 20, 198, 33, COLOR_YELLOW);
	drawLine(198, 36, 158, 50, COLOR_GREEN);
	drawLine(204, 16, 211, 50, COLOR_RED);
	drawLine(290, -20, 330, 20, COLOR_CYAN);
	drawLine(-500, 10, -1, 400, COLOR_WHITE);

	// Circles: from one dot up, one over another, and one that the screen cuts.
	drawText("CIRCLES", 8, 64, COLOR_WHITE);
	drawCircle(10, 78, 0, COLOR_WHITE);
	drawCircle(16, 78, 1, COLOR_WHITE);
	drawCircle(24, 78, 2, COLOR_WHITE);
	drawCircle(34, 78, 3, COLOR_WHITE);
	drawCircle(46, 80, 5, COLOR_CYAN);
	drawCircle(64, 82, 8, COLOR_MAGENTA);
	drawCircle(96, 90, CIRCLE_RADIUS, COLOR_BLUE);
	drawCircle(104, 94, 6, COLOR_YELLOW);
	drawCircle(318, 222, 30, COLOR_RED);

	// Text: colours, a second line, and a character the font doesn't have.
	drawText("TEXT", 128, 64, COLOR_WHITE);
	drawText("Hello, Saturn!\n0123456789", 128, 76, TEXT_COLOR);
	drawText("[café]", 128, 96, COLOR_RGB(10, 31, 20));
	drawText("cut by the edge", 260, 108, COLOR_ORANGE);
	drawTextFont(_letters, "Ma\u00f1ana: 100%", 128, 106);

	// Sprites: 16, 256 and 32768 colours, the sheet's frames, the flips, and one at twice its size.
	drawText("SPRITES", 8, 116, COLOR_WHITE);
	drawSprite(_ship4, 8, 128);
	drawSprite(_ship8, 28, 128);
	drawSprite(_ship16, 48, 128);
	drawSpriteFrame(_ship4, SPRITE_FRAME, 72, 128, FLIP_NONE);
	drawSpriteFrame(_ship8, 2, 92, 128, FLIP_NONE);
	drawSpriteFrame(_ship4, 1, 112, 128, FLIP_HORIZONTAL);
	drawSpriteFrame(_ship8, 1, 132, 128, FLIP_VERTICAL);
	drawSpriteFrame(_ship16, 1, 152, 128, FLIP_BOTH);
	drawSpriteScaled(_ship4, 1, 176, 124, 32, 20, FLIP_NONE);
	drawSpriteScaled(_ship16, 2, 216, 124, 32, 20, FLIP_HORIZONTAL);
	drawSprite(_ship4, -6, 142);

	// The camera: places in the world, and something in it that isn't seen.
	drawText("CAMERA", 8, 160, COLOR_WHITE);
	beginCamera((Camera){ CAMERA_X, CAMERA_Y });
	drawRectangle(1008, 672, 40, 12, COLOR_GRAY);
	drawLine(1008, 690, 1047, 690, COLOR_WHITE);
	drawCircle(1064, 680, 9, COLOR_GREEN);
	drawSprite(_ship4, 1084, 675);
	drawText("seen", 1108, 676, COLOR_CYAN);
	drawRectangle(0, 0, 100, 100, COLOR_RED);
	drawText("not seen", 4000, 676, COLOR_RED);
	endCamera();

	// A button: the circle is green while A is down, and it plays the sound.
	drawText("A: SOUND", 8, 200, COLOR_WHITE);
	if (isButtonDown(BUTTON_A)) {
		drawCircle(88, 203, 6, COLOR_GREEN);
	} else {
		drawCircle(88, 203, 6, COLOR_GRAY);
	}
}

void
main(void)
{
	initGame();

	_ship4 = loadSprite(&_sheet4_asset);
	_ship8 = loadSprite(&_sheet8_asset);
	_ship16 = loadSprite(&_sheet16_asset);
	_beep = loadSound(&_beep_asset);
	_letters = loadFont(&_letters_font, letters_palette, LETTERS_SPACING);

	while (true) {
		if (isButtonPressed(BUTTON_A)) {
			playSound(_beep);
		}

		drawScene();
		endFrame();
	}
}
