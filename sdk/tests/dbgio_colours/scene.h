/**
 *    Name:         scene.h
 *    Description:  What the dbgio colours test (#355) sets: main.c's constants, which dbgio_colours.py reads with
 *                  chipcheck.read_scene.
 *    Version:      0.1.0
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DBGIO_COLOURS_SCENE_H
#define DBGIO_COLOURS_SCENE_H

// The discs (CMakeLists.txt): DBGIO_COLOURS_CASE is one of these, DBGIO_COLOURS_MODE the colour RAM mode, 0 to 2
// (RAMCTL CRMD, ST-058-R2 3.4, p. 43).
// SCENE_CASE_TEXT: a plane on NBG3 left its colour RAM address offset at SCENE_PLANE_OFFSET_BLOCK, the program
// turned its planes off (dbgio.h), and dbgio prints SCENE_TEXT_ROW's text.
// SCENE_CASE_CONTROL: the same, and the program puts NBG3's offset back at SCENE_PLANE_OFFSET_BLOCK after dbgio
// started, as dbgio did before #355 by never writing it: dbgio_colours.py --control must fail on the offset and
// on the text's colours.
// SCENE_CASE_PLANES_AFTER: dbgio starts, then a plane's palette takes colour RAM entries SCENE_PLANE_CRAM_FIRST to
// SCENE_PLANE_CRAM_FIRST + SCENE_PLANE_CRAM_COUNT - 1, dbgio's among them: the layer must stop on dbgio's assert.
// SCENE_CASE_DBGIO_AFTER: the plane first, then dbgio: dbgio must stop on its assert.
#define SCENE_CASE_TEXT			0
#define SCENE_CASE_CONTROL		1
#define SCENE_CASE_PLANES_AFTER		2
#define SCENE_CASE_DBGIO_AFTER		3

// The console row of the text (counting from 0).
#define SCENE_TEXT_ROW			2

// The offset a plane on NBG3 leaves: CRAOFA's N3CAOS, in 256-entry blocks (p. 217).
#define SCENE_PLANE_OFFSET_BLOCK	3

// The assert discs' plane: one 256-colour palette at the end of mode 1's 2048 entries.
#define SCENE_PLANE_CRAM_FIRST		1792
#define SCENE_PLANE_CRAM_COUNT		256

#endif /* DBGIO_COLOURS_SCENE_H */
