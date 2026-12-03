/**
 *    Name:         main.c
 *    Description:  cpu_jobs_perf_set(true) used to call cpu_perf_init() every time, which puts the master's
 *                  count of FRC wraps back to 0, so a cpu_perf_start .. cpu_perf_stop interval on the master that
 *                  spans the call came out wrong by the wraps counted until then (#390). Now it calls
 *                  cpu_perf_init() only when cpu_perf_counting() is false. This test runs two intervals of the
 *                  same fields, one without the call in it and one with it in the middle, and prints the ticks
 *                  each got; sdk/tests/jobs_perf.py builds it as the SDK builds a program (Release, LTO), runs
 *                  it on the native emulator with --sci-out and checks the lines.
 *    Version:      0.1.0
 *    Created:      02-12-2026
 *    Modified:     02-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The control (CMakeLists.txt) is this same program with JOBS_PERF_CONTROL defined, so TEST_CALL does
 *    cpu_perf_init(), what cpu_jobs_perf_set(true) did before #390.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>
#include <cpu/job.h>
#include <cpu/perf.h>

// A wrap is 65,536 ticks, 19.5 ms at phi/8 in NTSC 320 mode (cpu/perf.h says so), so 6 fields (about 100 ms)
// cross about five wraps.
#define TEST_FIELDS		6

static cpu_perf_t _a;
static cpu_perf_t _b;

// The display on, as frt_perf's: with it off vdp2_tvmd_vblank_in_next_wait waited for no field on the native (six
// fields measured 82 ticks).
//? Whether TVSTAT's VBLANK reads 1 all the time with DISP off on the console isn't checked (#416).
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

	cpu_jobs_init();
	const bool off = cpu_jobs_perf_enabled();

	cpu_jobs_perf_set(true);
	const bool on = cpu_jobs_perf_enabled();

	vdp2_tvmd_vblank_in_next_wait(2);

	cpu_perf_clear(&_a);
	vdp2_tvmd_vblank_in_next_wait(1);
	cpu_perf_start(&_a);
	vdp2_tvmd_vblank_in_next_wait(TEST_FIELDS);
	cpu_perf_stop(&_a);

	cpu_perf_clear(&_b);
	vdp2_tvmd_vblank_in_next_wait(1);
	cpu_perf_start(&_b);
	vdp2_tvmd_vblank_in_next_wait(TEST_FIELDS / 2);
#ifdef JOBS_PERF_CONTROL
	// What cpu_jobs_perf_set(true) did before #390.
	cpu_perf_init();
#else
	cpu_jobs_perf_set(true);
#endif
	vdp2_tvmd_vblank_in_next_wait(TEST_FIELDS / 2);
	cpu_perf_stop(&_b);

	cpu_jobs_perf_set(false);
	const bool off_again = cpu_jobs_perf_enabled();

	printf("enabled %d%d%d\n", off, on, off_again);
	printf("intervals %lu %lu\n", (unsigned long)cpu_perf_ticks_get(&_a), (unsigned long)cpu_perf_ticks_get(&_b));
	printf("done\n");

	while (true) {
	}
}
