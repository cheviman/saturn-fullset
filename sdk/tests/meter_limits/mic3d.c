/**
 *    Name:         mic3d.c
 *    Description:  libmic3d's init inside a measured frame (#29, #415, #430): two frames of the same fields,
 *                  the second with mic3d_init() in its middle, and the figures the meter gives each, written to
 *                  Mednafen's debug port. A count of the FRT's wraps put back to 0 under the meter moves the second.
 *                  With METER_LIMITS_CONTROL the program calls cpu_perf_init() after mic3d_init(), what libmic3d's
 *                  __perf_init did before #415, when it was built with MIC3D_PERF=1 (gone since #430).
 *    Version:      0.2.1
 *    Created:      03-12-2026
 *    Modified:     22-12-2026 (0.2.1: the workarea has no z_values, #955);
 *                  03-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>

#include <cpu/perf.h>
#include <mic3d.h>
#include <perf_meter.h>

// A wrap of FRC is 19.5 ms at phi/8 in NTSC 320 mode (cpu/perf.h): twelve fields cross about ten of them, and the
// call in the middle comes after some five.
#define FRAME_FIELDS		12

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

// A frame of FRAME_FIELDS fields, with mic3d_init() in its middle when `init`, and the line of its figures.
static void
_frame_run(const char *name, bool init)
{
	perf_meter_frame_t frame;

	vdp2_tvmd_vblank_in_next_wait(1);
	perf_meter_update();
	vdp2_tvmd_vblank_in_next_wait(FRAME_FIELDS / 2);

	if (init) {
		mic3d_init(&_workarea);
#ifdef METER_LIMITS_CONTROL
		// What __perf_init did before #415.
		cpu_perf_init();
#endif
	}

	vdp2_tvmd_vblank_in_next_wait(FRAME_FIELDS / 2);
	perf_meter_update();
	perf_meter_frame_get(&frame);

	dbgio_printf("meter_limits %s fields %lu mark %lu us %lu\n", name, (unsigned long)frame.fields,
	    (unsigned long)frame.total.mark, (unsigned long)perf_meter_us_get(&frame.total));
	dbgio_flush();
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	const perf_meter_config_t config = {
		.output = PERF_METER_OUTPUT_PROGRAM
	};

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_MEDNAFEN_DEBUG);

	vdp2_sync();
	vdp2_sync_wait();

	perf_meter_init(&config);

	_frame_run("without", false);
	_frame_run("with", true);

	dbgio_printf("meter_limits done\n");
	dbgio_flush();

	for (;;) {
	}
}
