/**
 *    Name:         limits.c
 *    Description:  libgame2d's limits (#46): with LIMIT_PAST the program goes one past LIMIT, and the library's
 *                  assert must stop it; without, it stays at the limit and must run on, with a green screen.
 *                  limits.py reads the screen and the assert's message.
 *    Version:      0.4.1
 *    Created:      30-11-2026
 *    Modified:     26-12-2026 (0.4.1: the maps that fill the banks have tiles of their own, #1074);
 *                  24-12-2026 (0.4.0: the characters of a font drawn from a cache, #1009; 02-12: #352, a sheet's
 *                  frames off 20H bytes)
 *    Author:       Sebastian Toyos
 */

#include <string.h>

#include <game2d.h>

#include <sprite_vram.h>

#include "beep.h"
#include "big.h"
#include "plane.h"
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
#define LIMIT_MAPS		12
#define LIMIT_FRONT_MAPS	13
#define LIMIT_MAP_TWICE		14
#define LIMIT_ACTION		15
#define LIMIT_MAP_VRAM		16
#define LIMIT_MAP_STALE		17
#define LIMIT_SHEET_ALIGN	18
#define LIMIT_FONT_CACHE	19

#if LIMIT == LIMIT_SHEET_ALIGN
#include "sheet4.h"
#elif LIMIT == LIMIT_FONT_CACHE
#include <text.h>

#include "letters.h"
#endif

// The maps that go over the sprites, and the ones whose tiles take a whole bank: VRAM-B1 has the names and the 16 KB
// that aren't the maps', so one goes in each of the other three.
#define MAPS_FRONT		2
#define MAPS_BANK		3
#define BANK_SIZE		0x20000
#define BANK_TILE_SIZE		32
#define BANK_MAP_SIDE		8

// 64 KB of nothing, the sprites and the sounds that fill a memory.
#define BLOCK_SIZE		0x10000
#define BLOCK_WIDTH		256
#define BLOCK_HEIGHT		128

// The largest vertex the VDP1 takes (game2d.h's drawLine).
#define VERTEX_MAX		1023

static const SpriteAsset _sheet = SPRITE_ASSET(sheet8, SHEET8);
static const SoundAsset _beep_asset = SOUND_ASSET(beep, BEEP);
static const TileMapAsset _plane_asset = TILE_MAP_ASSET(plane, PLANE);
static const TileMapAsset _big_asset = TILE_MAP_ASSET(big, BIG);

#if LIMIT == LIMIT_MAP_TWICE
static TileMap _map;
#elif LIMIT == LIMIT_MAP_STALE
// A map loaded before unloadTileMaps, and the one that takes its plane after.
static TileMap _old;
static TileMap _map;
#elif LIMIT == LIMIT_MAP_VRAM
// Each map's tiles start one after the last map's: two maps over the same array would have them once (#1074).
static uint8_t _bank_tiles[BANK_SIZE + (MAPS_BANK * BANK_TILE_SIZE)] __aligned(4);
static const uint32_t _bank_map[BANK_MAP_SIDE * BANK_MAP_SIDE];
static const uint16_t _bank_palette[16];

static TileMapAsset _bank_assets[MAPS_BANK + 1];

static const TileMapAsset _bank_asset = {
	.tiles = _bank_tiles,
	.map = _bank_map,
	.palettes = _bank_palette,
	.tileCount = BANK_SIZE / BANK_TILE_SIZE,
	.tileSize = BANK_TILE_SIZE,
	.mapWidth = BANK_MAP_SIDE,
	.mapHeight = BANK_MAP_SIDE,
	.tileSide = 8,
	.paletteCount = 1,
	.bpp = 4
};
#endif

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

#if LIMIT == LIMIT_SHEET_ALIGN
// satasset's sheet of 12x10 frames at 4 bits, 16x10 padded: 80 bytes of dots, padded to 20H (96 bytes). Past the
// limit it is the sheet as satasset wrote it before #352, each frame padded to 8 bytes only (80), so frame 1 starts
// on 50H: the draw list's assert must stop it.
#define SHEET_DOTS_SIZE		(SHEET4_FRAME_WIDTH * SHEET4_FRAME_HEIGHT * 4 / 8)
#define SHEET_OLD_ALIGN		8
#define SHEET_OLD_SIZE		((SHEET_DOTS_SIZE + SHEET_OLD_ALIGN - 1) / SHEET_OLD_ALIGN * SHEET_OLD_ALIGN)

static uint8_t _old_sheet[SHEET4_FRAMES * SHEET_OLD_SIZE] __aligned(4);
static SpriteAsset _align_sheet = SPRITE_ASSET(sheet4, SHEET4);
static Sprite _align_sprite;
#endif

#if LIMIT == LIMIT_SOUNDS
static Sound _sounds[GAME_SOUND_SLOTS + 1];
// isSoundPlaying's answers were the ones they must be.
static bool _stopped;
#endif

// What is done once, before the first frame.
static void
_load(void)
{
#if LIMIT == LIMIT_SPRITE_PALETTES
	Sprite sprite = loadSprite(&_sheet);

	for (int i = 1; i < GAME_SPRITE_PALETTES_MAX; i++) {
		// One unloaded leaves its palette to the next one.
		unloadSprite(sprite);
		sprite = loadSprite(&_sheet);
		(void)loadSprite(&_sheet);
	}
	for (int i = 0; i < LIMIT_PAST; i++) {
		(void)loadSprite(&_sheet);
	}
#elif LIMIT == LIMIT_SHEET_ALIGN
	if (LIMIT_PAST) {
		for (uint32_t i = 0; i < SHEET4_FRAMES; i++) {
			memcpy(&_old_sheet[i * SHEET_OLD_SIZE], &sheet4[i * SHEET4_FRAME_SIZE], SHEET_OLD_SIZE);
		}
		_align_sheet.data = _old_sheet;
		_align_sheet.frameSize = SHEET_OLD_SIZE;
	}
	_align_sprite = loadSprite(&_align_sheet);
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
	// Played again, a sound starts over on its slot and takes no other; stopped, it leaves its slot to another.
	playSound(_sounds[0]);
	stopSound(_sounds[1]);
	_sounds[0] = loadSound(&_beep_asset);
	playSoundEx(_sounds[0], 0, 0, true);
	_stopped = !isSoundPlaying(_sounds[1]) && isSoundPlaying(_sounds[2]) && isSoundPlaying(_sounds[0]);
#elif LIMIT == LIMIT_SOUND_RAM
	// 512 KB less the driver: seven blocks, and not an eighth; and unloaded, seven again.
	for (int i = 0; i < 7; i++) {
		(void)loadSound(&_block_sound);
	}
	unloadSounds();
	for (int i = 0; i < 7 + LIMIT_PAST; i++) {
		(void)loadSound(&_block_sound);
	}
#elif LIMIT == LIMIT_MAPS
	// Four maps of 256 colours have their reads, too.
	for (int i = 0; i < GAME_TILE_MAPS_MAX + LIMIT_PAST; i++) {
		(void)loadTileMap(&_big_asset);
	}
	// The maps that were loaded can be loaded again.
	unloadTileMaps();
	(void)loadTileMap(&_plane_asset);
#elif LIMIT == LIMIT_FRONT_MAPS
	for (int i = 0; i < MAPS_FRONT + LIMIT_PAST; i++) {
		setTileMapFront(loadTileMap(&_plane_asset), true);
	}
#elif LIMIT == LIMIT_MAP_TWICE
	_map = loadTileMap(&_plane_asset);
	setTileMapFront(_map, false);
#elif LIMIT == LIMIT_ACTION
	bindAction(0, 1, BUTTON_A);
#elif LIMIT == LIMIT_MAP_STALE
	// The same asset again, at the same index: only the unload tells the two handles apart (#385).
	_old = loadTileMap(&_plane_asset);
	unloadTileMaps();
	_map = loadTileMap(&_plane_asset);
#elif LIMIT == LIMIT_MAP_VRAM
	for (int i = 0; i < MAPS_BANK + LIMIT_PAST; i++) {
		_bank_assets[i] = _bank_asset;
		_bank_assets[i].tiles = &_bank_tiles[i * BANK_TILE_SIZE];
		(void)loadTileMap(&_bank_assets[i]);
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
#elif LIMIT == LIMIT_SOUNDS
	if (!_stopped) {
		drawRectangle(0, 0, 8, 8, COLOR_RED);
	}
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
#elif LIMIT == LIMIT_SHEET_ALIGN
	for (int i = 0; i < _align_sprite.frames; i++) {
		drawSpriteFrame(_align_sprite, i, i * _align_sprite.width, 0, FLIP_NONE);
	}
	// The frames' dots would be on the green that limits.py reads.
	drawRectangle(0, 0, _align_sprite.frames * _align_sprite.width, _align_sprite.height, COLOR_GREEN);
#elif LIMIT == LIMIT_MAP_TWICE
	for (int i = 0; i < 1 + LIMIT_PAST; i++) {
		drawTileMap(_map, 0, 0);
	}
	drawRectangle(0, 0, GAME_WIDTH, GAME_HEIGHT, COLOR_GREEN);
#elif LIMIT == LIMIT_MAP_STALE
	drawTileMap(LIMIT_PAST ? _old : _map, 0, 0);
	drawRectangle(0, 0, GAME_WIDTH, GAME_HEIGHT, COLOR_GREEN);
#elif LIMIT == LIMIT_FONT_CACHE
	static const text_font_t letters_font = TEXT_FONT(letters, LETTERS, letters_widths);
	static const char *const words[] = { "Mana", "1002", "3" };
	static Font font;

	if (getFrameCount() == 0) {
		// Its glyphs are freed and taken again: what a scene that changes does.
		unloadFont(loadFontCache(&letters_font, letters_palette, 0, LETTERS_CACHE_GLYPHS));
		font = loadFontCache(&letters_font, letters_palette, 0, LETTERS_CACHE_GLYPHS);
	}
	// Three different characters and one more are the cache's four. The word changes every frame, so each frame's
	// need the room of the ones before; what is off the screen takes none.
	const int word = getFrameCount() % 2;

	drawTextFont(font, words[word], 0, 0);
	drawTextFont(font, words[2], 0, 16);
	drawTextFont(font, words[1 - word], 0, LIMIT_PAST ? 32 : GAME_HEIGHT);
	if (!LIMIT_PAST) {
		// The letters' dots would be on the green that limits.py reads.
		drawRectangle(0, 0, GAME_WIDTH, 32, COLOR_GREEN);
	}
#elif LIMIT == LIMIT_ACTION
	if (isActionDown(LIMIT_PAST)) {
		drawRectangle(0, 0, 8, 8, COLOR_RED);
	}
#endif
}

void
main(void)
{
	(void)&_sheet;
	(void)&_beep_asset;
	(void)&_plane_asset;
	(void)&_big_asset;

	initGame();
	_load();
	while (true) {
		clearBackground(COLOR_GREEN);
		_draw();
		endFrame();
	}
}
