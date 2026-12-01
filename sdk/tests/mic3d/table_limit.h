/**
 *    Name:         table_limit.h
 *    Description:  The command table limit's cases (#372): how many command tables the program's region holds and how
 *                  many commands it inserts. table_limit.c draws them, and table_limit.py works out from this file
 *                  alone what must be in VDP1 VRAM and on the screen, or which assert must stop the program.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is scene.h's, so chipcheck.py's reader takes it.
 */

#ifndef TABLE_LIMIT_H
#define TABLE_LIMIT_H

#include <stdint.h>

// Janus's default regions (vdp1/vram.h VDP1_VRAM_DEFAULT_*): the command tables from table 1, 2048 of them.
#define SCENE_DEFAULT_TABLES 2048
// CONFIG_MIC3D_CMDT_COUNT (mic3d/config.h): libmic3d's work area, whose sort entries are one fewer, since entry 0 is
// the end of a sort list.
#define SCENE_WORKAREA_COUNT 2048

// What is in the texture region of a program that sets its own partitions: the first texture and nothing else.
#define SCENE_OWN_TEXTURE_SIZE 0x1000

// A case: the tables the program's command table region holds (SCENE_REGION_DEFAULT: Janus's own), whether it sets
// them before mic3d_init (0) or after (1), and the commands it inserts each frame. A command is a 4x4 polygon of its
// own colour in a grid, and the last one, the first texture drawn whole.
//   0 and 1: Janus's region, the most it holds and one more;
//   2 and 3: the program's own region, smaller, set before mic3d_init;
//   4 and 5: the same, set after it;
//   6 and 7: a region past libmic3d's work area, whose own limit is then the one that stops it.
#define SCENE_REGION_DEFAULT 0
#define SCENE_LIMIT_CASE_FIELDS 3
static const uint16_t scene_limit_cases[] = {
	0, 0, 2045,
	0, 0, 2046,
	100, 0, 97,
	100, 0, 98,
	100, 1, 97,
	100, 1, 98,
	3000, 0, 2047,
	3000, 0, 2048,
};

// The grid, in the display's dots from its upper left corner: a cell a command, left to right and top to bottom.
#define SCENE_CELL 5
#define SCENE_CELL_COLUMNS 70
#define SCENE_POLYGON_SIDE 4
// The colour of polygon i: the MSB and, in red, green and blue, i's low, middle and high bits, 5 of each, none of
// them 0 in all three (SCENE_COLOR_FIRST is added to i).
#define SCENE_COLOR_FIRST 1

// The first texture, 8x8 RGB words: SCENE_TEXTURE_WORD plus the dot's number. It is drawn under the grid's last row,
// at SCENE_TEXTURE_X, SCENE_TEXTURE_Y.
#define SCENE_TEXTURE_WIDTH 8
#define SCENE_TEXTURE_HEIGHT 8
#define SCENE_TEXTURE_WORD 0x9200
#define SCENE_TEXTURE_X 300
#define SCENE_TEXTURE_Y 212

// Every command's depth, a view-space z (render_cmdt_nocheck_insert): one sort list for all, which libmic3d reads
// from the last command inserted to the first.
#define SCENE_DEPTH_Z -100
#define SCENE_SORT_LIST_COUNT 32

#define SCENE_BACK_COLOR 0x8000

#endif /* !TABLE_LIMIT_H */
