/**
 *    Name:         scene.h
 *    Description:  What the dbgio_planes discs draw (#345): three planes worked out by formulas and dbgio's text
 *                  over them. main.c builds both from here, and dbgio_planes.py works the frame out from here
 *                  alone (chipcheck.py's read_scene reads the defines and the table).
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _DBGIO_PLANES_SCENE_H_
#define _DBGIO_PLANES_SCENE_H_

#include <stdint.h>

// NBG0 at 16 colours, NBG1 at 256 and NBG2 at 16, of priorities 3, 2 and 1: plane k's is SCENE_PLANES - k.
#define SCENE_PLANES 3

// Every plane's tiles are 8x8 dots. Tile 0 is the transparent code, and tile t > 0 has the code
// 1 + (x * t + y) mod SCENE_CODES at the dot (x, y).
#define SCENE_TILES 4
#define SCENE_CODES 3

// Plane k's map repeats every SCENE_MAP x SCENE_MAP cells, a divisor of a page's 64, so the page holds it whole
// and it fills a 640-dot screen. The cell (x, y) is the tile (x * STEP_X + y * STEP_Y * (k + 1) + k) mod
// SCENE_TILES: where one plane is transparent another one isn't always there.
#define SCENE_MAP 16
#define SCENE_MAP_STEP_X 1
#define SCENE_MAP_STEP_Y 1

// The back screen, under the dots where the three planes are transparent.
#define SCENE_BACK_R 0
#define SCENE_BACK_G 0
#define SCENE_BACK_B 8

// The text: the console's row TEXT_ROW + r, from its column TEXT_COL, holds the characters
// TEXT_FIRST + r * TEXT_COLS to TEXT_FIRST + r * TEXT_COLS + TEXT_COLS - 1, for r from 0 to TEXT_ROWS - 1.
#define SCENE_TEXT_ROW 3
#define SCENE_TEXT_COL 4
#define SCENE_TEXT_ROWS 3
#define SCENE_TEXT_COLS 30
#define SCENE_TEXT_FIRST 33

// Red, green and blue, 5 bits each, of the codes 1 to SCENE_CODES of each plane. None is dbgio's yellow
// (31, 31, 0).
static const uint8_t scene_colours[] = {
	31, 0, 0, 24, 4, 4, 16, 8, 8,
	0, 31, 0, 4, 24, 4, 8, 16, 8,
	0, 8, 31, 4, 4, 24, 12, 8, 20
};

#endif /* !_DBGIO_PLANES_SCENE_H_ */
