/**
 *    Name:         world.h
 *    Description:  game2d.h's example of two tile maps over one tile set.
 *                  The names satasset gives such an asset, for doc_examples.py (#41, #1074): never linked, so no data.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

extern const uint8_t world[];
extern const uint32_t world_map[];
extern const uint16_t world_palette[];
#define WORLD_TILES		64
#define WORLD_TILE_SIZE		32
#define WORLD_MAP_WIDTH		32
#define WORLD_MAP_HEIGHT	64
#define WORLD_TILE_SIDE		8
#define WORLD_PALETTES		1
#define WORLD_BPP		4
