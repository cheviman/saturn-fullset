/**
 *    Name:         late.h
 *    Description:  The values late.c and page_plane_late.py share (#1189).
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef PAGE_PLANES_LATE_H
#define PAGE_PLANES_LATE_H

#define SCENE_WIDTH		320
#define SCENE_HEIGHT		224

// The colours a step takes in turn: NBG0 whole and the sprite's rectangle.
#define SCENE_COLOURS		6
// NBG1's two bars are a cell wide. The vertical one is at column (step % SCENE_BAR_COLUMNS), moved by the line table;
// the horizontal one at row (step % SCENE_BAR_ROWS), moved by the column table.
#define SCENE_CELL		8
#define SCENE_BAR_COLUMNS	32
#define SCENE_BAR_ROWS		16
// The pictures repeat after this many steps: the smallest multiple of the three above.
#define SCENE_STEPS		96

// The sprite: a rectangle right of the vertical bar and under the horizontal one, wherever they are.
#define SCENE_SPRITE_X		256
#define SCENE_SPRITE_Y		176
#define SCENE_SPRITE_WIDTH	64
#define SCENE_SPRITE_HEIGHT	32

// The steps between these two are counted against the fields they took.
#define SCENE_COUNT_FROM	20
#define SCENE_COUNT_TO		140

#define SCENE_RESULT_VRAM	0x7F000
#define SCENE_RESULT_MAGIC	0x1189

#endif /* !PAGE_PLANES_LATE_H */
