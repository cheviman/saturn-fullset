/**
 *    Name:         scene.h
 *    Description:  What the draw_list heap test (#356) draws and fills: main.c's constants, which draw_list_heap.py
 *                  reads with chipcheck.read_scene to work out the command tables each disc must leave.
 *    Version:      0.1.0
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DRAW_LIST_HEAP_SCENE_H
#define DRAW_LIST_HEAP_SCENE_H

// The display: 320x224, VDP2 TVMD HRESO 0 and VRESO 0 (ST-058-R2, p. 17). The preamble's clips are its last dot,
// draw_list_begin(NULL)'s, and the own discs give the same coordinates by hand.
#define SCENE_WIDTH		320
#define SCENE_HEIGHT		224

// The byte the filled discs write over the memory the tables come from. 0xA5 puts 010B in CTRL's jump bits (14-12,
// jump call, ST-013-R3 p. 72) and A5A5H in CMDLINK (p. 78): a table left as the memory had it sends the VDP1
// to VRAM 52D28H and back.
#define SCENE_FILL		0xA5

// The polygon the layer discs draw (draw_list_shape_add): its corners and its colour, an RGB word (MSB set) of
// red 31, green 0, blue 0 (0BBBBBGGGGGRRRRR, ST-013-R3 Table 6.3, p. 98).
#define SCENE_POLY_LEFT		100
#define SCENE_POLY_TOP		60
#define SCENE_POLY_RIGHT	219
#define SCENE_POLY_BOTTOM	163
#define SCENE_POLY_COLOR	0x801F

// The control disc: after vdp1_env_preamble_populate it sets the jump mode "skip next" (100B) in this table of its
// own array, so draw_list_heap.py --control must fail on that table's CTRL and nowhere else.
#define SCENE_CONTROL_TABLE	1

#endif /* DRAW_LIST_HEAP_SCENE_H */
