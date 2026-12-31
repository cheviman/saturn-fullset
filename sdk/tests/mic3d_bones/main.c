/**
 *    Name:         main.c
 *    Description:  mic3d/bones.h on a console (#1162): each of figure.c's runs drawn by the master, and the scenes again with
 *                  both SH-2s, REPEATS times each, whose shortest is timed: from the call until the commands are linked, in
 *                  work RAM, without their copy to VDP1 VRAM. A run's commands, in the order the VDP1 would draw them, are
 *                  reduced to a number, which mic3d_bones.py compares with the PC's. The table goes to the screen, for a
 *                  console, and by the SCI. Then nearer.c's checks, whose line says how many are right.
 *    Version:      0.2.0
 *    Created:      29-12-2026
 *    Modified:     31-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>
#include <cpu/cache.h>
#include <cpu/job.h>
#include <cpu/perf.h>

#include "figure.h"

#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x1FFFE)
#define BACK_COLOUR		RGB1555(1, 0, 0, 0)
#define REPEATS			4
// The FRT counts one in eight of the CPU's clocks (cpu/perf.h)
#define TICK_CYCLES		8

enum { SLAVE, MASTER };

static figure_drawn_t _drawn;

static void
_slave_run(void *arg __unused)
{
	cpu_cache_purge();
	figure_scene_work_begin(SLAVE);
	figure_scene_work(SLAVE);
}

static void
_scene_draw(uint32_t run, uint32_t cpus)
{
	const cpu_job_t job = { .run = _slave_run, .where = CPU_JOB_SLAVE };

	figure_scene_begin(run);

	if (cpus == 1) {
		figure_scene_work_begin(SLAVE);
		figure_scene_work_begin(MASTER);
		figure_scene_work(MASTER);
	} else {
		const cpu_job_id_t id = cpu_jobs_post(&job);

		figure_scene_work_begin(MASTER);
		figure_scene_work(MASTER);
		cpu_jobs_job_wait(id);
		cpu_cache_purge();
	}

	(void)figure_scene_link();
}

static uint32_t
_faces_get(uint32_t run)
{
	return (run < RUN_SCENE) ? FIGURE_FACES : (run == RUN_SCENE) ? (GROUND_FACES + ((SCENE_POSES - 1) * FIGURE_FACES)) : GROUND_FACES;
}

static void
_run_time(uint32_t run, uint32_t cpus)
{
	uint32_t least = UINT32_MAX;

	for (uint32_t i = 0; i < REPEATS; i++) {
		static cpu_perf_t perf;

		cpu_perf_clear(&perf);
		cpu_perf_start(&perf);

		if (run < RUN_SCENE) {
			figure_alone(run);
		} else {
			_scene_draw(run, cpus);
		}

		cpu_perf_stop(&perf);

		const uint32_t ticks = cpu_perf_ticks_get(&perf);

		least = (ticks < least) ? ticks : least;
	}

	figure_drawn_get(run, &_drawn);

	const unsigned long hash = figure_hash(&_drawn), cycles = least * TICK_CYCLES;

	dbgio_printf("%2lu %lu %7lu %4lu %08lX\n", (unsigned long)run, (unsigned long)cpus, cycles, (unsigned long)_drawn.count, hash);
	printf("run %lu cpus %lu cycles %lu faces %lu commands %lu hash %08lX\n", (unsigned long)run, (unsigned long)cpus, cycles,
		(unsigned long)_faces_get(run), (unsigned long)_drawn.count, hash);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, BACK_COLOUR);
	vdp2_tvmd_display_set();
}

int
main(void)
{
	cpu_jobs_init();
	cpu_perf_init();
	figure_make();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1B[H\x1B[2J#1162 mic3d/bones.h\n\nrun CPUs cycles cmds number\n");

	for (uint32_t run = 0; run < RUNS; run++) {
		_run_time(run, 1);

		if (run >= RUN_SCENE) {
			_run_time(run, 2);
		}
	}

	uint32_t checks;
	const uint32_t right = nearer_check(&checks);

	dbgio_printf("nearer %lu of %lu\n", (unsigned long)right, (unsigned long)checks);
	printf("nearer %lu of %lu\n", (unsigned long)right, (unsigned long)checks);

	dbgio_flush();

	for (uint32_t frame = 0; true; frame++) {
		vdp2_sync();
		vdp2_sync_wait();

		// Once the table is on the screen: the check takes its last frame
		if (frame == 2) {
			printf("done\n");
		}
	}
}
