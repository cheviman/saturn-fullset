/**
 *    Name:         limits.c
 *    Description:  libgame2d's limits (#46): with LIMIT_PAST the program goes one past LIMIT, and the library's
 *                  assert must stop it; without, it stays at the limit and must run on, with a green screen.
 *                  limits.py reads the screen and the assert's message.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>

#include <sprite_vram.h>

#include "beep.h"
#include "sheet8.h"

// The limits, with CMakeLists.txt's numbers.
#define LIMIT_COMMANDS		1
#define LIMIT_TEXT_COLORS	2
#define LIMIT_SPRITE_PALETTES	3
#define LIMIT_SPRITE_VRAM	4
#define LIMIT_SOUNDS		5
#define LIMIT_SOUND_RAM		6
#define LIMIT_RADIUS		7
#define LIMIT_LINE		8
#define LIMIT_COLOR		9
#define LIMIT_CAMERA_LEFT_ON	10
#define LIMIT_FRAME		11

// 64 KB of nothing, the sprites and the sounds that fill a memory.
#define BLOCK_SIZE		0x10000
#define BLOCK_WIDTH		256
#define BLOCK_HEIGHT		128

// The largest vertex the VDP1 takes (game2d.h's drawLine).
#define VERTEX_MAX		1023

static const SpriteAsset _sheet = SPRITE_ASSET(sheet8, SHEET8);
static const SoundAsset _beep_asset = SOUND_ASSET(beep, BEEP);

#if LIMIT == LIMIT_SPRITE_VRAM
static const uint32_t _block[BLOCK_SIZE / sizeof(uint32_t)] = { COLOR_WHITE };

static const SpriteAsset _block_sprite = {
	.data = _block,
	.palette = 0,
	.frameSize = BLOCK_SIZE,
	.frameWidth = BLOCK_WIDTH,
	.frameHeight = BLOCK_HEIGHT,
	.frames = 1,
	.bpp = 16
};
#elif LIMIT == LIMIT_SOUND_RAM
static const uint8_t _block[BLOCK_SIZE] = { 1 };

static const SoundAsset _block_sound = {
	.data = _block,
	.samples = BLOCK_SIZE,
	.fns = BEEP_FNS,
	.octave = BEEP_OCT,
	.bits = 8
};
#endif

#if LIMIT == LIMIT_SOUNDS
static Sound _sounds[GAME_SOUND_SLOTS + 1];
#endif

// What is done once, before the first frame.
static void
_load(void)
{
#if LIMIT == LIMIT_SPRITE_PALETTES
	for (int i = 0; i < GAME_SPRITE_PALETTES_MAX + LIMIT_PAST; i++) {
		(void)loadSprite(&_sheet);
	}
#elif LIMIT == LIMIT_SPRITE_VRAM
	// 442,336 bytes less the font's 3,040: six blocks, and not a seventh.
	for (int i = 0; i < 6 + LIMIT_PAST; i++) {
		(void)loadSprite(&_block_sprite);
	}
#elif LIMIT == LIMIT_SOUNDS
	for (int i = 0; i < GAME_SOUND_SLOTS + LIMIT_PAST; i++) {
		_sounds[i] = loadSound(&_beep_asset);
	}
	for (int i = 0; i < GAME_SOUND_SLOTS + LIMIT_PAST; i++) {
		playSoundEx(_sounds[i], 0, 0, true);
	}
	// Played again, a sound starts over on its slot and takes no other.
	playSound(_sounds[0]);
#elif LIMIT == LIMIT_SOUND_RAM
	// 512 KB less the driver: seven blocks, and not an eighth.
	for (int i = 0; i < 7 + LIMIT_PAST; i++) {
		(void)loadSound(&_block_sound);
	}
#endif
}

// What is done every frame.
static void
_draw(void)
{
#if LIMIT == LIMIT_COMMANDS
	for (int i = 0; i < GAME_COMMANDS_MAX + LIMIT_PAST; i++) {
		drawRectangle(i % GAME_WIDTH, i / GAME_WIDTH, 1, 1, COLOR_GREEN);
	}
#elif LIMIT == LIMIT_TEXT_COLORS
	// The next frame's colours are others, so every table is taken again.
	const int first = (int)(getFrameCount() % 2) * GAME_TEXT_COLORS_MAX;

	for (int i = 0; i < GAME_TEXT_COLORS_MAX + LIMIT_PAST; i++) {
		drawText(" ", 0, 0, COLOR_RGB(first + i, 0, 1));
	}
	// One of the frame's colours again takes no other table.
	drawText(" ", 0, 0, COLOR_RGB(first, 0, 1));
#elif LIMIT == LIMIT_RADIUS
	drawCircle(GAME_WIDTH / 2, GAME_HEIGHT / 2, GAME_RADIUS_MAX + LIMIT_PAST, COLOR_GREEN);
#elif LIMIT == LIMIT_LINE
	drawLine(0, 0, VERTEX_MAX + LIMIT_PAST, 0, COLOR_GREEN);
#elif LIMIT == LIMIT_COLOR
	drawRectangle(0, 0, 8, 8, LIMIT_PAST ? (COLOR_GREEN & ~COLOR_OPAQUE) : COLOR_GREEN);
#elif LIMIT == LIMIT_CAMERA_LEFT_ON
	beginCamera((Camera){ 0, 0 });
	if (!LIMIT_PAST) {
		endCamera();
	}
#elif LIMIT == LIMIT_FRAME
	static Sprite sprite;

	if (getFrameCount() == 0) {
		sprite = loadSprite(&_sheet);
	}
	drawSpriteFrame(sprite, sprite.frames - 1 + LIMIT_PAST, 0, 0, FLIP_NONE);
	if (!LIMIT_PAST) {
		// The frame's dots would be on the green that limits.py reads.
		drawRectangle(0, 0, sprite.width, sprite.height, COLOR_GREEN);
	}
#endif
}

void
main(void)
{
	(void)&_sheet;
	(void)&_beep_asset;

	initGame();
	_load();
	while (true) {
		clearBackground(COLOR_GREEN);
		_draw();
		endFrame();
	}
}
