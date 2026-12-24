/**
 *    Name:         reduce.h
 *    Description:  What reduce.c and reduce.py share (#1015): how the models are seen, and the record the disc leaves
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef REDUCE_H
#define REDUCE_H

// LEVEL_FACES' counts and LEVEL_ERROR, as CMakeLists.txt has them.
#define REDUCE_LEVELS 4
#define REDUCE_ERROR 2

// The page: for each level but the first, the model at the size where that level takes its place, whole above and by
// render_levels_xform below. A dot a unit, and the model's scale gives the size.
#define REDUCE_SCREEN_WIDTH 320
#define REDUCE_SCREEN_HEIGHT 224
#define REDUCE_PAIRS (REDUCE_LEVELS - 1)
#define REDUCE_FIRST_X -92
#define REDUCE_STRIDE_X 100
#define REDUCE_FIRST_Y -20
#define REDUCE_STRIDE_Y 84
// The box of the screen round each one, wide and high.
#define REDUCE_BOX 80
#define REDUCE_TURN_X 28
#define REDUCE_TURN_Y 35

#define REDUCE_VRAM_CHARACTERS 0x20000
#define REDUCE_VRAM_GOURAUDS 0x30000

// The record, in VDP2 VRAM's bank A0, 32-bit words: REDUCE_DONE, and the model's radius, fix16; then a row a level, of
// REDUCE_ROW_WORDS: its fewest dots, its faces and its points; the level render_levels_pick gives half a dot over where
// it takes its place and half a dot under it (for the first, REDUCE_LEVELS twice); and, drawn alone, the commands of its
// list and the master's ticks. And the attributes of every level's faces, two words each: CMDCTRL and CMDPMOD, CMDCOLR
// and the character's place, 0xFFFF for a face with none.
#define REDUCE_RECORD_OFFSET 0x0
#define REDUCE_RECORD_WORDS 2
#define REDUCE_ROW_WORDS 7
#define REDUCE_DONE 0x52454455UL

#endif /* !REDUCE_H */
