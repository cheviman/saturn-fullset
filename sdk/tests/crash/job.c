/**
 *    Name:         job.c
 *    Description:  A failure on the slave SH-2 inside a job (#368): the screen must say what failed and on which
 *                  SH-2, whichever way the master waits. The control is a job that takes long and ends.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Built once for each case and each wait (CMakeLists.txt). tests/crash.py reads the screen out of VDP2 and the
 *    two SCIs.
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <cpu/job.h>

#include "level.h"

#define CASE_ASSERT	0
#define CASE_ADDRESS	1
#define CASE_SLOW	2

#define WAIT_ALL	0
#define WAIT_JOB	1
// The program asks over and over, and doesn't wait in the job system.
#define WAIT_POLL	2

#if !defined(JOB_CASE) || !defined(JOB_WAIT)
#error "JOB_CASE and JOB_WAIT are set by CMakeLists.txt"
#endif

// How long the slow job takes: five seconds of V-BLANKs at 60 Hz, read from the VDP2. Anything that took a slow job for a failed
// one after a fixed time would have to wait longer than that.
#define SLOW_FIELDS	300

static volatile uint32_t _address = MISALIGNED_ADDRESS;
static volatile uint32_t _zero;

static uint32_t LEVEL
job_level_three(uint32_t value)
{
#if JOB_CASE == CASE_ASSERT
	assert(value == _zero);						// ASSERT: frame 0
#elif JOB_CASE == CASE_ADDRESS
	value += *(volatile uint32_t *)_address;			// ADDRESS: frame 0
	value ^= _zero;
#else
	vdp2_tvmd_vblank_in_next_wait(SLOW_FIELDS);
#endif
	return (value + _zero);
}

static uint32_t LEVEL
job_level_two(uint32_t value)
{
	return (job_level_three(value + 1) + _zero);			// ANY: frame 1
}

static void
job_run(void *arg)
{
	uint32_t * const out = arg;

	*out = job_level_two(1) + 1;					// ANY: frame 2
}

int
main(void)
{
	static uint32_t _out;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_puts(RUNNING_TEXT "\n");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	cpu_jobs_init();

	const cpu_job_t job = {
		.run = job_run,
		.arg = &_out,
		.arg_size = sizeof(_out),
		.out = &_out,
		.out_size = sizeof(_out),
		.where = CPU_JOB_SLAVE
	};

	const cpu_job_id_t id = cpu_jobs_post(&job);

#if JOB_WAIT == WAIT_ALL
	(void)id;
	cpu_jobs_wait();
#elif JOB_WAIT == WAIT_JOB
	cpu_jobs_job_wait(id);
#else
	while (!cpu_jobs_done(id)) {
	}
#endif

	// Only the slow job gets here: job_level_three's 2, and its caller's 1.
	printf("the job ended with %lu\n", (unsigned long)_out);

	dbgio_puts("the job ended\n");
	dbgio_flush();
	vdp2_sync();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 7));
	vdp2_tvmd_display_set();
}
