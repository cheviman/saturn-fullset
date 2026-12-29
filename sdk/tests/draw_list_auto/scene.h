/**
 *    Name:         scene.h
 *    Description:  The values the automatic interval's test's program and draw_list_auto.py share (#1182).
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DRAW_LIST_AUTO_SCENE_H
#define DRAW_LIST_AUTO_SCENE_H

#define SCENE_WIDTH		320
#define SCENE_HEIGHT		224

// The top half is sprites, in strips painted SCENE_OVER times over; the bottom half is the VDP2's back screen. A list's
// sprites have half the colour of its back screen: a picture of one list has those two.
#define SCENE_STRIPS		4
#define SCENE_STRIP_HEIGHT	28
#define SCENE_OVER		8
#define SCENE_COLORS		6
// The side of the fade's red square, at the top left.
#define SCENE_MARK		16

// The lists between these two are counted against the fields they took.
#define SCENE_COUNT_FROM	20
#define SCENE_COUNT_TO		140

// What the CPU spends on a list, in FRT ticks of 8 cycles: about 80 % of a field of 56,000.
#define SCENE_CPU_TICKS		45000
// The list whose drawing is timed.
#define SCENE_TIMED		10

#define SCENE_RESULT_VRAM	0x7F000
#define SCENE_RESULT_MAGIC	0x1182

#endif /* !DRAW_LIST_AUTO_SCENE_H */
