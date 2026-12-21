/**
 *    Name:         level.h
 *    Description:  game2d.h's example of a tile map.
 *                  The names satasset gives such an asset, for doc_examples.py (#41): never linked, so no data.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

extern const uint8_t level[];
extern const uint32_t level_map[];
extern const uint16_t level_palette[];
#define LEVEL_TILES		64
#define LEVEL_TILE_SIZE		32
#define LEVEL_MAP_WIDTH		64
#define LEVEL_MAP_HEIGHT	32
#define LEVEL_TILE_SIDE		8
#define LEVEL_PALETTES		1
#define LEVEL_BPP		4
