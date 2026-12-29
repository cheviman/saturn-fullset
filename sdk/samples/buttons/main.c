/**
 *    Name:         main.c
 *    Description:  The buttons sample (#1191): a page of controls. The pad, with each button that is held lit on it, and
 *                  under it every picture of the set: in the outline style, and in white while what it shows is held, on
 *                  any pad, wheel or mouse of the two ports, or, for a controller, while it is plugged in.
 *    Version:      0.2.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026 (0.2.0: the picture of each controller that is plugged in, #1216)
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>
#include <input.h>

#include "button_art.h"
#include "button_art_fill.h"
#include "button_art_outline.h"
#include "button_art_pad.h"
#include "button_art_pad_keys.h"
#include "button_art_pad_shoulders.h"

// Where everything goes; make_expected.py has the same places: change one, change the other.
#define PAD_X 20
#define PAD_Y 1
#define PICTURES_X 16
#define PICTURES_Y 188
#define PICTURES_ACROSS 17
#define PICTURES_STEP 17
#define BACK_COLOR COLOR_RGB(4, 5, 10)

static const SpriteAsset _fill_asset = SPRITE_ASSET(button_art_fill, BUTTON_ART_FILL);
static const SpriteAsset _outline_asset = SPRITE_ASSET(button_art_outline, BUTTON_ART_OUTLINE);
static const SpriteAsset _pad_asset = SPRITE_ASSET(button_art_pad, BUTTON_ART_PAD);
static const SpriteAsset _keys_asset = SPRITE_ASSET(button_art_pad_keys, BUTTON_ART_PAD_KEYS);
static const SpriteAsset _shoulders_asset = SPRITE_ASSET(button_art_pad_shoulders, BUTTON_ART_PAD_SHOULDERS);

static Sprite _fill;
static Sprite _outline;
static Sprite _pad;
static Sprite _keys;
static Sprite _shoulders;

// What is held on any device. endFrame reads them once a frame.
static uint32_t
_held_get(void)
{
	uint32_t held = 0;

	for (uint8_t i = 0; i < input_count(); i++) {
		held |= input_get(i)->held;
	}
	return held;
}

// Whether a picture is that of something plugged in.
static bool
_plugged(button_art_t picture)
{
	for (uint8_t i = 0; i < input_count(); i++) {
		if (button_art_device_get(input_get(i)) == picture) {
			return true;
		}
	}
	return false;
}

// The pad, and over it the lit piece of each button that is held.
static void
_pad_draw(uint32_t held)
{
	drawSprite(_pad, PAD_X, PAD_Y);
	for (int i = 0; i < BUTTON_ART_BUTTONS; i++) {
		const button_art_piece_t * const piece = &button_art_pieces[i];

		if ((held & button_art_inputs[i]) != 0) {
			drawSpriteFrame((piece->shoulder != 0) ? _shoulders : _keys, piece->frame, PAD_X + piece->x,
			    PAD_Y + piece->y, FLIP_NONE);
		}
	}
}

// Every picture of the set, in white the ones that show what is held or plugged in.
static void
_pictures_draw(uint32_t held)
{
	for (int i = 0; i < BUTTON_ART_COUNT; i++) {
		const bool lit = ((held & button_art_inputs[i]) != 0) || _plugged((button_art_t)i);

		drawSpriteFrame(lit ? _fill : _outline, i,
		    PICTURES_X + ((i % PICTURES_ACROSS) * PICTURES_STEP), PICTURES_Y + ((i / PICTURES_ACROSS) * PICTURES_STEP),
		    FLIP_NONE);
	}
}

void
main(void)
{
	initGame();

	_fill = loadSprite(&_fill_asset);
	_outline = loadSprite(&_outline_asset);
	_pad = loadSprite(&_pad_asset);
	_keys = loadSprite(&_keys_asset);
	_shoulders = loadSprite(&_shoulders_asset);

	while (true) {
		const uint32_t held = _held_get();

		clearBackground(BACK_COLOR);
		_pad_draw(held);
		_pictures_draw(held);
		endFrame();
	}
}
