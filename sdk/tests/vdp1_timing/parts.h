/**
 *    Name:         parts.h
 *    Description:  What main.c asks of parts.c in the second VDP1 timing disc (#524): the cases, their lists, the frame
 *                  buffer each one is drawn into and the dots it left there.
 *    Version:      0.1.0
 *    Created:      18-12-2026
 *    Modified:     18-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VDP1_TIMING_PARTS_C_H
#define VDP1_TIMING_PARTS_C_H

#include <janus.h>

#include "vdp1_timing_test.h"

// This disc's own characters in VDP1 VRAM, past the ones both discs share (vdp1_timing_test.h): 64 x 64 at 4 bits a
// dot, 0x800 bytes each.
#define CHAR_CLEAR_OFFSET	0x49000
#define CHAR_END_OFFSET		0x4A000
// The shapes' count: the third disc (saturn-chevoz#296) has more.
#ifdef VT_SHAPE_SHRINK_COUNT
#define PARTS_SHAPES		VT_SHAPE_SHRINK_COUNT
#else
#define PARTS_SHAPES		VT_SHAPE_COUNT
#endif

typedef struct vt_case {
	const char *name;
	uint8_t kind;
	uint16_t count;
	uint8_t character;
	uint16_t char_side;	// 16 bits for the third disc's 256 dot character
	uint8_t shape;
	uint8_t color_mode;
	uint16_t pmod;
	uint8_t buffer;
	uint8_t window;
	uint16_t gap;
} vt_case_t;

extern const vt_case_t parts_cases[VT_CASE_COUNT];

/// The characters only this disc has.
void parts_textures_make(void);

/// The user clipping command of a case: 1 if it has one (put in *cmdt), 0 if not.
uint32_t parts_window_make(vdp1_cmdt_t *cmdt, const vt_case_t *c);

/// Drawing command i of a case.
void parts_command_make(vdp1_cmdt_t *cmdt, const vt_case_t *c, uint32_t i, rgb1555_t color);

/// TVMR's and FBCR's bits (without FCM and FCT) for a case's frame buffer.
uint16_t parts_tvmr_get(uint8_t buffer);
uint16_t parts_fbcr_get(uint8_t buffer);

/// Clears the frame buffer being drawn over the screen's 320 x 224 dots.
void parts_dots_clear(uint8_t buffer);

/// The dots of the screen's area that aren't 0 in the frame buffer being drawn.
uint32_t parts_dots_count(uint8_t buffer);

#endif /* VDP1_TIMING_PARTS_C_H */
