/**
 *    Name:         ground.h
 *    Description:  What satasset writes for ground.png with MAPS trees trees.png, declared for the example of game2d.h's
 *                  TILE_MAP_ASSET_NAMED.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

extern const uint8_t ground[];
extern const uint32_t ground_map[];
extern const uint32_t ground_trees_map[];
extern const uint16_t ground_palette[];
#define GROUND_TILES		64
#define GROUND_TILE_SIZE	32
#define GROUND_MAP_WIDTH	32
#define GROUND_MAP_HEIGHT	28
#define GROUND_TREES_MAP_WIDTH	64
#define GROUND_TREES_MAP_HEIGHT	28
#define GROUND_TILE_SIDE	8
#define GROUND_PALETTES		1
#define GROUND_BPP		4
