/**
 *    Name:         cc_ratio.h
 *    Description:  The colour calculation ratio sweep's numbers (#169), read by main.c and by cc_ratio.py, which
 *                  parses these #define lines (plain integers only): one place for both.
 *
 *                  The question: which blend the console makes of a ratio register value n (0 to 31). Two
 *                  readings, each drawn on screen beside every patch as a reference strip:
 *                  - MANUAL: ST-058-R2's ratio table (Color Calculation Ratio Register, pp. 243-244) lists
 *                    00000 as top : second = 31 : 1, 01111 as 16 : 16 and 11111 as 0 : 32, so n gives
 *                    (31 - n) : (n + 1) in 32nds. Ratio 0 never shows the top image whole.
 *                  - NATIVE: the native emulator (emu-native-core 0fffe49, unchanged by #274), as htmlsaturn and
 *                    titan.c: 6-bit alpha ((31 - n) << 1) + 1, 8-bit alpha (alpha6 << 2) + 3 = 255 - 8n, each
 *                    term truncated in 255ths (Vdp2::colorCalc); ratio 0 is alpha6 3FH, the top image as it is.
 *                  A third reading, (32 - n) : n in 32nds, lands within one level of NATIVE everywhere: only a
 *                  capture tells it apart.
 *
 *                  The colours are colour RAM mode 2 (RGB 8 bits each, ST-058-R2 3.4, p. 42), so the top
 *                  images and the strips are exact 8-bit values and no 5-to-8-bit widening enters the blend
 *                  except the back screen's, which is 5 bits (7.2, p. 175) widened by three 0 bits (p. 42).
 *
 *                  What each reading predicts, every channel (the patches are grey):
 *                    row A: top 255 over the back screen at 0
 *                      n      0      1      15     16     30     31
 *                      MANUAL 247.03 239.06 127.50 119.53 7.97   0.00
 *                      NATIVE 255    247    135    127    15     7
 *                    row B: top 0 over the back screen at 31 (248)
 *                      n      0      1      15     16     30     31
 *                      MANUAL 7.75   15.50  124.00 131.75 240.25 248.00
 *                      NATIVE 0      7      116    124    233    241
 *                  The two readings sit one ratio step (about 8 levels) apart on every patch, in opposite
 *                  directions in rows A and B. The strips show MANUAL rounded to the nearest level.
 *    Version:      0.1.1
 *    Created:      29-11-2026
 *    Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
 *                  29-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CC_RATIO_H
#define CC_RATIO_H

// The display: 320 x 224 (VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224), non-interlaced.
#define CC_RATIO_WIDTH 320
#define CC_RATIO_HEIGHT 224

// The ratio register's range (5 bits, p. 243) and its steps (32nds, p. 234).
#define CC_RATIO_MAX 31
#define CC_RATIO_STEPS 32

// The layer sweep: NBG0 to NBG2, one column each, each its own ratio register (CCRNA, CCRNB, p. 243); NBG3
// draws the strips, the greys and the marker with no colour calculation. Three registers for six ratios: two
// pages, shown CC_RATIO_PAGE_FRAMES frames each in turn.
#define CC_RATIO_PAGES 2
#define CC_RATIO_PAGE_FRAMES 600
#define CC_RATIO_LAYERS 3
#define CC_RATIO_PAGE0_NBG0 0
#define CC_RATIO_PAGE0_NBG1 1
#define CC_RATIO_PAGE0_NBG2 15
#define CC_RATIO_PAGE1_NBG0 16
#define CC_RATIO_PAGE1_NBG1 30
#define CC_RATIO_PAGE1_NBG2 31

// The sprite sweep: six columns, sprite ratio registers 0 to 5 (CCRSA to CCRSC, p. 210), all on screen at once.
#define CC_RATIO_SPRITES 6
#define CC_RATIO_SPRITE0 0
#define CC_RATIO_SPRITE1 1
#define CC_RATIO_SPRITE2 15
#define CC_RATIO_SPRITE3 16
#define CC_RATIO_SPRITE4 30
#define CC_RATIO_SPRITE5 31

// The top images (8-bit grey, colour RAM mode 2) and the back screen under them, the second image (5-bit grey,
// one colour a line, Figure 7.5, p. 176): row A white over black, row B black over white. The back screen's
// 5 bits widen to 8 by three 0 bits (p. 42).
#define CC_RATIO_ROWS 2
#define CC_RATIO_TOP_A 255
#define CC_RATIO_TOP_B 0
#define CC_RATIO_BACK5_A 0
#define CC_RATIO_BACK5_B 31
#define CC_RATIO_BACK_WIDEN_SHIFT 3

// A column: the MANUAL strip, the patch, the NATIVE strip, left to right; every x and y a multiple of 8, the
// cell side, so the layer patches and every strip are whole cells.
#define CC_RATIO_STRIP_W 8
#define CC_RATIO_PATCH_W 24
#define CC_RATIO_COLUMN_W 40
#define CC_RATIO_ROW_H 32

// Where the columns and rows are: layer columns from LAYER_LEFT every LAYER_PITCH, sprite columns from
// SPRITE_LEFT every SPRITE_PITCH; rows A and B of each sweep at their y.
#define CC_RATIO_LAYER_LEFT 32
#define CC_RATIO_LAYER_PITCH 96
#define CC_RATIO_LAYER_A_Y 24
#define CC_RATIO_LAYER_B_Y 64
#define CC_RATIO_SPRITE_LEFT 24
#define CC_RATIO_SPRITE_PITCH 48
#define CC_RATIO_SPRITE_A_Y 112
#define CC_RATIO_SPRITE_B_Y 152

// The white balance row: four greys drawn as they are (no colour calculation), from WB_LEFT every WB_PITCH,
// COLUMN_W wide.
#define CC_RATIO_WB_LEFT 32
#define CC_RATIO_WB_PITCH 72
#define CC_RATIO_WB_Y 192
#define CC_RATIO_WB_H 24
#define CC_RATIO_WB_COUNT 4
#define CC_RATIO_WB0 0
#define CC_RATIO_WB1 128
#define CC_RATIO_WB2 248
#define CC_RATIO_WB3 255

// The page marker: page + 1 white squares in the top left corner, the others black.
#define CC_RATIO_MARK_X 8
#define CC_RATIO_MARK_Y 8
#define CC_RATIO_MARK_SIDE 8
#define CC_RATIO_MARK_PITCH 16

// The frames cc_ratio.py reads on the native: an SDK disc's program starts near frame 855 (BIOS 1.00a), so
// the first is past that, and the second a page later.
#define CC_RATIO_FRAMES_FIRST 1480
#define CC_RATIO_FRAMES_SECOND 2080

#endif /* !CC_RATIO_H */
