/**
 *    Name:         level.h
 *    Description:  What level.c and level.py share (#705): the test of libmic3d's levels of detail, a model of three
 *                  meshes that goes away from the camera and comes back a step a frame, and the record the disc leaves
 *                  in VDP2 VRAM.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MIC3D_LEVEL_TEST_H
#define MIC3D_LEVEL_TEST_H

// The model: a grid of LEVEL_SIDES squares a side, LEVEL_HALF units from its middle to a side, for each level, the
// finest first. Its sphere's radius is LEVEL_HALF * sqrt(2). Each level is for as many dots across as LEVEL_DOTS or more.
#define LEVEL_COUNT		3
#define LEVEL_SIDES		8, 3, 1
#define LEVEL_DOTS		60, 26, 16
#define LEVEL_HALF		20
// In 256ths of a threshold: an eighth.
#define LEVEL_MARGIN		32

// The path: LEVEL_STEPS steps from LEVEL_NEAR units in front of the camera to LEVEL_NEAR + LEVEL_STEPS * LEVEL_STRIDE,
// and as many back. In each of LEVEL_PASSES passes: the model as it is, turned and twice as large (LEVEL_SCALE), and with
// the orthographic camera, whose scale goes from LEVEL_ORTHO_FIRST by LEVEL_ORTHO_STRIDE and back.
#define LEVEL_STEPS		60
#define LEVEL_NEAR		40
#define LEVEL_STRIDE		20
#define LEVEL_SCALE		2
#define LEVEL_ORTHO_FIRST	100
#define LEVEL_ORTHO_STRIDE	25
#define LEVEL_PASSES		3
#define LEVEL_FRAMES		(LEVEL_PASSES * LEVEL_STEPS * 2)
#define LEVEL_FOV_DEGREES	90
// render_far_level_set's: 8 times the view distance, 1,280 units at 320 across, past the path's end.
#define LEVEL_FAR		3
#define LEVEL_SORT_LISTS	1024

// The record, in VDP2 VRAM bank B0 (dual.h's place: dbgio's text is in bank B1): longwords, big-endian.
//	LEVEL_W_FRAMES		the frames drawn
//	LEVEL_W_WIDTH		the display's dots across
//	LEVEL_W_POINTS		the points transformed with the levels
//	LEVEL_W_POINTS_FINEST	and with the finest alone
//	LEVEL_W_DONE		LEVEL_DONE, written last
//	LEVEL_W_ROWS		a row a frame, of LEVEL_ROW_WORDS: the level render_levels_xform left (LEVEL_COUNT when nothing is
//				drawn), its list's commands and hash, and the hash of the list that level's mesh gives drawn by itself
//				(0 commands' for none)
#define LEVEL_RECORD_OFFSET	0x5E000
#define LEVEL_W_FRAMES		0
#define LEVEL_W_WIDTH		1
#define LEVEL_W_POINTS		2
#define LEVEL_W_POINTS_FINEST	3
#define LEVEL_W_DONE		4
#define LEVEL_W_ROWS		5
#define LEVEL_ROW_WORDS		4
#define LEVEL_DONE		0x4C564C53UL	/* "LVLS" */

// cull.h's: FNV-1a over the list and the longword that calls it.
#define LEVEL_FNV_OFFSET	0x811C9DC5UL
#define LEVEL_FNV_PRIME		0x01000193UL
#define LEVEL_FIXED_TABLES	4
#define LEVEL_SUBR_TABLE	2
#define LEVEL_CMDT_WORDS	8

#endif /* !MIC3D_LEVEL_TEST_H */
