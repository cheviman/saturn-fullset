/**
 *    Name:         fade.h
 *    Description:  The fade sample's numbers (#69), read by main.c and by make_expected.py, which parses these
 *                  #define lines: one place for both.
 *    Version:      0.1.1
 *    Created:      27-11-2026
 *    Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
 *                  27-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef FADE_H
#define FADE_H

// The display: 320 x 224 (VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224).
#define FADE_WIDTH 320
#define FADE_HEIGHT 224

// NBG0's colour and the quads' colour, RGB555 channels (0 to 31): every channel of the blend has something to
// show, the quads' red and green over none of the NBG's, the NBG's blue under none of the quads'.
#define FADE_NBG_R 0
#define FADE_NBG_G 0
#define FADE_NBG_B 24
#define FADE_QUAD_R 31
#define FADE_QUAD_G 31
#define FADE_QUAD_B 0
// The back screen's colour: NBG0 covers the display, so it shows nowhere, and a frame where it does fails.
#define FADE_BACK_R 31
#define FADE_BACK_G 0
#define FADE_BACK_B 31

// The eight quads, one a step: quad k from x = LEFT + k * (W + GAP), y = TOP, W x H dots.
#define FADE_STEPS 8
#define FADE_QUAD_LEFT 16
#define FADE_QUAD_TOP 64
#define FADE_QUAD_W 32
#define FADE_QUAD_GAP 4
#define FADE_QUAD_H 96

// Quad k takes sprite colour calculation ratio register k, which holds FIRST - STEP * k: 28 down to 0, from
// mostly the NBG to the quad (32 steps of 5 bits, ST-058-R2 p. 234).
#define FADE_RATIO_FIRST 28
#define FADE_RATIO_STEP 4

// The quads' priority number over NBG0's, so a quad is the top image and NBG0 the second (pp. 224, 234).
#define FADE_SPRITE_PRIORITY 6
#define FADE_NBG_PRIORITY 1

// The frame checked: an SDK disc's program starts near frame 855, so later than that, with room.
#define FADE_FRAMES 1380

#endif /* !FADE_H */
