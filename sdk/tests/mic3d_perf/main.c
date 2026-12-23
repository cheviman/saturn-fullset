/**
 *    Name:         main.c
 *    Description:  libmic3d's init and a program's cpu_perf interval (#415, #430): libmic3d built with
 *                  MIC3D_PERF=1 called cpu_perf_init() in mic3d_init every time, which puts the master's count of
 *                  FRC wraps back to 0, so a cpu_perf_start .. cpu_perf_stop interval on the master that spans it
 *                  came out wrong by the wraps counted until then. #415 had it call cpu_perf_init() only when
 *                  cpu_perf_counting() is false; #430 took the MIC3D_PERF build out, and mic3d_init() doesn't
 *                  touch the master's count.
 *                  This program runs two intervals of the same fields, one with mic3d_init() in its middle, and
 *                  prints the ticks each got; sdk/tests/mic3d_perf.py builds it, runs it on the native emulator
 *                  with --sci-out and checks the lines.
 *    Version:      0.2.1
 *    Created:      03-12-2026
 *    Modified:     22-12-2026 (0.2.1: the workarea has no z_values, #955);
 *                  03-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The control (CMakeLists.txt) is this same program with MIC3D_PERF_CONTROL defined, which calls cpu_perf_init()
 *    after mic3d_init(), what __perf_init did before #415.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>
#include <mic3d.h>
#include <cpu/perf.h>

// A wrap is 65,536 ticks, 19.5 ms at phi/8 in NTSC 320 mode (cpu/perf.h), so 6 fields (about 100 ms) cross about
// five wraps, and two or three of them before the call in the middle.
#define TEST_FIELDS		6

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

static cpu_perf_t _a;
static cpu_perf_t _b;

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp2_sync();
	vdp2_sync_wait();

	cpu_perf_init();

	cpu_perf_clear(&_a);
	vdp2_tvmd_vblank_in_next_wait(1);
	cpu_perf_start(&_a);
	vdp2_tvmd_vblank_in_next_wait(TEST_FIELDS);
	cpu_perf_stop(&_a);

	cpu_perf_clear(&_b);
	vdp2_tvmd_vblank_in_next_wait(1);
	cpu_perf_start(&_b);
	vdp2_tvmd_vblank_in_next_wait(TEST_FIELDS / 2);
	mic3d_init(&_workarea);
#ifdef MIC3D_PERF_CONTROL
	// What __perf_init did before #415.
	cpu_perf_init();
#endif
	vdp2_tvmd_vblank_in_next_wait(TEST_FIELDS / 2);
	cpu_perf_stop(&_b);

	printf("intervals %lu %lu\n", (unsigned long)cpu_perf_ticks_get(&_a), (unsigned long)cpu_perf_ticks_get(&_b));
	printf("done\n");

	while (true) {
	}
}
