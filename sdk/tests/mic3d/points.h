/**
 *    Name:         points.h
 *    Description:  render_point_xform's and render_points_xform's test (#396): a mesh of six points, and a mark of
 *                  the program's on each point from each function, which must land on the mesh's own vertex. One
 *                  row of scene_points_cases a disc: the camera and the display mode. points.c draws them;
 *                  points.py reads this file and checks the command list.
 *    Version:      0.1.0
 *    Created:      02-12-2026
 *    Modified:     02-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is scene.h's, so chipcheck.py's reader takes it.
 */

#ifndef POINTS_H
#define POINTS_H

#include <stdint.h>

// The field of view, the levels, the sort lists and the camera, scene.h's: the eye at 0, 100, 200 looking at the
// origin, so a point's screen y comes from both its y and its z, and a y of the wrong sign moves it off its vertex.
#define SCENE_FOV_ANGLE 0x4000
#define SCENE_NEAR_LEVEL 7
#define SCENE_FAR_LEVEL 1
#define SCENE_SORT_LIST_COUNT 32
#define SCENE_CAMERA_X 0
#define SCENE_CAMERA_Y 100
#define SCENE_CAMERA_Z 200
#define SCENE_TARGET_X 0
#define SCENE_TARGET_Y 0
#define SCENE_TARGET_Z 0
#define SCENE_UP_X 0
#define SCENE_UP_Y -1
#define SCENE_UP_Z 0

// The orthographic camera's scale (render_orthographic_set): its size is the mode's dividend over it
// (display.c, ORTHO_DIVIDEND, 320 x 320 / 224 = 457 at 320 dots, 553 at 352), so 1.43 and 1.73 dots a unit, and
// every point of the mesh well inside the screen in each mode.
#define SCENE_ORTHO_SCALE 20971520

// The cases: the camera (0 perspective, 1 orthographic), then TVMD's HRESO and LSMD (VDP2 User's Manual ST-058-R2,
// pp. 16-17), always 224 lines: scene.h's mode rows 6, 352 x 224 with square dots, and 2, 320 x 448 in
// double-density interlace (LSMD 3), whose dots are half as tall as wide (#111). Both take the 16-bit frame buffer.
#define SCENE_POINTS_CASE_FIELDS 3
#define SCENE_CAMERA_PERSPECTIVE 0
#define SCENE_CAMERA_ORTHOGRAPHIC 1
static const int32_t scene_points_cases[] = {
	0, 1, 0,
	1, 1, 0,
	0, 0, 3,
	1, 0, 3,
};

// The control (points.c, MIC3D_POINTS_CONTROL): case 0 with every mark's y negated, as a y of the wrong sign
// leaves it; points.py must fail it.
#define SCENE_POINTS_CONTROL_CASE 0

// The mesh: six points in two rows, whole units of libmic3d's world, the middle ones out of the floor's plane so
// no two points share a screen row by chance; two quads, scene.h's sort type 3 (the centre), plane type 1 (both
// sides drawn), untextured. Every point is on the screen in every case, so no face is turned (#143) or cut.
#define SCENE_POINT_FIELDS 3
static const int32_t scene_points[] = {
	-30, 0, -30,
	0, 10, -30,
	30, 0, -30,
	-30, 0, 30,
	0, -10, 30,
	30, 0, 30,
};
#define SCENE_POLYGON_FIELDS 4
static const int32_t scene_polygons[] = {
	0, 1, 4, 3,
	1, 2, 5, 4,
};
#define SCENE_POLYGON_SORT 3
#define SCENE_POLYGON_PLANE 1
// scene.h's polygon rows' CMDCTRL and CMDPMOD, and each face's CMDCOLR, SCENE_MESH_COLR plus its number from 1.
#define SCENE_POLYGON_CTRL 0x1004
#define SCENE_POLYGON_PMOD 0x00E8
#define SCENE_MESH_COLR 0x9000

// The marks: a polygon of the program's with its four vertices on the point's screen point, inserted with
// render_cmdt_insert at SCENE_MARK_DEPTH_Z (insert.h's depth). Its CMDCOLR says which function gave it and which
// point: SCENE_POINT_COLR (render_point_xform) or SCENE_POINTS_COLR (render_points_xform) plus the point's number
// from 1. insert.h's plain CMDPMOD.
#define SCENE_MARK_CTRL 0x0004
#define SCENE_MARK_PMOD 0x00C0
#define SCENE_MARK_DEPTH_Z -20
#define SCENE_POINT_COLR 0x8400
#define SCENE_POINTS_COLR 0x8800

// The far point: in front of the eye (89 units deep) and so far to the side that its screen x is past int16_t
// with either camera (59000 dots and more in perspective, 42000 and more orthographic), so it must be held at
// int16_t's end as a mesh's is (_screen_coord_calculate, #142), never wrapped back. A line of the program's from
// point 0's screen point (render_point_xform) to it, CMDCOLR SCENE_FAR_COLR.
#define SCENE_FAR_X 30000
#define SCENE_FAR_Y 100
#define SCENE_FAR_Z 100
#define SCENE_FAR_CTRL 0x0006
#define SCENE_FAR_COLR 0x8C01

#define SCENE_BACK_COLOR 0x8000

#endif /* !POINTS_H */
