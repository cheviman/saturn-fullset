/**
 *    Name:         mosaic.c
 *    Description:  setTileMapMosaic (#717): a tile map whose every dot differs from its neighbours, at scroll (0, 0),
 *                  in blocks of SIZE x SIZE dots. mosaic.py reads the frame: every dot must be its block's top-left
 *                  dot of the map (ST-058-R2 p. 117). The control: SIZE 3, which mosaic.py reads as 4 and must fail.
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>

#include "mosaic_map.h"

#ifndef SIZE
#define SIZE		4
#endif

static const TileMapAsset _map_asset = TILE_MAP_ASSET(mosaic_map, MOSAIC_MAP);

void
main(void)
{
	initGame();

	const TileMap map = loadTileMap(&_map_asset);

	setTileMapMosaic(map, SIZE);
	for (;;) {
		drawTileMap(map, 0, 0);
		endFrame();
	}
}
