/**
 *    Name:         main.c
 *    Description:  First, with the DIVU's level as it is, a frame with points on the camera's plane, whose divisions
 *                  overflow on both CPUs, must be drawn and stop nothing (#1192). Then the DIVU handler on the slave with
 *                  two copies of libmic3d (#1168): DIVUA draws a split frame, DIVUB draws
 *                  one, the slave divides by 0 and DIVUB draws again, where its copy's assert must stop the program. Without
 *                  #1168 the slave keeps DIVUA's handler: DIVUB goes on, and DIVUA's next frame stops instead. The lines,
 *                  over the master's SCI and the screen, are mic3d_divu.py's.
 *
 *                  While no level is raised the overflows must give the saturated quotient on both CPUs, and a handler
 *                  of the program's set before mic3d_init() must still be the one (#1198). With DIVU_TEST_MASTER the
 *                  program raises the master's level before mic3d_init() instead, and a fix16_div() that overflows
 *                  must stop it on libmic3d's assert.
 *    Version:      0.2.1
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <cpu/divu.h>

#include <mm/overlay.h>

#include "divu_test.h"

#define BACK_COLOR_ADDR			VDP2_VRAM_ADDR(3, 0x01FFFE)
#define SPRITE_PRIORITY			4

// One work area for both copies: one draws at a time, and each frame starts with its mic3d_init().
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

static uint32_t _row = 1;

static void
_line(const char *what, uint32_t value)
{
	char line[64];

	snprintf(line, sizeof(line), "divu: %s %lu", what, (unsigned long)value);
	printf("%s\n", line);
	dbgio_printf("\x1b[%lu;1H%s", (unsigned long)_row, line);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
	_row = (_row % 27) + 1;
}

// The program's own overflow handler, which libmic3d must leave while the level is 0.
static volatile uint32_t _own_taken;

static void
_own_handler(void)
{
	_own_taken++;
}

// A fix16_div() that overflows: 32767 / 0.25.
static void
_overflow(void)
{
	volatile fix16_t dividend = FIX16(32767);
	volatile fix16_t divisor = FIX16(0.25);
	volatile fix16_t quotient = fix16_div(dividend, divisor);

	(void)quotient;
}

static void
_values(const char *cpu, const uint32_t values[DIVU_VALUES])
{
	static const char * const names[DIVU_VALUES] = {
		"right depth", "right x", "left depth", "left x", "front depth", "front x", "div up", "div down"
	};

	for (uint32_t i = 0; i < DIVU_VALUES; i++) {
		char what[32];

		snprintf(what, sizeof(what), "%s %s", cpu, names[i]);
		_line(what, values[i]);
	}
}

int
main(void)
{
	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	_line("load a", (uint32_t)overlay_load("DIVUA"));
#ifndef DIVU_TEST_MASTER
	_line("load b", (uint32_t)overlay_load("DIVUB"));
#endif
	_line("master level", cpu_divu_interrupt_priority_get());

#ifdef DIVU_TEST_MASTER
	cpu_divu_interrupt_priority_set(1);
	_line("front commands", diva_plane(&_workarea, false));
	// Stops here (#1198)
	_overflow();
	_line("master not stopped", 0);
#else
	uint32_t values[DIVU_VALUES];

	// Nothing has raised a level: the overflows of points on the camera's plane set OVF, on both CPUs, and the
	// frame is drawn as the one in front, a command a face (#1192)
	_line("front commands", diva_plane(&_workarea, false));
	_line("plane commands", diva_plane(&_workarea, true));
	_line("master overflowed", cpu_divu_status_get());
	_line("slave overflowed", divb_slave_overflowed());

	// The slave's ticks: more than 0, or nothing was split
	_line("plane split", diva_draw(&_workarea));
	diva_saturation_slave(values);
	_values("slave", values);
	diva_saturation(values);
	_values("master", values);

	// A handler of the program's, set at level 0 before a mic3d_init(), which must leave it: with the level raised
	// after, the overflow is its own (#1198). Set after the values above: its OVFIE ends the saturation.
	cpu_divu_ovfi_set(_own_handler);
	_line("own split", diva_draw(&_workarea));
	cpu_divu_interrupt_priority_set(1);
	_overflow();
	_line("own handler", _own_taken);
	cpu_divu_interrupt_priority_set(0);
	cpu_divu_ovfi_clear();

	// From here the slave's level is raised, so each copy sets its handler there
	_line("slave level", divb_raise());

	// The slave's ticks: more than 0, or nothing was split and no handler was set
	_line("a split", diva_draw(&_workarea));
	_line("b split", divb_draw(&_workarea));
	divb_overflow();

	// Stops here (#1168)
	_line("b not stopped", divb_draw(&_workarea));
	// Without it, stops here: the overflow went to DIVUA's handler
	_line("a not stopped", diva_draw(&_workarea));
#endif
	_line("end", 0);

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, RGB1555(1, 0, 0, 8));
	vdp2_tvmd_display_set();
}
