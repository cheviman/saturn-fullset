/**
 *    Name:         vdp1_erase.c
 *    Description:  The rows of the screen the variable mode's V-blank erase is sure to reach in the display mode in
 *                  use, and the polygon that covers the rest as a list's first drawing command (#924), for libgame2d,
 *                  libmic3d and any program on vdp1_sync alone.
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Moved from libmic3d's display.c (#111, #381), which worked it out for its own clear polygon, as libgame2d did with
 *    a figure of its own (frame.c's ERASE_LINES, #593): what the blank's erase reaches is the sync's, so it is said
 *    once, here, beside vdp1_sync. vdp1.h says when a program needs it and how it uses it.
 */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include <vdp.h>

#include "vdp-internal.h"

// TVMD (VDP2 User's Manual ST-058-R2, pp. 16-17). HRESO: bit 0 is 352 and 704 over 320 and 640, bit 1 the high
// resolution, 640 and 704, bit 2 the exclusive monitor's modes. VRESO 11B is not allowed (p. 17), and Janus never sets
// it (vdp2_tvmd_display_res_set). LSMD is 00B without interlace, 10B single-density, 11B double-density.
#define TVMD_HRESO_352		0x0001
#define TVMD_HRESO_HIGH		0x0002
#define TVMD_HRESO_EXCLUSIVE	0x0004
#define TVMD_VRESO_SHIFT	4
#define TVMD_VRESO_MASK		0x0003
#define TVMD_LSMD_MASK		0x00C0
#define TVMD_LSMD_DOUBLE	0x00C0

#define WIDTH_320		320
#define WIDTH_352		352
#define VRESO_COUNT		3
#define VRESO_224		0
#define VRESO_240		1

// VRESO's lines (p. 17), and the VDP1's screen for the exclusive monitor: 240 lines (VDP1 User's Manual ST-013-R3,
// Table 4.2, p. 37), whatever the VDP2 shows.
static const uint16_t _lines[VRESO_COUNT] = {
	224, 240, 256
};

// The V-blank erase's time (VDP1 User's Manual ST-013-R3, section 4.4, pp. 49-50). It has time for (the raster's
// dots - 200) x (the field's rasters - the rasters displayed) dots, from Table 4.4; an area takes (X3 - X1 + 1) x
// (Y3 - Y1 + 1) x 8, where X1 and X3 are EWLR's and EWRR's values: 8 dots each with 16 bits a dot, and 16 with 8
// bits (p. 47), so 640 and 704 dots take what 320 and 352 do, their width in units. Table 4.5 (p. 50) lists the
// first for each mode: 58,812 dots at 320 x 224 on NTSC, 179 rows of the whole width's 41 units (sdk/tests/projection.py
// checks the formula against the table).
#define ERASE_RASTER_DOTS_320	1708
#define ERASE_RASTER_DOTS_352	1820
#define ERASE_RASTER_OVERHEAD	200
#define ERASE_RASTERS_NTSC	263
#define ERASE_RASTERS_PAL	313
#define ERASE_AREA_UNIT		8
//? Table 4.5's figures are "in Non-Interlace Display" (p. 50); with interlace a whole raster is taken off. On the
//? console (#111, #381, 08-12-2026) single-density interlace's erase fit 262 rasters in four modes (one in 263), as
//? NTSC's fields alternate; every reach was past these figures' rows, which stay as the time the manual guarantees.
#define ERASE_INTERLACED_RASTERS 1

// The screen the VDP1 draws for the display mode the program set (vdp2_tvmd_display_res_set), committed or not, in
// the list's coordinates.
typedef struct {
	// 320 or 352, and 224, 240 or 256: the mode in units, which the erase's time counts in.
	uint16_t unit_width;
	uint16_t unit_height;
	// The list's: twice as wide at 640 and 704, twice as tall in double-density interlace, whose fields draw a line
	// each of the two from the same coordinates (ST-013-R3 section 4.2, p. 43, and Table 1.2, p. 14).
	uint16_t width;
	uint16_t height;
	bool interlaced;
	bool double_density;
	// The exclusive monitor: the VDP1's HDTV mode (Table 4.2, p. 37).
	bool hdtv;
} screen_t;

static void
_screen_get(screen_t *screen)
{
	const uint16_t tvmd = _state_vdp2()->shadow_regs.tvmd;

	uint32_t vreso;
	vreso = (tvmd >> TVMD_VRESO_SHIFT) & TVMD_VRESO_MASK;

	if (vreso >= VRESO_COUNT) {
		vreso = VRESO_224;
	}

	bool high;

	if ((tvmd & TVMD_HRESO_EXCLUSIVE) != 0) {
		// Its dots are drawn in blocks of 4-pixel units, one colour a block (Table 1.2's notes, p. 14): the
		// list's screen is 320 x 240 or 352 x 240, its interlace none (ST-058-R2, TVMD LSMD, p. 17).
		screen->hdtv = true;
		high = false;
		screen->interlaced = false;
		screen->double_density = false;
		vreso = VRESO_240;
	} else {
		screen->hdtv = false;
		high = ((tvmd & TVMD_HRESO_HIGH) != 0);
		screen->interlaced = ((tvmd & TVMD_LSMD_MASK) != 0);
		screen->double_density = ((tvmd & TVMD_LSMD_MASK) == TVMD_LSMD_DOUBLE);
	}

	screen->unit_width = ((tvmd & TVMD_HRESO_352) != 0) ? WIDTH_352 : WIDTH_320;
	screen->unit_height = _lines[vreso];
	screen->width = high ? (screen->unit_width * 2) : screen->unit_width;
	screen->height = screen->double_density ? (screen->unit_height * 2) : screen->unit_height;
}

static uint16_t
_rows_get(const screen_t *screen)
{
	// HDTV mode blocks the frame buffer's erase/write while the display is active (section 4.4, p. 48), so only
	// the V-blank erase is left, and Table 4.5 has no figure for it: none is taken as reached.
	if (screen->hdtv) {
		return 0;
	}

	const uint32_t raster_dots = (screen->unit_width == WIDTH_352) ? ERASE_RASTER_DOTS_352 : ERASE_RASTER_DOTS_320;

	uint32_t rasters;
	rasters = (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) ? ERASE_RASTERS_PAL : ERASE_RASTERS_NTSC;

	if (screen->interlaced) {
		rasters -= ERASE_INTERLACED_RASTERS;
	}

	const uint32_t dots = (raster_dots - ERASE_RASTER_OVERHEAD) * (rasters - screen->unit_height);

	uint32_t rows;
	rows = dots / (screen->unit_width + ERASE_AREA_UNIT);

	if (rows > screen->unit_height) {
		rows = screen->unit_height;
	}

	// The erase's rows are the frame buffer's; in double-density interlace each holds every other row of the list's
	return (uint16_t)(screen->double_density ? (rows * 2) : rows);
}

/* #1211. The row vdp1_sync_erase_cover_set()'s polygon starts at: the first the erase doesn't reach, or the last one of
 * the screen where it reaches every row */
uint16_t
__vdp1_erase_cover_top_get(void)
{
	screen_t screen;

	_screen_get(&screen);

	const uint16_t rows = _rows_get(&screen);

	return (uint16_t)((rows < screen.height) ? rows : (screen.height - 1));
}

uint16_t
vdp1_sync_erase_rows_get(void)
{
	screen_t screen;

	_screen_get(&screen);

	return _rows_get(&screen);
}

bool
vdp1_sync_erase_cover_set(vdp1_cmdt_t *cmdt, int16_vec2_t origin)
{
	assert(cmdt != NULL);

	screen_t screen;

	_screen_get(&screen);

	const uint16_t rows = _rows_get(&screen);
	const bool cover = (rows < screen.height);

	// Where the erase reaches every row, the polygon is the last one, which the erase painted the same colour: a
	// program that draws it anyway changes nothing on the screen (libmic3d skips it, render.c's render_end).
	const uint16_t top = cover ? rows : (uint16_t)(screen.height - 1);

	const int16_t left = (int16_t)(-origin.x);
	const int16_t right = (int16_t)((screen.width - 1) - origin.x);
	const int16_t first = (int16_t)(top - origin.y);
	const int16_t last = (int16_t)((screen.height - 1) - origin.y);

	const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(left, first),
		INT16_VEC2_INITIALIZER(right, first),
		INT16_VEC2_INITIALIZER(right, last),
		INT16_VEC2_INITIALIZER(left, last)
	};

	// Pre-clipping off (CMDPMOD bit 11, ST-013-R3 section 6.3): the polygon is on the screen, from edge to edge.
	// vdp1_cmdt_draw_mode_set turns on ECD and SPD, which chapter 9 (p. 157) asks for in a part with no character.
	static const vdp1_cmdt_draw_mode_t draw_mode = {
		.pre_clipping_disable = true
	};

	// The command and its draw mode, colour and corners; the link (CMDCTRL's JP), which libmic3d makes a call, stays
	// the program's, as vdp1_cmdt_polygon_set keeps it.
	vdp1_cmdt_polygon_set(cmdt);
	vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
	// The erase's colour (EWDR, vdp1_env_set's erase_color), so the rows the polygon paints read as the rows the
	// erase did: 0000H, the default, is the word the VDP2 shows nothing for.
	//? With 8 bits a dot EWDR's two bytes are two dots, the even X's over the odd X's (section 4.4, p. 46), and a
	//? polygon has one colour word: what it paints there agrees with the erase when both bytes are the same. Not
	//? measured.
	vdp1_cmdt_color_set(cmdt, vdp1_env_get()->erase_color);
	vdp1_cmdt_vtx_set(cmdt, points);

	return cover;
}
