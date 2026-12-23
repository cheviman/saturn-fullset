/**
 *    Name:         clear_rows.c
 *    Description:  A disc for the console (#111, #381): whether any row of the screen keeps the frame before, in the
 *                  display mode of its row of scene.h's scene_mode_cases (MIC3D_MODE_CASE). A bar the whole height of
 *                  the screen moves a few dots every frame, so a row that the VDP1's erase and libmic3d's clear
 *                  polygon both miss shows the bar where it was too, a comb of them. The marks on the left are a
 *                  ruler: one every 8 rows from row 0, a longer one every 32. It runs in the variable interval, whose
 *                  erase is the V-blank's, but in double-density interlace, which takes the automatic one (VDP1
 *                  User's Manual ST-013-R3, 4.2, p. 43). There each field draws its own lines a step after the
 *                  other, so two bars are right, one on the even lines and one on the odd ones. The emulators erase
 *                  the whole frame buffer at once, so they never show more.
 *                  The probe discs (#381) change libmic3d's clear polygon, to show what the polygon covers. With
 *                  CLEAR_PROBE_ERASE_ONLY it draws nothing, so the rows past the erase's reach keep their buffer's
 *                  bars and fill with white: the ruler reads where the erase stops. With CLEAR_PROBE_ECD_SPD_OFF it has
 *                  ECD and SPD off: libmic3d's has them on, as vdp1_cmdt_draw_mode_set sets them in a command with
 *                  no character and chapter 9 asks, and the console ran that one.
 *    Version:      0.2.2
 *    Created:      01-12-2026
 *    Modified:     22-12-2026 (0.2.2: the workarea has no z_values, #955);
 *                  08-12-2026
 *                  14-12-2026 (0.2.1: the colour RAM modes by vdp2/cram.h's names, #760)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "scene.h"
#include "mode.h"

#ifndef MIC3D_MODE_CASE
#error "MIC3D_MODE_CASE: the row of scene.h's scene_mode_cases this disc draws in"
#endif

// The back screen's colour word, the last word of bank B1, as main.c's.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define SPRITE_PRIORITY 6

// CMDPMOD with ECD and SPD on, as a part with no character needs (VDP1 User's Manual ST-013-R3, chapter 9, p. 157).
#define POLYGON_PMOD 0x00C0
// White: an RGB word or, with 8 bits a dot, this entry of colour RAM.
#define WHITE_RGB 0xFFFF
#define WHITE_CODE 1

// The bar and the ruler, in units: dots as wide as 320's and 352's.
#define BAR_WIDTH 8
#define BAR_STEP 24
#define MARK_ROWS 8
#define MARK_ROWS_LONG 32
#define MARK_WIDTH 8
#define MARK_WIDTH_LONG 16
// Every command's depth, a view-space z.
#define DEPTH_Z -100
#define SORT_LIST_COUNT 32

// The clear polygon's command table: render.c's ORDER_CLEAR_POLYGON_INDEX. libmic3d writes it at mic3d_init and when
// the display mode changes, and this disc sets its mode before mic3d_init, so what a probe writes after it stays.
#define CLEAR_POLYGON_TABLE 2

// Either probe; without one the disc is the one the console ran, byte for byte.
#if defined(CLEAR_PROBE_ERASE_ONLY) || defined(CLEAR_PROBE_ECD_SPD_OFF)
#define CLEAR_PROBE
#endif

static workarea_mic3d_depth_values_t _depth_values;
static workarea_mic3d_screen_points_t _screen_points;
static workarea_mic3d_sort_singles_t _sort_singles;
static workarea_mic3d_cmdts_t _cmdts;
static workarea_mic3d_render_matrices_t _render_matrices;
static workarea_mic3d_light_matrices_t _light_matrices;
static workarea_mic3d_colors_t _colors;
static workarea_mic3d_work_t _work;

static workarea_mic3d_t _workarea = {
	.depth_values = &_depth_values,
	.screen_points = &_screen_points,
	.sort_singles = &_sort_singles,
	.cmdts = &_cmdts,
	.render_matrices = &_render_matrices,
	.light_matrices = &_light_matrices,
	.colors = &_colors,
	.work = &_work
};

static sort_list_t _sort_lists[SORT_LIST_COUNT];

static void _box_insert(int16_t x, int16_t y, int16_t width, int16_t height);
#if defined(CLEAR_PROBE)
static void _clear_probe(uint16_t height);
#endif

void
user_init(void)
{
	mode_set(MIC3D_MODE_CASE);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 8));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	mode_env_set(MIC3D_MODE_CASE);

	// Colour RAM mode 1, 2048 RGB555 colours.
	vdp2_cram_mode_set(VDP2_CRAM_MODE_1);
	((volatile uint16_t *)VDP2_CRAM_ADDR(0))[WHITE_CODE] = WHITE_RGB;

	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	render_sort_depth_set(_sort_lists, SORT_LIST_COUNT);

	if (!mode_double(MIC3D_MODE_CASE)) {
		vdp1_sync_interval_set(-1);
	}

	uint16_t width;
	uint16_t height;

	vdp2_tvmd_display_res_get(&width, &height);

#if defined(CLEAR_PROBE)
	_clear_probe(height);
#endif

	const int16_t unit = mode_byte(MIC3D_MODE_CASE) ? 2 : 1;
	const int16_t half_width = width / 2;
	const int16_t half_height = height / 2;

	uint32_t bar = 0;

	while (true) {
		_box_insert(bar - half_width, -half_height, BAR_WIDTH * unit, height);

		for (int16_t row = 0; row < (int16_t)height; row += MARK_ROWS) {
			_box_insert(-half_width, row - half_height,
			    (((row % MARK_ROWS_LONG) == 0) ? MARK_WIDTH_LONG : MARK_WIDTH) * unit, 1);
		}

		render_end();

		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();

		bar += BAR_STEP * unit;
		if (bar >= width) {
			bar -= width;
		}
	}
}

#if defined(CLEAR_PROBE)
// The probe discs' change to the clear polygon (#381), written to its command table once, after mic3d_init.
static void
_clear_probe(uint16_t height)
{
	vdp1_cmdt_t * const clear = (vdp1_cmdt_t *)VDP1_CMD_TABLE(CLEAR_POLYGON_TABLE, 0);

#if defined(CLEAR_PROBE_ERASE_ONLY)
	// Every corner on the row below the screen's last one, out of the system clip, so the polygon is still called
	// as before and draws no dot: libmic3d's y are from the screen's centre.
	for (uint32_t k = 0; k < 4; k++) {
		clear->cmd_vertices[k].y = height / 2;
	}
#endif

#if defined(CLEAR_PROBE_ECD_SPD_OFF)
	clear->cmd_pmod &= ~POLYGON_PMOD;
#endif

	(void)clear;
	(void)height;
}
#endif

// A white box, from its upper left, in libmic3d's coordinates: the screen's centre is the origin.
static void
_box_insert(int16_t x, int16_t y, int16_t width, int16_t height)
{
	vdp1_cmdt_t cmdt = {
		.cmd_ctrl = VDP1_CMDT_POLYGON,
		.cmd_pmod = POLYGON_PMOD,
		.cmd_colr = mode_byte(MIC3D_MODE_CASE) ? WHITE_CODE : WHITE_RGB
	};

	cmdt.cmd_vertices[0].x = x;
	cmdt.cmd_vertices[0].y = y;
	cmdt.cmd_vertices[1].x = x + width - 1;
	cmdt.cmd_vertices[1].y = y;
	cmdt.cmd_vertices[2].x = x + width - 1;
	cmdt.cmd_vertices[2].y = y + height - 1;
	cmdt.cmd_vertices[3].x = x;
	cmdt.cmd_vertices[3].y = y + height - 1;

	render_cmdt_nocheck_insert(&cmdt, fix16_int32_from(DEPTH_Z));
}
