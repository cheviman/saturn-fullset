/**
 *    Name:         meter.c
 *    Description:  libmeter beside libgame2d (#406): the meter's text on dbgio takes dbgio's colours, colour RAM's
 *                  entries 2032 to 2047, the last of the fourth 256-colour sprite palette's, and NBG3, the fourth tile
 *                  map's plane. Each SCENARIO is one order of the meter and the fourth palette or map, which must stop
 *                  on the assert that names it, or the meter shown beside three of each, which must run with neither
 *                  one's colours changed. meter.py reads the screen, colour RAM and the frame.
 *    Version:      0.1.0
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>
#include <perf_meter.h>

#include "plane.h"

// The scenarios, with CMakeLists.txt's numbers.
#define SCENARIO_METER_SPRITES	1
#define SCENARIO_SPRITES_METER	2
#define SCENARIO_MAPS_METER	3
#define SCENARIO_METER_MAPS	4
#define SCENARIO_SHOWN		5

#ifndef SCENARIO
#error "meter.c: SCENARIO is the build's (CMakeLists.txt)"
#endif

// The sprites and the maps each scenario loads: one past what the meter leaves, or as many as it leaves.
#if (SCENARIO == SCENARIO_METER_SPRITES) || (SCENARIO == SCENARIO_SPRITES_METER)
#define SPRITES			GAME_SPRITE_PALETTES_MAX
#define MAPS			0
#elif (SCENARIO == SCENARIO_MAPS_METER) || (SCENARIO == SCENARIO_METER_MAPS)
#define SPRITES			0
#define MAPS			GAME_TILE_MAPS_MAX
#else
#define SPRITES			(GAME_SPRITE_PALETTES_MAX - 1)
#define MAPS			(GAME_TILE_MAPS_MAX - 1)
#endif

// A sprite of 256 colours a palette: a square every dot of one code, a byte a dot (satasset's sprite8).
#define SQUARE_SIDE		16
#define SQUARE_SIZE		(SQUARE_SIDE * SQUARE_SIDE)
#define SQUARE_CODE		200
#define SPRITE_BPP		8
// Where square k is drawn: under the meter's rows, which start at the screen's top (config.row 0).
#define SQUARE_X		32
#define SQUARE_STEP		48
#define SQUARE_Y		176

// Entry i of palette k, as meter.py works it out: no two of the three palettes' entries alike.
#define PALETTE_WORD(k, i)	COLOR_RGB(((i) + (8 * (k))) & 31, ((i) >> 3) & 31, (k) * 8)

static const TileMapAsset _plane_asset = TILE_MAP_ASSET(plane, PLANE);
static uint16_t _palettes[GAME_SPRITE_PALETTES_MAX][GAME_SPRITE_PALETTE_SIZE];
static uint8_t _square[SQUARE_SIZE];
static Sprite _sprites[GAME_SPRITE_PALETTES_MAX];

static void
_sprites_load(void)
{
	for (int k = 0; k < SPRITES; k++) {
		const SpriteAsset asset = {
			.data = _square,
			.palette = _palettes[k],
			.frameSize = SQUARE_SIZE,
			.frameWidth = SQUARE_SIDE,
			.frameHeight = SQUARE_SIDE,
			.frames = 1,
			.bpp = SPRITE_BPP
		};

		_sprites[k] = loadSprite(&asset);
	}
}

static void
_maps_load(void)
{
	for (int i = 0; i < MAPS; i++) {
		(void)loadTileMap(&_plane_asset);
	}
}

static void
_meter_start(void)
{
	const perf_meter_config_t config = {
		.buttons = 0,
		.shown = true,
		.output = PERF_METER_OUTPUT_DBGIO,
		.row = 0
	};

	perf_meter_init(&config);
}

void
main(void)
{
	for (int k = 0; k < GAME_SPRITE_PALETTES_MAX; k++) {
		for (int i = 0; i < GAME_SPRITE_PALETTE_SIZE; i++) {
			_palettes[k][i] = PALETTE_WORD(k, i);
		}
	}
	for (int i = 0; i < SQUARE_SIZE; i++) {
		_square[i] = SQUARE_CODE;
	}
	(void)&_plane_asset;

	initGame();
#if (SCENARIO == SCENARIO_SPRITES_METER) || (SCENARIO == SCENARIO_MAPS_METER)
	_sprites_load();
	_maps_load();
	_meter_start();
#else
	_meter_start();
	_sprites_load();
	_maps_load();
#endif

	// The maps aren't drawn: the frame is the black background, the squares and the meter's text.
	while (true) {
		clearBackground(COLOR_BLACK);
		for (int k = 0; k < SPRITES; k++) {
			drawSprite(_sprites[k], SQUARE_X + (k * SQUARE_STEP), SQUARE_Y);
		}
		perf_meter_update();
		endFrame();
	}
}
