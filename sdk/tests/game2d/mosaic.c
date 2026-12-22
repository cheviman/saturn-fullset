/**
 *    Name:         mosaic.c
 *    Description:  setTileMapMosaic (#717): a tile map whose every dot differs from its neighbours, at scroll (0, 0),
 *                  in blocks of SIZE x SIZE dots. mosaic.py reads the frame: every dot must be its block's top-left
 *                  dot of the map (ST-058-R2 p. 117). The control: SIZE 3, which mosaic.py reads as 4 and must fail.
 *                  SHOWN 0 or 1 loads the map twice and shrinks a mosaic over both, 16 to SIZE a step a frame, by
 *                  calls on the first alone (#859), then draws only the one SHOWN says: both must end in SIZE.
 *    Version:      0.2.0
 *    Created:      12-12-2026
 *    Modified:     21-12-2026 (0.2.0: SHOWN, #859);
 *                  12-12-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>

#include "mosaic_map.h"

#ifndef SIZE
#define SIZE		4
#endif

// The mosaic the two maps shrink from (SHOWN).
#define SIZE_FIRST	16

static const TileMapAsset _map_asset = TILE_MAP_ASSET(mosaic_map, MOSAIC_MAP);

void
main(void)
{
	initGame();

	const TileMap map = loadTileMap(&_map_asset);

#ifdef SHOWN
	const TileMap second = loadTileMap(&_map_asset);

	setTileMapMosaic(map, SIZE_FIRST);
	setTileMapMosaic(second, SIZE_FIRST);
	for (int size = SIZE_FIRST; size >= SIZE; size--) {
		setTileMapMosaic(map, size);
		drawTileMap(map, 0, 0);
		drawTileMap(second, 0, 0);
		endFrame();
	}
	for (;;) {
		drawTileMap((SHOWN == 0) ? map : second, 0, 0);
		endFrame();
	}
#endif

	setTileMapMosaic(map, SIZE);
	for (;;) {
		drawTileMap(map, 0, 0);
		endFrame();
	}
}
