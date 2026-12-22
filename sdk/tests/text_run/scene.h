/**
 *    Name:         scene.h
 *    Description:  What the text run test (#929) draws: main.c's constants and tables, which text_run.py reads with
 *                  chipcheck.read_scene to work out the command tables and the calls' results the disc must leave.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef TEXT_RUN_SCENE_H
#define TEXT_RUN_SCENE_H

// The display: 320x224, VDP2 TVMD HRESO 0 and VRESO 0 (ST-058-R2, p. 17).
#define SCENE_WIDTH		320
#define SCENE_HEIGHT		224

// SCENE_CMDT_COUNT command tables after Janus's own table 0 (vdp1_vram_partitions_set): the list holds 64.
#define SCENE_CMDT_COUNT	63

// The font: the glyphs of SCENE_FIRST_POINT ('A') and the 15 characters after it, and no other. 16x12 dots of 4 bits,
// 60H bytes a glyph: each is on 20H bytes (ST-013-R3 §6.5, p. 103).
#define SCENE_GLYPH_COUNT	16
#define SCENE_FIRST_POINT	65
#define SCENE_GLYPH_WIDTH	16
#define SCENE_GLYPH_HEIGHT	12
#define SCENE_GLYPH_BYTES	0x60

// Both windows' far limit: a string deeper than it isn't added.
#define SCENE_FAR		20

// The strings, SCENE_TEXT_FIELDS numbers each: the pen's column and row, the depth, and the first of its characters in
// scene_characters and how many they are.
#define SCENE_TEXT_FIELDS	5
static const int32_t scene_texts[] = {
	50, 150, 3, 0, 4,	// the nearest first, so that the window has to sort
	16, 16, 9, 4, 10,
	16, 40, 9, 14, 4,	// a character the font hasn't, between two it has
	24, 64, 5, 18, 5,	// two lines
	992, 100, 5, 23, 6,	// 992 and 1008 are added, 1024 and 1040 refused; the next line begins at 992 again
	-1040, 130, 5, 29, 3,	// -1040 is refused, -1024 and -1008 added
	100, 180, 40, 32, 2	// past the far limit
};

// The strings' characters, one string after another: 10 is the line feed.
static const uint8_t scene_characters[] = {
	80, 79, 78, 77,
	65, 66, 67, 68, 69, 70, 71, 72, 73, 74,
	75, 32, 76, 77,
	78, 79, 10, 80, 65,
	65, 66, 67, 68, 10, 69,
	70, 71, 72,
	65, 66
};

// Before the frame's list, one of sprites until SCENE_ROOM tables are free, and then the string SCENE_ROOM_TEXT of
// scene_texts, of more glyphs than that.
#define SCENE_ROOM		4
#define SCENE_ROOM_TEXT		1

// The results, words in VDP2 VRAM at SCENE_RESULT_VRAM, which no screen shows: the magic, the glyphs' and the lookup
// table's place in VDP1 VRAM over 8, the calls refused in each window, and what the full list had, by the string and
// by the sprites: its tables and the calls refused.
#define SCENE_RESULT_VRAM	0x1000
#define SCENE_RESULT_MAGIC	0x5452

#endif /* !TEXT_RUN_SCENE_H */
