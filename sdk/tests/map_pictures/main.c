/**
 *    Name:         main.c
 *    Description:  Two pictures drawn apart as two of libgame2d's tile maps over one tile set (#1077): hills.png behind and
 *                  trees.png in front, scrolled, both from one saturn_add_asset with MAPS. map_pictures.py checks the frame
 *                  and that each tile is in VRAM once. With MAP_PICTURES_APART the second picture is an asset of its own:
 *                  the same frame, and the tiles both have twice in VRAM, which the check must see.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>

#include "hills.h"
#if MAP_PICTURES_APART
#include "trees.h"
#endif

// map_pictures.py's: change one, change the other.
#define TREES_X 76

static const TileMapAsset hills_asset = TILE_MAP_ASSET(hills, HILLS);
#if MAP_PICTURES_APART
static const TileMapAsset trees_asset = TILE_MAP_ASSET(trees, TREES);
#else
static const TileMapAsset trees_asset = TILE_MAP_ASSET_NAMED(hills, HILLS, trees, TREES);
#endif

int
main(void)
{
	TileMap hills_layer;
	TileMap trees_layer;

	initGame();
	hills_layer = loadTileMap(&hills_asset);
	trees_layer = loadTileMap(&trees_asset);
	while (true) {
		drawTileMap(hills_layer, 0, 0);
		drawTileMap(trees_layer, -TREES_X, 0);
		endFrame();
	}
}
