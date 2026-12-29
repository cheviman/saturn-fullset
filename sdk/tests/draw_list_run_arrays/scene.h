/**
 *    Name:         scene.h
 *    Description:  The values the called runs' test's program and draw_list_run_arrays.py share (#1181).
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DRAW_LIST_RUN_ARRAYS_SCENE_H
#define DRAW_LIST_RUN_ARRAYS_SCENE_H

#define SCENE_WIDTH		320
#define SCENE_HEIGHT		224
#define SCENE_BACK_COLOR	0x0001

// The result words the program leaves in VDP1 VRAM, over the draw_list's region.
#define SCENE_RESULT_VRAM	0x7F000
#define SCENE_RESULT_MAGIC	0x1181

// The depths, farthest first. The control draws what goes through the models over them.
#define SCENE_DEPTH_BACK	60
#define SCENE_DEPTH_SCENE	50
#define SCENE_DEPTH_APPENDED	40
#define SCENE_DEPTH_PART_FAR	30
#define SCENE_DEPTH_BETWEEN	20
#define SCENE_DEPTH_PART_NEAR	10
#define SCENE_DEPTH_SHORT	5
#define SCENE_DEPTH_CONTROL	1

// The second window: its local coordinates move what is drawn in it.
#define SCENE_LOCAL_X		8
#define SCENE_LOCAL_Y		-6

#endif /* !DRAW_LIST_RUN_ARRAYS_SCENE_H */
