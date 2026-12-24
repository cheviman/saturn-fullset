/**
 *    Name:         lamps.h
 *    Description:  What lamps.c and lamps.py share (#1010): how the rooms are seen, and the record the disc leaves
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef LAMPS_H
#define LAMPS_H

// One room twice: as it was baked, on the left, and with its lamps changed, on the right.
#define LAMPS_ROOMS 2

// Turned and seen as baked.h's room.
#define LAMPS_TURN_X 28
#define LAMPS_TURN_Y -38
#define LAMPS_SCREEN_WIDTH 320
#define LAMPS_SCREEN_HEIGHT 224
#define LAMPS_X 80
#define LAMPS_Y 14

// Each room's characters and lookup tables, from here on, and the Gouraud tables of both.
#define LAMPS_VRAM 0x20000
#define LAMPS_VRAM_STRIDE 0x8000
#define LAMPS_VRAM_GOURAUDS 0x30000

// The levels the right room ends with. The torch is switched LAMPS_SWITCHES times before, off and on by turns.
#define LAMPS_LEVEL_TORCH 0
#define LAMPS_LEVEL_COLD 96
#define LAMPS_SWITCHES 16

// The record, in VDP2 VRAM's bank A0, 32-bit words: LAMPS_DONE; the words a change of the torch writes, and of the cold
// lamp; the master's ticks for each, the most of the torch's; how many of the switched frames weren't their level's; the
// right room's hash in the frame buffer lit, unlit and with the torch changed in the middle of the drawing; and then
// each table of the torch and of the cold lamp, its place and its light in a word, 0 after the last of each.
#define LAMPS_RECORD_OFFSET 0x0
#define LAMPS_RECORD_WORDS 9
#define LAMPS_TABLES_MAX 32
#define LAMPS_DONE 0x4C414D50UL

#endif /* !LAMPS_H */
