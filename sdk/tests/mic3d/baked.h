/**
 *    Name:         baked.h
 *    Description:  What baked.c and baked.py share (#957): how the room is seen, and the record the disc leaves
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef BAKED_H
#define BAKED_H

// The room twice: its light in the glTF's COLOR_0, on the left, and from a list of lamps, on the right.
#define BAKED_MODELS 2

// Turned about X and then about Y, in degrees, and seen by an orthographic camera at a dot a unit (texture_colors.h says
// the scale), each model's centre this far from the screen's.
#define BAKED_TURN_X 28
#define BAKED_TURN_Y -38
#define BAKED_SCREEN_WIDTH 320
#define BAKED_SCREEN_HEIGHT 224
#define BAKED_X 80
#define BAKED_Y 14

// Each model's characters, from here on, and its Gouraud tables after them.
#define BAKED_VRAM 0x20000
#define BAKED_VRAM_STRIDE 0x8000
#define BAKED_VRAM_GOURAUDS 0x4000

// The record, in VDP2 VRAM's bank A0, 32-bit words: BAKED_DONE, then for each model its commands and its tables, and the
// master's ticks, the slave's and the VDP1's FRT counts, each with the light and without, the least of BAKED_TIMES.
#define BAKED_RECORD_OFFSET 0x0
#define BAKED_ROW_WORDS 8
#define BAKED_TIMES 16
#define BAKED_DONE 0x42414B45UL

#endif /* !BAKED_H */
