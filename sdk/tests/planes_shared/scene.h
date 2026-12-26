/**
 *    Name:         scene.h
 *    Description:  What the planes_shared discs draw (#1057): NBG0 and NBG1 over the same 1,024 tiles of 16x16 dots and
 *                  256 colours, all of it by formulas. main.c builds it from here and planes_shared.py works the frame
 *                  out from here alone (chipcheck.py's read_scene reads the defines).
 *    Version:      0.1.1
 *    Created:      26-12-2026
 *    Modified:     26-12-2026 (0.1.1: the set that ends in the middle of a bank, #1067)
 *    Author:       Sebastian Toyos
 */

#ifndef _PLANES_SHARED_SCENE_H_
#define _PLANES_SHARED_SCENE_H_

// The tiles: 1,024 of 256 bytes, 40000H, two whole banks. Tile 0 is the transparent code. Tile t's dot (x, y) has the
// code 1 + (t * SCENE_CODE_T + x * SCENE_CODE_X + y * SCENE_CODE_Y) mod SCENE_CODES: every tile has its own dots, and
// a cell read from another place shows.
#define SCENE_TILES 1024
#define SCENE_CODES 255
#define SCENE_CODE_T 7
#define SCENE_CODE_X 1
#define SCENE_CODE_Y 19

// A page's 32 x 32 tiles, each plane's: NBG0's (x, y) is transparent where x + y is odd, where NBG1 shows. Elsewhere,
// and on all of NBG1, the tile is 1 + (x * _X + y * _Y + _FIRST) mod (SCENE_TILES - 1): both go through the two banks.
#define SCENE_NBG0_X 37
#define SCENE_NBG0_Y 151
#define SCENE_NBG0_FIRST 0
#define SCENE_NBG1_X 53
#define SCENE_NBG1_Y 211
#define SCENE_NBG1_FIRST 511

// layer.c's set that ends in the middle of a bank (#1067), with its tiles by the same formulas and these in SCENE_TILES'
// place: 28800H bytes, whose last bank's are on no page's boundary, and NBG1 over its first 1F400H, in the first bank.
#define SCENE_TAIL_TILES 648
#define SCENE_TAIL_TILES_NBG1 500

// Colour RAM's entry c, of 5 bits a channel: red c mod 32, green c * 5 / 8 mod 32 and blue 31 - c / 8.
#define SCENE_GREEN_NUM 5
#define SCENE_GREEN_DEN 8
#define SCENE_BLUE_DEN 8

#endif /* !_PLANES_SHARED_SCENE_H_ */
