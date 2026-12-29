/**
 *    Name:         display.c
 *    Description:  libmic3d's display mode (#111): the VDP1's screen, its dots' shape, the rows its erase reaches
 *                  and what its frame buffer can draw, in every mode the VDP2 and VDP1 manuals allow.
 *    Version:      0.1.5
 *    Created:      30-11-2026
 *    Modified:     29-12-2026 (0.1.5: no words in a program linked without them, #1149); 21-12-2026 (0.1.4: the 8-bit dots' check is display.h's, inline, and its assert here, #928; 0.1.3: the
 *                  erase's rows are Janus's vdp1_sync_erase_rows_get, #924)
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

// What render_orthographic_set divides by its scale (render.c): the screen's width times its width over its height,
// in units, worked out in float as it was when it was 352x224's alone (#145), so there it's the same fix16.
#define ORTHO_DIVIDEND(width, height)						\
	FIX16((width) * ((width) / (float)(height)))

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
	display->double_density = double_density;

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

	// Janus's, for the mode the program set (#924): Table 4.5's time for the V-blank erase, in the list's rows,
	// doubled in double-density interlace, and none in the exclusive monitor's HDTV mode, where the VDP1 blocks the
	// erase while the display is active (ST-013-R3 section 4.4, p. 48) and Janus enables the blank's in one of three
	// sync modes, the variable interval, which libmic3d can't tell: so the polygon paints every row there.
	display->erased_rows = vdp1_sync_erase_rows_get();

	display->ortho_dividend = _ortho_dividends[vreso][is_352];

	if (display->dots_shift != 0) {
		display->ortho_dividend *= 2;
	}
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

// What __display_byte_dots_check found a command to ask, in the order the manual gives them.
void
__display_byte_dots_refuse(uint32_t control_mode, uint32_t color)
{
	const uint32_t calculation = control_mode & PMOD_CALCULATION_MASK;
	const bool character = (((control_mode >> 16) & CTRL_COMMAND_MASK) <= CTRL_COMMAND_CHARACTER_LAST);

	const char *what __unused;

	if ((calculation & PMOD_CALCULATION_GOURAUD) != 0) {
		what = "Gouraud shading";
	} else if (calculation != 0) {
		what = "colour calculation";
	} else if (character) {
		what = "the RGB colour mode";
	} else {
		what = "an RGB colour";
	}

	char message[BYTE_DOTS_MESSAGE_SIZE];

	__janus_assert_words((void)snprintf(message, sizeof(message), "8-bit frame buffer: %s (CMDPMOD 0x%04X, CMDCOLR 0x%04X)", what,
	    (unsigned int)(control_mode & 0xFFFF), (unsigned int)(color & 0xFFFF)));

	// What assert calls, picolibc's name for it (#48).
	__janus_assert_fail(__function_name, message);
}
#endif /* DEBUG */
