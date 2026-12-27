/**
 *    Name:         game.c
 *    Description:  Two of libgame2d's tile maps over one tile set (#1074): layer.c's scene through loadTileMap, with two
 *                  assets that name the same tiles. planes_shared.py checks the cycle patterns, the tiles in VRAM once
 *                  and the frame. The maps are unloaded and loaded again first, as a game's next level is. With
 *                  PLANES_GAME_APART the second map's tiles are at another address, so each map has a set of its own, and
 *                  the load must stop on an assert.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <game2d.h>

#include "scene.h"

#ifndef PLANES_GAME_APART
#define PLANES_GAME_APART	0
#endif

// The page is 32 x 32 tiles of 16x16 dots (Table 4.4, p. 64), and the map fills it.
#define MAP_TILES		32
#define TILE_SIDE		16
// A tile is four cells of 8x8 dots, a byte a dot, top left, top right, bottom left, bottom right (Figure 4.7, p. 59).
#define TILE_CELLS		4
#define CELL_DOTS		8
#define TILE_BYTES		(TILE_CELLS * CELL_DOTS * CELL_DOTS)
// satasset's pattern name counts characters of 20H bytes (Table 4.2, p. 53).
#define TILE_CHARS		(TILE_BYTES / 0x20)
#define COLOURS			256

static uint8_t _tiles[SCENE_TILES * TILE_BYTES] __aligned(4);
static uint32_t _maps[2][MAP_TILES * MAP_TILES];
static uint16_t _palette[COLOURS];

#define MAP_ASSET(tiles_first, map_, count)                                                                  \
	{ .tiles = &_tiles[(tiles_first) * TILE_BYTES], .map = (map_), .palettes = _palette, .tileCount = (count),   \
	  .tileSize = TILE_BYTES, .mapWidth = MAP_TILES, .mapHeight = MAP_TILES, .tileSide = TILE_SIDE,              \
	  .paletteCount = 1, .bpp = 8 }

static const TileMapAsset _over_asset = MAP_ASSET(0, _maps[0], SCENE_TILES);
static const TileMapAsset _under_asset = MAP_ASSET(PLANES_GAME_APART, _maps[1], SCENE_TILES - PLANES_GAME_APART);

static void
_tiles_make(void)
{
	uint8_t *dot = &_tiles[TILE_BYTES];

	// Tile 0 is the transparent code, as the program's memory starts.
	for (uint32_t t = 1; t < SCENE_TILES; t++) {
		for (uint32_t c = 0; c < TILE_CELLS; c++) {
			const uint32_t left = (c & 1) * CELL_DOTS;
			const uint32_t top = (c >> 1) * CELL_DOTS;

			for (uint32_t d = 0; d < CELL_DOTS * CELL_DOTS; d++) {
				const uint32_t x = left + (d % CELL_DOTS);
				const uint32_t y = top + (d / CELL_DOTS);

				*dot++ = (uint8_t)(1 + (t * SCENE_CODE_T + x * SCENE_CODE_X + y * SCENE_CODE_Y) % SCENE_CODES);
			}
		}
	}
}

static void
_maps_make(void)
{
	for (uint32_t i = 0; i < MAP_TILES * MAP_TILES; i++) {
		const uint32_t x = i % MAP_TILES;
		const uint32_t y = i / MAP_TILES;
		const uint32_t over = 1 + (x * SCENE_NBG0_X + y * SCENE_NBG0_Y + SCENE_NBG0_FIRST) % (SCENE_TILES - 1);
		const uint32_t under = 1 + (x * SCENE_NBG1_X + y * SCENE_NBG1_Y + SCENE_NBG1_FIRST) % (SCENE_TILES - PLANES_GAME_APART - 1);

		_maps[0][i] = (((x + y) & 1) != 0) ? 0 : (over * TILE_CHARS);
		_maps[1][i] = under * TILE_CHARS;
	}
}

void
main(void)
{
	TileMap over;
	TileMap under;

	for (uint32_t c = 0; c < COLOURS; c++) {
		_palette[c] = RGB1555(1, c % 32, (c * SCENE_GREEN_NUM / SCENE_GREEN_DEN) % 32, 31 - (c / SCENE_BLUE_DEN)).raw;
	}
	_tiles_make();
	_maps_make();
	initGame();
	(void)loadTileMap(&_over_asset);
	(void)loadTileMap(&_under_asset);
	unloadTileMaps();
	// In the scene's order: the first is NBG0, and it goes over the other.
	over = loadTileMap(&_over_asset);
	under = loadTileMap(&_under_asset);
	setTileMapFront(over, true);
	while (true) {
		drawTileMap(over, 0, 0);
		drawTileMap(under, 0, 0);
		endFrame();
	}
}
