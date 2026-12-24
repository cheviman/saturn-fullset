/**
 *    Name:         optimize.h
 *    Description:  What optimize.c and optimize.py share (#699): the poses, where each is on the screen, and the record the
 *                  disc leaves
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef OPTIMIZE_H
#define OPTIMIZE_H

// The same model twice: a command a face of its quads, and from its triangles, paired and merged.
#define OPTIMIZE_MODELS 2
// Each pose, a turn about X and then about Y in degrees, is a column; each model a row.
#define OPTIMIZE_POSES 4
#define OPTIMIZE_TURNS { { 24, 33 }, { -31, 141 }, { 47, 222 }, { -12, 305 } }

// The orthographic camera at a dot a unit (texture_colors.h says the scale), so the two rows are drawn the same dot for dot.
#define OPTIMIZE_SCREEN_WIDTH 320
#define OPTIMIZE_SCREEN_HEIGHT 224
#define OPTIMIZE_FIRST_X -120
#define OPTIMIZE_STRIDE_X 80
#define OPTIMIZE_FIRST_Y -36
#define OPTIMIZE_STRIDE_Y 84
// The box of dots round each, which holds the model in any pose.
#define OPTIMIZE_BOX_WIDTH 80
#define OPTIMIZE_BOX_HEIGHT 84

// Each model's characters, from here on.
#define OPTIMIZE_VRAM 0x20000
#define OPTIMIZE_VRAM_STRIDE 0x4000

// The record, in VDP2 VRAM's bank A0, 32-bit words: OPTIMIZE_DONE, then for each model the commands of its four poses, the
// master's FRT counts to transform them and make the list, and the VDP1's to draw it, the least of OPTIMIZE_TIMES.
#define OPTIMIZE_RECORD_OFFSET 0x0
#define OPTIMIZE_ROW_WORDS 3
#define OPTIMIZE_TIMES 16
#define OPTIMIZE_DONE 0x4F505449UL

#endif /* !OPTIMIZE_H */
