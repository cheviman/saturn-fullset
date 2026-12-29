/**
 *    Name:         cue_colors.h
 *    Description:  libmic3d's depth cue from a table of colours (#1141): the scene cue_colors.c draws and
 *                  cue_colors.py reads. A grid of one-quad faces, each deeper than the one before, in meshes of
 *                  SCENE_MESH_FACES, and two floors cut by the near plane.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is scene.h's, so chipcheck.py's reader takes it. Distances are whole units of libmic3d's world, in front
 *    of the eye positive, screen places dots from the centre, y down.
 */

#ifndef CUE_COLORS_H
#define CUE_COLORS_H

#define SCENE_FOV_ANGLE 0x4000
#define SCENE_SCREEN_DISTANCE 160
#define SCENE_NEAR_LEVEL 7
#define SCENE_FAR_LEVEL 2
#define SCENE_SORT_LIST_COUNT 256
#define SCENE_GUARD_DOTS 400

// The table: a row a colour, an entry a level. Entry (row, level) is 0x8000 | row << 8 | level, but the last level of
// every row, and row SCENE_HOLE_ROW from SCENE_HOLE_LEVEL on, which are 0000H, left out.
#define SCENE_ROWS 8
#define SCENE_LEVELS_LOG2 8
#define SCENE_HOLE_ROW 5
#define SCENE_HOLE_LEVEL 96

// The even spread's near and far, and the shift's near and range, 2^7 sort lists over 2^8 levels
#define SCENE_EVEN_NEAR 100
#define SCENE_EVEN_FAR 400
#define SCENE_SHIFT_NEAR 150
#define SCENE_SHIFT_RANGE_LOG2 7

// The Gouraud cue of the last meshes, back from the table: tables in VDP1 VRAM
#define SCENE_CUE_VRAM 0x10000
#define SCENE_CUE_COUNT 8
#define SCENE_CUE_NEAR 100
#define SCENE_CUE_FAR 700
// Where the program writes the slave's ticks of the last frame
#define SCENE_TICKS_VRAM 0x12000

// The meshes of faces, SCENE_MESH_FACES each. Face i = mesh * SCENE_MESH_FACES + face: its middle in the grid of
// SCENE_GRID_COLUMNS by dots, its depth SCENE_DEPTH_FIRST + SCENE_DEPTH_STEP i, its half side SCENE_HALF_DOTS dots,
// its row i % SCENE_GRID_ROWS_USED.
#define SCENE_MESHES 8
#define SCENE_MESH_FACES 6
#define SCENE_GRID_COLUMNS 8
#define SCENE_GRID_LEFT -126
#define SCENE_GRID_TOP -80
#define SCENE_GRID_DX 36
#define SCENE_GRID_DY 32
#define SCENE_DEPTH_FIRST 60
#define SCENE_DEPTH_STEP 12
#define SCENE_HALF_DOTS 8
#define SCENE_GRID_ROWS_USED 6

// Meshes 2 and 3 are lit flat too, which the table replaces; 4 and 5 take the levels by a shift; 6 and 7 go back to
// the Gouraud tables.
#define SCENE_MESH_FLAT_FIRST 2
#define SCENE_MESH_SHIFT_FIRST 4
#define SCENE_MESH_GOURAUD_FIRST 6

// The faces with something of their own: a Gouraud bit in the mesh, a palette code, a texture.
#define SCENE_FACE_GOURAUD_BIT 1
#define SCENE_FACE_PALETTE 2
#define SCENE_FACE_TEXTURED 3

// A face's words: polygon or distorted sprite (CMDCTRL, its link assigned as a mesh's), an RGB polygon's CMDPMOD (SPD and ECD), the Gouraud bit,
// a textured face's (32,768 colours), and its own colour, 0x8000 | 0x7C00 | i.
#define SCENE_CTRL_POLYGON 0x1004
#define SCENE_CTRL_SPRITE 0x1002
#define SCENE_PMOD 0x00C0
#define SCENE_PMOD_GOURAUD 0x0004
#define SCENE_PMOD_TEXTURE 0x00E8
#define SCENE_COLOR 0xFC00
#define SCENE_TEXTURE_VRAM 0x20000

// The floors, one sort list each by their farthest corner: floor A's far edge in the cue, floor B's past it. Their
// rows, and how wide, past the screen's sides.
#define SCENE_FLOOR_NEAR_Z -2
#define SCENE_FLOOR_A_Y 30
#define SCENE_FLOOR_A_FAR 300
#define SCENE_FLOOR_A_ROW 6
#define SCENE_FLOOR_B_Y 40
#define SCENE_FLOOR_B_FAR 630
#define SCENE_FLOOR_B_ROW 7
#define SCENE_FLOOR_HALF 500

// Two textured faces with the mesh's Gouraud, drawn with the colour table set and again with no render flag: one cut
// by the near plane, one past the guard at the sides (#1124). The table leaves them as they are, so each quad of one
// draw is a quad of the other. Their textures are after the grid's, their Gouraud table is the program's, and the
// cut's tables are light_gst_set's pool.
#define SCENE_CUT_NEAR_TEXTURE_VRAM 0x20100
#define SCENE_CUT_GUARD_TEXTURE_VRAM 0x20200
#define SCENE_GST_VRAM 0x14000
#define SCENE_POOL_VRAM 0x13000
#define SCENE_POOL_COUNT 32
// The near one, a floor: its row, half width and far edge. The guard one, facing the eye: its depth and its screen
// sides in dots, the second past SCENE_GUARD_DOTS.
#define SCENE_CUT_NEAR_Y 20
#define SCENE_CUT_NEAR_HALF 15
#define SCENE_CUT_NEAR_FAR 100
#define SCENE_CUT_GUARD_DEPTH 80
#define SCENE_CUT_GUARD_LEFT -50
#define SCENE_CUT_GUARD_RIGHT 500
#define SCENE_CUT_GUARD_TOP -30
#define SCENE_CUT_GUARD_BOTTOM -10

#define SCENE_BACK_COLOR 0x8000

#endif /* CUE_COLORS_H */
