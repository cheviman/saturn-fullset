/**
 *    Name:         scene.h
 *    Description:  The values the frames' region test's program and draw_list_region.py share (#1183).
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DRAW_LIST_REGION_SCENE_H
#define DRAW_LIST_REGION_SCENE_H

#define SCENE_WIDTH		320
#define SCENE_HEIGHT		224
#define SCENE_BACK_COLOR	0x0001

// The screen in strips of one colour, the list's, and over them squares of half that colour: a whole list on the screen
// has those two colours and no other.
#define SCENE_STRIPS		8
#define SCENE_STRIP_HEIGHT	28
#define SCENE_COLORS		6
#define SCENE_SQUARE		4
#define SCENE_SQUARE_STEP_X	8
#define SCENE_SQUARE_STEP_Y	6
#define SCENE_SQUARE_COLUMNS	40

// The tables of a frame in the region, the list's and its run's: 200 and 1,300 by turns in a region of 1,600, and from
// list SCENE_BIG_FROM on every one 1,300, so that a frame has to wait for the one before.
#define SCENE_REGION		1600
#define SCENE_SMALL		200
#define SCENE_BIG		1300
#define SCENE_BIG_FROM		150
// From this list on they are all the same.
#define SCENE_LAST		200

// The lists between these two are counted against the fields they took.
#define SCENE_COUNT_FROM	20
#define SCENE_COUNT_TO		140

#define SCENE_RESULT_VRAM	0x7F000
#define SCENE_RESULT_MAGIC	0x1183

#endif /* !DRAW_LIST_REGION_SCENE_H */
