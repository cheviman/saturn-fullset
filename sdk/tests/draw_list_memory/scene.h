/**
 *    Name:         scene.h
 *    Description:  What the draw_list memory test (#1152) draws and leaves: main.c's constants, which
 *                  draw_list_memory.py reads with chipcheck.read_scene.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DRAW_LIST_MEMORY_SCENE_H
#define DRAW_LIST_MEMORY_SCENE_H

// VDP1 VRAM's command table region (vdp1_vram_partitions_set): the heap's list holds table 0 and these.
#define SCENE_CMDT_COUNT	63

// The first window's polygons, more than the 24 up to which draw_list sorts by insertion, so the scratch array is
// used, and the second window's, sorted by insertion.
#define SCENE_SHAPES_FIRST	30
#define SCENE_SHAPES_SECOND	8

// The list's tables: the preamble's 3, the first window's polygons and its sprite, the second window's 2, its polygons,
// its sprite and its kept run, and the end. The program's own memory holds exactly these.
#define SCENE_LIST_TABLES	47
// The sprites and shapes added in a frame, the kept run apart.
#define SCENE_ADDS		40

// VDP1 VRAM past the command tables: the calls' results, the sprites' character and the kept run.
#define SCENE_RESULT_VRAM	0x2400
#define SCENE_CHAR_VRAM		0x2800
#define SCENE_KEPT_VRAM		0x3000
#define SCENE_RESULT_MAGIC	0x1152

// Every word of the command tables after table 0 before the first frame: what a list of no tables must leave.
#define SCENE_TABLE_FILL	0x5A5A

#endif /* DRAW_LIST_MEMORY_SCENE_H */
