/**
 *    Name:         scene.h
 *    Description:  What the draw_list see-through test (#1164) draws and leaves: main.c's constants, which
 *                  draw_list_see_through.py reads with chipcheck.read_scene.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DRAW_LIST_SEE_THROUGH_SCENE_H
#define DRAW_LIST_SEE_THROUGH_SCENE_H

// The polygons under the scene, away from every box, so that the first window has more than the 24 tables up to which
// draw_list sorts by insertion.
#define SCENE_FILLERS		25

// The sprites and shapes of a frame: 16 and the 25 fillers in the first window, 6 in the second.
#define SCENE_ADDS		47

// The tables each see-through add copies: what draw_list_see_through.py expects, drawn again by hand in main.c.
#define SCENE_COPIES_SHIELD	9
#define SCENE_COPIES_BEAM	10
#define SCENE_COPIES_NOTHING	0
#define SCENE_COPIES_WATER	2

// The list with no room (the refuse disc): the preamble, three sprites and the see-through shape over them, two clips
// and two copies, and the end; and two tables fewer, where no copy fits.
#define SCENE_REFUSE_UNDER	3
#define SCENE_REFUSE_TABLES	12
#define SCENE_REFUSE_TABLES_NONE	10

// The cost disc's cases: tables of the window looked at and, of them, copied.
#define SCENE_COST_CASES	8
#define SCENE_COST_ADDS		300

// VDP1 VRAM past the command tables, which the discs keep to 512: the results and the characters.
#define SCENE_CMDT_COUNT	512
#define SCENE_RESULT_VRAM	0x10000
#define SCENE_CHAR_VRAM		0x11000
#define SCENE_SOLID_VRAM	0x12000
#define SCENE_RESULT_MAGIC	0x1164

#endif /* DRAW_LIST_SEE_THROUGH_SCENE_H */
