/**
 *    Name:         display.h
 *    Description:  libmic3d's display mode (#111): what it draws with in the mode the VDP2 has set, and what that
 *                  mode's frame buffer can't draw.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_DISPLAY_H_
#define _MIC3D_DISPLAY_H_

#include <stdbool.h>
#include <stdint.h>

#include <gamemath/fix16.h>

#include <vdp.h>

// TVMD's bits that make a mode (VDP2 User's Manual ST-058-R2, pp. 16-17): LSMD (7-6), VRESO (5-4) and HRESO (2-0).
#define DISPLAY_TVMD_MASK	0x00F7

// The way of the screen that has half the dots of the other for the same length, whose row of the view matrix is
// halved (render.c _view_matrix_calculate).
typedef enum display_halved {
	DISPLAY_HALVED_NONE,
	// 320 and 352 in double-density interlace: across.
	DISPLAY_HALVED_X,
	// 640 and 704 outside it: down.
	DISPLAY_HALVED_Y
} display_halved_t;

// A mode, worked out by __display_fill. A unit is a dot of the shape it has at 320 and 352 outside double-density
// interlace, whatever the mode: a program's projection is in units, so a finer mode draws the same picture with
// more dots.
typedef struct display {
	// The TVMD bits it was worked out from.
	uint16_t tvmd;
	// The VDP1's screen in its own dots, double density's two fields together, and that screen in units.
	uint16_t width;
	uint16_t height;
	uint16_t unit_width;
	uint16_t unit_height;
	// The dots in a unit the finer way, as a power of 2.
	uint8_t dots_shift;
	display_halved_t halved;
	// The rows of the screen, from the top, that the VDP1's V-blank erase is sure to reach: the clear polygon
	// paints the rest, and isn't drawn when there is none.
	uint16_t erased_rows;
	// An 8-bit frame buffer (640 and 704), and the VDP1's HDTV mode (the exclusive monitor).
	bool byte_dots;
	bool hdtv;
	// What render_orthographic_set divides by its scale, in the finer way's dots.
	fix16_t ortho_dividend;
} display_t;

// The mode bits of the TVMD the program has set (vdp2_tvmd_display_res_set), committed or not.
static inline uint16_t __always_inline
__display_tvmd_get(void)
{
	return (vdp2_regs_get()->tvmd & DISPLAY_TVMD_MASK);
}

void __display_fill(display_t *display);

#ifdef DEBUG
// Stops on an assert when the frame buffer the program set (vdp1_env_set) isn't the mode's.
void __display_env_check(const display_t *display);
// Stops on an assert that names what a command asks of an 8-bit frame buffer that it can't draw.
void __display_byte_dots_check(const vdp1_cmdt_t *cmdt);
#endif /* DEBUG */

#endif /* !_MIC3D_DISPLAY_H_ */
