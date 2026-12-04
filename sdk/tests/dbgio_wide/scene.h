/**
 *    Name:         scene.h
 *    Description:  What the test of dbgio on a wide screen (#444) sets: main.c's constants, which dbgio_wide.py
 *                  reads with chipcheck.read_scene.
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DBGIO_WIDE_SCENE_H
#define DBGIO_WIDE_SCENE_H

// DBGIO_WIDE_MODE, the TV mode dbgio starts in (TVMD HRESO, ST-058-R2 p. 16): 352, 640 or 704 dots, 224 lines.
#define SCENE_MODE_352			0
#define SCENE_MODE_640			1
#define SCENE_MODE_704			2
// What a switching disc starts in: 320 dots before 640, as both are on one dot clock, and 352 before 704. Going
// from one clock to the other takes the SMPC's clock change, which is not what this test is about.
#define SCENE_MODE_320			3

// DBGIO_WIDE_CASE.
// SCENE_CASE_TEXT: dbgio starts in the disc's mode and prints.
// SCENE_CASE_SWITCH: dbgio starts at the narrow mode of the disc's dot clock and prints, the program goes to the disc's mode, and prints again.
// SCENE_CASE_CONTROL: as SCENE_CASE_TEXT, and the program puts NBG3's four planes back on the text's page, as
// dbgio had them before #444: dbgio_wide.py --control must fail on the frame.
#define SCENE_CASE_TEXT			0
#define SCENE_CASE_SWITCH		1
#define SCENE_CASE_CONTROL		2

// The text, characters of ASCII in order: SCENE_FIRST_COUNT from SCENE_FIRST_CHAR, from column SCENE_FIRST_COL of
// console row SCENE_FIRST_ROW, which fits the 40 columns of 320 dots; and on a wide screen SCENE_EDGE_COUNT ending
// at the page's last column, 63, on row SCENE_EDGE_ROW.
#define SCENE_FIRST_ROW			2
#define SCENE_FIRST_COL			1
#define SCENE_FIRST_CHAR		0x30
#define SCENE_FIRST_COUNT		38
#define SCENE_EDGE_ROW			4
#define SCENE_EDGE_COL			40
#define SCENE_EDGE_CHAR			0x41
#define SCENE_EDGE_COUNT		24

// The back screen, RGB555.
#define SCENE_BACK_R			4
#define SCENE_BACK_G			8
#define SCENE_BACK_B			4

// What the program writes over VRAM-B1's 2000H bytes under dbgio's 4000H before dbgio starts: on a narrow screen
// they stay the program's, and on a wide one they are dbgio's blank page.
#define SCENE_BELOW_OFFSET		0x1A000
#define SCENE_BELOW_BYTES		0x2000
#define SCENE_BELOW_WORD		0x5A5A

#endif /* DBGIO_WIDE_SCENE_H */
