/**
 *    Name:         display.c
 *    Description:  libmic3d's display mode (#111): the VDP1's screen, its dots' shape, the rows its erase reaches
 *                  and what its frame buffer can draw, in every mode the VDP2 and VDP1 manuals allow.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdio.h>

#include "internal.h"

// TVMD (VDP2 User's Manual ST-058-R2, pp. 16-17). HRESO: bit 0 is 352 and 704 over 320 and 640, bit 1 the high
// resolution, 640 and 704, bit 2 the exclusive monitor's modes. LSMD 11B is double-density interlace, 10B
// single-density.
#define TVMD_HRESO_352		0x0001
#define TVMD_HRESO_HIGH		0x0002
#define TVMD_HRESO_EXCLUSIVE	0x0004
#define TVMD_VRESO_SHIFT	4
#define TVMD_VRESO_MASK		0x0003
#define TVMD_LSMD_MASK		0x00C0
#define TVMD_LSMD_DOUBLE	0x00C0

#define WIDTH_320		320
#define WIDTH_352		352

// VRESO's lines; 11B is not allowed (p. 17), and Janus never sets it (vdp2_tvmd_display_res_set).
#define VRESO_COUNT		3
#define VRESO_224		0
#define VRESO_240		1
#define LINES_224		224
#define LINES_240		240
#define LINES_256		256

// The V-blank erase's time (VDP1 User's Manual ST-013-R3, section 4.4, pp. 49-50). It has time for (the raster's
// dots - 200) x (the field's rasters - the rasters displayed) dots, from Table 4.4; an area takes (X3 - X1 + 1) x
// (Y3 - Y1 + 1) x 8, where X1 and X3 are EWLR's and EWRR's values: 8 dots each with 16 bits a dot, and 16 with 8
// bits (p. 47), so 640 and 704 dots take what 320 and 352 do, their width in units.
#define ERASE_RASTER_DOTS_320	1708
#define ERASE_RASTER_DOTS_352	1820
#define ERASE_RASTER_OVERHEAD	200
#define ERASE_RASTERS_NTSC	263
#define ERASE_RASTERS_PAL	313
#define ERASE_AREA_UNIT		8
//? Table 4.5's figures are "in Non-Interlace Display" (p. 50). With interlace two fields share a raster, so each has
//? half a raster less than Table 4.4's, which neither manual says: a whole one is taken off. It can only leave the
//? polygon rows the erase reaches too. Not measured on the console.
#define ERASE_INTERLACED_RASTERS 1

//? 352x224 keeps the row libmic3d always had, 182, so a program that stays there leaves the VDP1 VRAM it always did.
//? The figures above give 175 on NTSC, and none to paint on PAL: the seven rows between them may keep the last frame
//? on the console (#381).
#define ERASED_ROWS_352X224	182

// What render_orthographic_set divides by its scale (render.c): the screen's width times its width over its height,
// in units, worked out in float as it was when it was 352x224's alone (#145), so there it's the same fix16.
#define ORTHO_DIVIDEND(width, height)						\
	FIX16((width) * ((width) / (float)(height)))

// CMDPMOD (VDP1 User's Manual ST-013-R3, section 6.3, pp. 89-97): the colour mode (bits 5-3), 5 the RGB one, and
// the colour calculation (bits 2-0), whose bit 2 is Gouraud shading. CMDCTRL's command (bits 3-0): up to 3 it has a
// character. CMDCOLR of a part with none: an RGB colour has its MSB on.
#define PMOD_COLOR_MODE_SHIFT	3
#define PMOD_COLOR_MODE_MASK	0x0007
#define PMOD_COLOR_MODE_RGB	5
#define PMOD_CALCULATION_MASK	0x0007
#define PMOD_CALCULATION_GOURAUD 0x0004
#define CTRL_COMMAND_MASK	0x000F
#define CTRL_COMMAND_CHARACTER_LAST 3
#define COLR_RGB		0x8000

// The assert's message, its longest and a word in hexadecimal.
#define BYTE_DOTS_MESSAGE_SIZE	80

static const uint16_t _lines[VRESO_COUNT] = {
	LINES_224, LINES_240, LINES_256
};

static const fix16_t _ortho_dividends[VRESO_COUNT][2] = {
	{ ORTHO_DIVIDEND(WIDTH_320, LINES_224), ORTHO_DIVIDEND(WIDTH_352, LINES_224) },
	{ ORTHO_DIVIDEND(WIDTH_320, LINES_240), ORTHO_DIVIDEND(WIDTH_352, LINES_240) },
	{ ORTHO_DIVIDEND(WIDTH_320, LINES_256), ORTHO_DIVIDEND(WIDTH_352, LINES_256) }
};

static uint16_t _erased_rows_get(const display_t *display, bool interlaced);

void
__display_fill(display_t *display)
{
	const uint16_t tvmd = __display_tvmd_get();
	const uint32_t is_352 = ((tvmd & TVMD_HRESO_352) != 0) ? 1 : 0;

	uint32_t vreso;
	vreso = (tvmd >> TVMD_VRESO_SHIFT) & TVMD_VRESO_MASK;

	if (vreso >= VRESO_COUNT) {
		vreso = VRESO_224;
	}

	bool high;
	bool double_density;

	if ((tvmd & TVMD_HRESO_EXCLUSIVE) != 0) {
		// The exclusive monitor shows 480 lines, and the VDP1 draws 320x240 or 352x240 for it, 16 bits a dot, in
		// its HDTV mode (VDP1 User's Manual Table 4.2, p. 37): each pixel is drawn as a block of 4-pixel units,
		// 2 wide and 2 tall, one color per block, in both its normal and its hi-res modes (Table 1.2's notes,
		// p. 14). Its dots have the shape of a unit.
		display->hdtv = true;
		high = false;
		double_density = false;
		vreso = VRESO_240;
	} else {
		display->hdtv = false;
		high = ((tvmd & TVMD_HRESO_HIGH) != 0);
		double_density = ((tvmd & TVMD_LSMD_MASK) == TVMD_LSMD_DOUBLE);
	}

	display->tvmd = tvmd;
	display->unit_width = (is_352 != 0) ? WIDTH_352 : WIDTH_320;
	display->unit_height = _lines[vreso];
	display->byte_dots = high;

	// A dot is half as wide at 640 and 704, and half as tall in double-density interlace, whose fields draw a line
	// each of the two: the VDP1 draws only the lines of the field FBCR's DIL picks, from the same coordinates (VDP1
	// User's Manual section 4.2, p. 43, and Table 1.2, p. 14), which Janus's vdp_sync sets each field (#128). So
	// the list is one, put once, that the VDP1 reads whole for each field.
	display->width = high ? (display->unit_width * 2) : display->unit_width;
	display->height = double_density ? (display->unit_height * 2) : display->unit_height;
	display->dots_shift = (high || double_density) ? 1 : 0;

	if (high == double_density) {
		display->halved = DISPLAY_HALVED_NONE;
	} else {
		display->halved = high ? DISPLAY_HALVED_Y : DISPLAY_HALVED_X;
	}

	const uint16_t erased_rows = _erased_rows_get(display, (tvmd & TVMD_LSMD_MASK) != 0);

	display->erased_rows = double_density ? (erased_rows * 2) : erased_rows;

	display->ortho_dividend = _ortho_dividends[vreso][is_352];

	if (display->dots_shift != 0) {
		display->ortho_dividend *= 2;
	}
}

// The rows of the frame buffer, from the top, that its erase is sure to reach.
static uint16_t
_erased_rows_get(const display_t *display, bool interlaced)
{
	// The VDP1 User's Manual (section 4.4, p. 48) says HDTV mode blocks frame buffer erase/write while
	// the display is active, so only the V-blank erase is left. Janus enables it in one of three sync modes, the
	// variable interval, and libmic3d can't tell which one the program runs, so the polygon paints every row.
	if (display->hdtv) {
		return 0;
	}

	if ((display->width == WIDTH_352) && (display->height == LINES_224)) {
		return ERASED_ROWS_352X224;
	}

	const uint32_t raster_dots =
	    (display->unit_width == WIDTH_352) ? ERASE_RASTER_DOTS_352 : ERASE_RASTER_DOTS_320;

	uint32_t rasters;
	rasters = (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) ? ERASE_RASTERS_PAL : ERASE_RASTERS_NTSC;

	if (interlaced) {
		rasters -= ERASE_INTERLACED_RASTERS;
	}

	const uint32_t dots = (raster_dots - ERASE_RASTER_OVERHEAD) * (rasters - display->unit_height);
	const uint32_t rows = dots / (display->unit_width + ERASE_AREA_UNIT);

	return min(rows, (uint32_t)display->unit_height);
}

#ifdef DEBUG
// Checked at each frame's first command and not when the mode is worked out: the program can set its environment
// (vdp1_env_set) after it.
void
__display_env_check(const display_t *display)
{
	const vdp1_env_t * const env = vdp1_env_get();

	// In the rotated modes the frame buffer is 512x256 or 512x512 and the VDP2 reads it through a rotation
	// parameter (VDP1 User's Manual section 1.2, p. 15): what's on the screen, and the shape of its dots, are
	// that parameter's and not the display mode's, so there's no screen here to clip to or to centre on.
	assert((env->rotation == VDP1_ENV_ROTATION_0) &&
	    "libmic3d: a rotated frame buffer isn't drawn");
	assert((display->hdtv == (env->hdtv == VDP1_ENV_HDTV_ON)) &&
	    "libmic3d: the exclusive monitor, and no other mode, takes the VDP1's HDTV mode (VDP1 Table 4.2)");
	assert((display->hdtv || (display->byte_dots == (env->bpp == VDP1_ENV_BPP_8))) &&
	    "libmic3d: 640 and 704 dots take the 8-bit frame buffer, 320 and 352 the 16-bit one (VDP1 Table 4.2)");
}

// The VDP1 User's Manual ST-013-R3, section 6.3, p. 93, says color calculation cannot be done at 8 bits/pixel,
// and that 8 bits a dot is only selectable in color modes 0, 1, 2, 3, and 4, where only replace works and, for
// parts with no character, RGB data is prohibited (chapter 9, p. 157). The 2D layer refuses the same
// (liblayer2d's draw_list.c, #128).
//? Chapter 9 also says to set MON to 1 with 8 bits a dot, against section 6.3 (p. 97), where MON draws no colour and
//? only sets the MSB of what is there. MON stays the program's, as the 2D layer leaves it. Not measured.
void
__display_byte_dots_check(const vdp1_cmdt_t *cmdt)
{
	const uint32_t calculation = cmdt->cmd_pmod & PMOD_CALCULATION_MASK;
	const bool character = ((cmdt->cmd_ctrl & CTRL_COMMAND_MASK) <= CTRL_COMMAND_CHARACTER_LAST);
	const uint32_t color_mode = (cmdt->cmd_pmod >> PMOD_COLOR_MODE_SHIFT) & PMOD_COLOR_MODE_MASK;

	const char *what;

	if ((calculation & PMOD_CALCULATION_GOURAUD) != 0) {
		what = "Gouraud shading";
	} else if (calculation != 0) {
		what = "colour calculation";
	} else if (character && (color_mode == PMOD_COLOR_MODE_RGB)) {
		what = "the RGB colour mode";
	} else if (!character && ((cmdt->cmd_colr & COLR_RGB) != 0)) {
		what = "an RGB colour";
	} else {
		return;
	}

	char message[BYTE_DOTS_MESSAGE_SIZE];

	(void)snprintf(message, sizeof(message), "8-bit frame buffer: %s (CMDPMOD 0x%04X, CMDCOLR 0x%04X)", what,
	    cmdt->cmd_pmod, cmdt->cmd_colr);

	// What assert calls, picolibc's name for it (#48).
	__assert_func(__FILE__, __LINE__, __function_name, message);
}
#endif /* DEBUG */
