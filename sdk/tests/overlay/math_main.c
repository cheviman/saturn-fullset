/**
 *    Name:         math_main.c
 *    Description:  sdk/tests/overlay's programs with libjanus's gamemath in their overlays (#1172). Without
 *                  OVERLAY_TEST_TWO: loads STAGE, which draws a quad with libmic3d, and gives the CRC of the VDP1's commands, which
 *                  must be the same whether STAGE has its own libmic3d and gamemath or the program's. With OVERLAY_TEST_SINE the
 *                  resident code calls fix16_sin() too: the program must have one sine table, which STAGE uses. With
 *                  OVERLAY_TEST_TWO: loads MATHA and MATHB, which each call fix16_sin(), and the program must have one. Each load's
 *                  and check's line goes out over the master's SCI and the screen, as main.c's.
 *    Version:      0.1.1
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <janus.h>
#include <mic3d.h>

#include <mm/overlay.h>

#include "math_test.h"

// The sine of 30 degrees is a half. fix16_sin() reads a table of 1024 angles a turn with no interpolation
// (fix16_sin.inc), so it may give the entry below by up to one step of the table, 2 pi / 1024 = 0x192 in fix16_t:
// for 30 degrees entry 85, 0x7F8B.
#define SINE_30		FIX16(0.5f)
#define SINE_OFF	0x192

#ifndef OVERLAY_TEST_TWO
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
#endif

#ifdef OVERLAY_TEST_SINE
// Read at run time, so the call stays in the link.
static volatile angle_t _angle = DEG2ANGLE(30.0f);
#endif

#define COLOR_RUNNING			RGB1555(1, 0, 0, 16)
#define COLOR_PASSED			RGB1555(1, 0, 20, 0)
#define COLOR_FAILED			RGB1555(1, 20, 0, 0)
#define BACK_COLOR_ADDR			VDP2_VRAM_ADDR(3, 0x01FFFE)

static uint32_t _row = 1;
static bool _failed = false;

static void
_line(const char *line)
{
	printf("%s\n", line);
	dbgio_printf("\x1b[%lu;1H%s", (unsigned long)_row, line);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
	_row++;
}

static void
_check(const char *name, bool ok, uint32_t value)
{
	char line[64];

	snprintf(line, sizeof(line), "overlay: %s %s %08lX", name, ok ? "PASS" : "FAIL", (unsigned long)value);
	_line(line);
	_failed = _failed || !ok;
}

static int
_load(const char *name)
{
	const int ret = overlay_load(name);
	char line[64];

	snprintf(line, sizeof(line), "overlay: load %s %d", name, ret);
	_line(line);
	_failed = _failed || (ret != 0);

	return ret;
}

static bool
_is_half(fix16_t sine)
{
	return abs((int)(sine - SINE_30)) <= SINE_OFF;
}

int
main(void)
{
	vdp2_sync();
	vdp2_sync_wait();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

#ifdef OVERLAY_TEST_SINE
	const fix16_t sine = fix16_sin(_angle);

	_check("resident_sine", _is_half(sine), (uint32_t)sine);
#endif

#ifdef OVERLAY_TEST_TWO
	if (_load("MATHA") == 0) {
		const fix16_t got = matha_run();

		_check("a_sine", _is_half(got), (uint32_t)got);
	}
	if (_load("MATHB") == 0) {
		const fix16_t got = mathb_run();

		_check("b_sine", _is_half(got), (uint32_t)got);
	}
#else
	if (_load("STAGE") == 0) {
		uint32_t commands = 0;
		const uint32_t crc = stage_run(&_workarea, &commands);

		// The quad alone: render_cmdt_count_get() counts neither the clear polygon nor the list's own commands.
		_check("commands", commands == 1, commands);
		_check("picture", commands == 1, crc);
	}
#endif

	_line("overlay: end");
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, _failed ? COLOR_FAILED : COLOR_PASSED);

	while (true) {
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();
}
