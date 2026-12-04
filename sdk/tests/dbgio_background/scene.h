/**
 *    Name:         scene.h
 *    Description:  What the test of dbgio's opaque background (#445) sets: main.c's constants, which
 *                  dbgio_background.py reads with chipcheck.read_scene.
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DBGIO_BACKGROUND_SCENE_H
#define DBGIO_BACKGROUND_SCENE_H

// DBGIO_BACKGROUND_CASE.
// SCENE_CASE_ON: a light picture on NBG0, and dbgio's text with a background colour.
// SCENE_CASE_OFF: the control: the same without asking for the background. dbgio_background.py --control checks
// it as SCENE_CASE_ON, which it must fail.
// SCENE_CASE_CLEARED: the background set, loaded, cleared and loaded again: SCENE_CASE_OFF's frame.
// SCENE_CASE_MODE2: SCENE_CASE_ON in colour RAM mode 2, over a light back screen with no plane.
#define SCENE_CASE_ON			0
#define SCENE_CASE_OFF			1
#define SCENE_CASE_CLEARED		2
#define SCENE_CASE_MODE2		3

// The text: a line with spaces from SCENE_COL on row SCENE_ROW, and on row SCENE_ERASED_ROW the same line, erased
// from column SCENE_ERASED_COL to the end (ESC [ 0 K), whose cells are transparent again.
#define SCENE_ROW			2
#define SCENE_COL			3
#define SCENE_ERASED_ROW		5
#define SCENE_ERASED_COL		9

// The colour behind the text, RGB555.
#define SCENE_BG_R			2
#define SCENE_BG_G			2
#define SCENE_BG_B			12

// The picture: NBG0's one tile, SCENE_STRIPE dots of colour A and SCENE_STRIPE of colour B across, both light.
#define SCENE_STRIPE			4
#define SCENE_A_R			31
#define SCENE_A_G			31
#define SCENE_A_B			31
#define SCENE_B_R			18
#define SCENE_B_G			31
#define SCENE_B_B			31

// The back screen: black under the plane, light in SCENE_CASE_MODE2, which has no plane.
#define SCENE_LIGHT_R			28
#define SCENE_LIGHT_G			28
#define SCENE_LIGHT_B			20

#endif /* DBGIO_BACKGROUND_SCENE_H */
