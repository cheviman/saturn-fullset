/**
 *    Name:         scenes.h
 *    Description:  The scenes of the gradation test (#308): Figure 12.4's three screens (ST-058-R2 p. 239), NBG0
 *                  over NBG1 over NBG2, NBG2 in stripes, each screen's colour calculation on in add mode, and in
 *                  each scene gradation (layer2d's gradation.h) on one screen or off. main.c draws scene
 *                  GRADATION_SCENE; gradation.py reads this file, and only this file, to work out each scene's
 *                  frame by the VDP2 manual's rules.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is fx's scenes.h's, so chipcheck.read_scene reads it: each value is one
 *    "#define SCENE_<NAME> <integer>" line and each table one "static const <type> scene_<name>[] = { ... };" of
 *    integer literals. Addresses are offsets inside their memory (VDP2 VRAM, colour RAM). Coordinates are the
 *    display's dots and lines, both ends included.
 */

#ifndef SCENES_H
#define SCENES_H

#include <stdint.h>

// The display: 320x224, non-interlaced (TVMD HRESO 0, VRESO 0, LSMD 0), colour RAM mode 0: what the gradation
// calculation needs (p. 238).
#define SCENE_TV_WIDTH 320
#define SCENE_TV_HEIGHT 224

// The back screen in one colour, its word at this VDP2 VRAM offset, at the end of bank B1. 5-bit RGB:
#define SCENE_BACK_VRAM 0x7FFFE
#define SCENE_BACK_R 4
#define SCENE_BACK_G 8
#define SCENE_BACK_B 12

// The characters: 8x8 cells of 16 colours, all of one palette (colour RAM words 0 to 15), at this offset in bank
// A0. Character k has every dot k; character 0 is transparent (dot 0, p. 57).
#define SCENE_CHAR_VRAM 0x00000
#define SCENE_CHARS 5
// The palette's RGB555 words (0BBBBBGGGGGRRRRR). Every 5-bit value is a multiple of 4, so a quarter of it (p. 238)
// is exact whatever width the chip divides at: 1 (8, 0, 0), 2 (0, 8, 0), 3 (8, 0, 4), 4 (0, 8, 12).
static const uint16_t scene_palette[] = {
	0x0000, 0x0008, 0x0100, 0x1008, 0x3100, 0x0000, 0x0000, 0x0000,
	0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000
};

// The screens, one page each in bank B0, two-word pattern names, no scroll. Screen n (NBG0, NBG1, NBG2) has
// priority scene_priority[n] and puts character scene_char_a[n] under dot x where (x / 8) % 2 is 0 and
// scene_char_b[n] where it is 1, for x < scene_right[n], and character 0 (transparent) from there on, on every
// line. NBG0 is Figure 12.4's screen A over x 0-79, NBG1 its B over x 0-159, NBG2 its C, in stripes, over the
// whole line.
#define SCENE_SCREENS 3
#define SCENE_PAGE_VRAM 0x40000
#define SCENE_PAGE_BYTES 0x4000
#define SCENE_STRIPE_DOTS 8
static const int16_t scene_priority[] = { 6, 4, 2 };
static const int16_t scene_char_a[] = { 1, 2, 3 };
static const int16_t scene_char_b[] = { 1, 2, 4 };
static const int16_t scene_right[] = { 80, 160, 320 };

// The scenes, one row each, SCENE_FIELDS fields:
//   gradation: 0 off (gradation_clear), 1 on (gradation_set).
//   screen: the screen gradation_set names, 0 NBG0, 1 NBG1, 2 NBG2 (read only with gradation 1).
#define SCENE_FIELDS 2
#define SCENE_COUNT 3
static const int16_t scene_rows[] = {
	// gradation screen
	1, 2, // 0: NBG2 shaded, Figure 12.4
	0, 2, // 1: control, gradation off
	1, 1  // 2: control, NBG1 shaded instead
};

#endif /* SCENES_H */
