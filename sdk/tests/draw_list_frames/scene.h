/**
 *    Name:         scene.h
 *    Description:  The values the frames' test's program and draw_list_frames.py share (#1182).
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DRAW_LIST_FRAMES_SCENE_H
#define DRAW_LIST_FRAMES_SCENE_H

#define SCENE_WIDTH		320
#define SCENE_HEIGHT		224
#define SCENE_BACK_COLOR	0x0001

// The screen in strips, each painted SCENE_OVER times over with one colour, the list's: a whole list on the screen has
// every strip of one colour.
#define SCENE_STRIPS		8
#define SCENE_STRIP_HEIGHT	28
#define SCENE_OVER		4
#define SCENE_COLORS		6
// From this list on they are all the same.
#define SCENE_LAST		200

// The lists between these two are counted against the fields they took.
#define SCENE_COUNT_FROM	20
#define SCENE_COUNT_TO		140

// What the CPU spends on a list, in FRT ticks of 8 cycles: about half a field of 59,800.
#define SCENE_CPU_TICKS		30000

#define SCENE_RESULT_VRAM	0x7F000
#define SCENE_RESULT_MAGIC	0x1182

#endif /* !DRAW_LIST_FRAMES_SCENE_H */
