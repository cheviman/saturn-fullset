/**
 *    Name:         scene.h
 *    Description:  The high-speed shrink test's scene (#706): the characters and every width they are drawn at, read by
 *                  main.c and by draw_list_hss.py, so the two can't disagree.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A line of the frame is one character at all its widths, left to right, SCENE_GAP dots apart; its lines are, for each
 *    character, scaled then distorted, each with high-speed shrink off then on, each as it is and then flipped.
 */

#ifndef DRAW_LIST_HSS_SCENE_H
#define DRAW_LIST_HSS_SCENE_H

#define SCENE_CHAR_COUNT	3
#define SCENE_CHAR_HEIGHT	8
#define SCENE_WIDTHS_MAX	18

/* The first sprite's place, and from a line, and from a sprite, to the next */
#define SCENE_X			4
#define SCENE_Y			4
#define SCENE_LINE		9
#define SCENE_GAP		1

/* Column c of character i: red c, green 31 - c, blue 8 * i + 7, so each dot says which column it is */
#define SCENE_BLUE_FIRST	7
#define SCENE_BLUE_STEP		8

/* The characters' widths in dots */
#define SCENE_CHAR_WIDTHS	{ 8, 16, 32 }

/* The widths each is drawn at, 0 for no more: every reduced one of the first two, the figure's enlarged ones, and some of
 * the third's */
#define SCENE_DRAWN_WIDTHS { \
	{ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0, 0, 0, 0, 0, 0, 0, 0 }, \
	{ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 20 }, \
	{ 1, 3, 7, 11, 15, 16, 17, 20, 25, 31, 32, 33, 40, 0, 0, 0, 0, 0 } \
}

#endif /* !DRAW_LIST_HSS_SCENE_H */
