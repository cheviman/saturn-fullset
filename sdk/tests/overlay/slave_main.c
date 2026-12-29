/**
 *    Name:         slave_main.c
 *    Description:  sdk/tests/overlay's program for overlay_slave_purge_set() (#1201): two overlays loaded one after the
 *                  other into the same region, the slave running each one's code and reading its data, which must be the
 *                  one in. And a load with the slave busy, one in the background with the slave waiting for the master,
 *                  one with the slave out of the job system's workers, and one after overlay_unload(). Built with
 *                  OVERLAY_TEST_SLAVE_STALE it never asks for the slave's purge: the control, whose slave keeps what it
 *                  had of the overlay before.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <cd-block/read.h>
#include <cpu/cache.h>
#include <cpu/job.h>
#include <mm/overlay.h>

#include "slave_test.h"

// The turns of the busy job's loop: far longer than the 2 KB or so a load here reads, so a load that didn't wait for
// the slave returns with the job still running.
#define BUSY_TURNS		8000000UL
// The frames of a load in the background with the slave held: far more than its read takes.
#define HELD_FRAMES		120
// The most frames a load is waited for.
#define LOAD_FRAMES_MAX		600

#define COLOR_RUNNING		RGB1555(1, 0, 0, 16)
#define COLOR_PASSED		RGB1555(1, 0, 20, 0)
#define COLOR_FAILED		RGB1555(1, 20, 0, 0)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)

// What the slave's job reads of the overlay in, and what it got.
typedef struct {
	const uint32_t *table;
	uint32_t (*code)(void);
	const uint32_t *value;
	// The variable read from memory, whatever the slave's cache holds of it.
	bool fresh;
} read_arg_t;

typedef struct {
	uint32_t sum;
	uint32_t code;
	uint32_t value;
} read_out_t;

static read_arg_t _arg __aligned(16);
static read_out_t _out __aligned(16);
// Written by one CPU and read by the other: past the caches.
static volatile uint32_t _busy_done __uncached;
static volatile uint32_t _release __uncached;

static bool _failed = false;
// The next reads of the variable are from memory.
static bool _fresh = false;

static void
_check(const char *name, bool ok, uint32_t value)
{
	printf("overlay: %s %s %08lX\n", name, ok ? "PASS" : "FAIL", (unsigned long)value);
	_failed = _failed || !ok;
}

static void
_load_line(const char *name, int ret)
{
	printf("overlay: load %s %d\n", name, ret);
	_failed = _failed || (ret != 0);
}

static void
_read_job(void *arg)
{
	const read_arg_t * const read = arg;
	uint32_t sum = 0;

	for (uint32_t i = 0; i < SLAVE_TEST_WORDS; i++) {
		sum += read->table[i];
	}
	_out.sum = sum;
	_out.code = read->code();
	if (read->fresh) {
		cpu_cache_area_purge((void *)read->value, sizeof(*read->value));
	}
	_out.value = *read->value;
}

static void
_post(const cpu_job_t *job)
{
	while (cpu_jobs_post(job) == CPU_JOB_NONE) {
		cpu_jobs_wait();
	}
}

// What the slave finds of the overlay whose symbols these are.
static read_out_t
_slave_read(const uint32_t *table, uint32_t (*code)(void), const uint32_t *value)
{
	_arg = (read_arg_t){ .table = table, .code = code, .value = value, .fresh = _fresh };

	const cpu_job_t job = {
		.run = _read_job,
		.arg = &_arg,
		.arg_size = sizeof(_arg),
		.out = &_out,
		.out_size = sizeof(_out),
		.where = CPU_JOB_SLAVE
	};

	_post(&job);
	cpu_jobs_wait();

	return _out;
}

#define READ_A()	_slave_read(slave_a_table, slave_a_code, &slave_a_value)
#define READ_B()	_slave_read(slave_b_table, slave_b_code, &slave_b_value)

static void
_check_a(const char *code, const char *data)
{
	const read_out_t got = READ_A();

	_check(code, got.code == SLAVE_TEST_A_CODE, got.code);
	_check(data, got.sum == SLAVE_TEST_SUM(SLAVE_TEST_A_SEED), got.sum);
}

static void
_check_b(const char *code, const char *data)
{
	const read_out_t got = READ_B();

	_check(code, got.code == SLAVE_TEST_B_CODE, got.code);
	_check(data, got.sum == SLAVE_TEST_SUM(SLAVE_TEST_B_SEED), got.sum);
}

// A job that keeps the slave busy, and says when it ends.
static void
_busy_job(void *arg __unused)
{
	for (volatile uint32_t turn = 0; turn < BUSY_TURNS; turn++) {
	}
	_busy_done = 1;
}

// A job that keeps the slave until the master lets it go.
static void
_held_job(void *arg __unused)
{
	while (_release == 0) {
	}
}

// A frame of a load in the background: the poll's value.
static int
_frame(void)
{
	cd_read_update();

	const int ret = overlay_load_poll();

	cd_read_idle();
	vdp2_sync();
	vdp2_sync_wait();

	return ret;
}

static int
_load_background(const char *name)
{
	int ret = overlay_load_start(name, CD_READ_PRIORITY_NORMAL);

	for (uint32_t i = 0; ret == OVERLAY_BUSY && i < LOAD_FRAMES_MAX; i++) {
		ret = _frame();
	}

	return ret;
}

int
main(void)
{
	// The display on before the first wait: TVSTAT's VBLANK is valid only with TVMD's DISP set (ST-058-R2, TVSTAT).
	vdp2_sync();
	vdp2_sync_wait();

	// The reads of the slave's jobs need the system whether the purge is asked for or not.
	cpu_jobs_init();
#ifndef OVERLAY_TEST_SLAVE_STALE
	overlay_slave_purge_set(true);
#endif

	// The two overlays where the other is: else a stale line would not be read again.
	_check("same_place", ((uintptr_t)slave_a_code == (uintptr_t)slave_b_code) &&
	    ((uintptr_t)slave_a_table == (uintptr_t)slave_b_table) &&
	    ((uintptr_t)&slave_a_value == (uintptr_t)&slave_b_value), (uint32_t)(uintptr_t)slave_a_table);

	_load_line("SLAVEA", overlay_load("SLAVEA"));
	_check_a("a_code", "a_data");

	// B where A was: the slave must get B's.
	uint32_t jobs = cpu_jobs_count_get(CPU_JOBS_WORKER_SLAVE);

	_load_line("SLAVEB", overlay_load("SLAVEB"));
	// The load's own job, if it posted one, is done when it returns. None for a load of the overlay already in.
	_check("purge_jobs", cpu_jobs_count_get(CPU_JOBS_WORKER_SLAVE) - jobs == 1,
	    cpu_jobs_count_get(CPU_JOBS_WORKER_SLAVE) - jobs);
	_check_b("b_code", "b_data");
	jobs = cpu_jobs_count_get(CPU_JOBS_WORKER_SLAVE);
	_load_line("SLAVEB", overlay_load("SLAVEB"));
	_check("kept_no_job", cpu_jobs_count_get(CPU_JOBS_WORKER_SLAVE) == jobs,
	    cpu_jobs_count_get(CPU_JOBS_WORKER_SLAVE) - jobs);

	// In the background.
	_load_line("SLAVEA", _load_background("SLAVEA"));
	_check_a("bg_code", "bg_data");

	// The slave busy: the load returns once the job it was behind has ended.
	static const cpu_job_t busy = { .run = _busy_job, .where = CPU_JOB_SLAVE };

	_busy_done = 0;
	_post(&busy);
	_load_line("SLAVEB", overlay_load("SLAVEB"));
	_check("busy_waited", _busy_done == 1, _busy_done);
	cpu_jobs_wait();
	_check_b("busy_code", "busy_data");

	// The slave waiting for the master: the poll doesn't wait for it, and gives OVERLAY_BUSY until it is let go.
	static const cpu_job_t held = { .run = _held_job, .where = CPU_JOB_SLAVE };

	_release = 0;
	_post(&held);

	int ret = overlay_load_start("SLAVEA", CD_READ_PRIORITY_NORMAL);
	uint32_t busy_frames = 0;

	for (uint32_t i = 0; i < HELD_FRAMES; i++) {
		ret = (ret == OVERLAY_BUSY) ? _frame() : ret;
		busy_frames += (ret == OVERLAY_BUSY && overlay_loaded() == NULL) ? 1 : 0;
	}
	_check("held_busy", busy_frames == HELD_FRAMES, busy_frames);
	_release = 1;
	for (uint32_t i = 0; ret == OVERLAY_BUSY && i < LOAD_FRAMES_MAX; i++) {
		ret = _frame();
	}
	_load_line("SLAVEA", ret);
	cpu_jobs_wait();
	_check_a("held_code", "held_data");

	// The slave out of the job system's workers: the purge reaches it all the same.
	cpu_jobs_workers_set(CPU_JOB_MASTER);
	_load_line("SLAVEB", overlay_load("SLAVEB"));
	cpu_jobs_workers_set(CPU_JOB_ANY);
	_check_b("out_code", "out_data");

	// The same overlay after overlay_unload(): its data is the file's again, for the slave too. The slave reads what the
	// master wrote, and keeps it in its cache.
	_load_line("SLAVEA", overlay_load("SLAVEA"));
	slave_a_value = ~SLAVE_TEST_A_VALUE;
	_fresh = true;

	read_out_t got = READ_A();

	_fresh = false;

	_check("written", got.value == ~SLAVE_TEST_A_VALUE, got.value);
	overlay_unload();
	_load_line("SLAVEA", overlay_load("SLAVEA"));
	got = READ_A();
	_check("reloaded", got.value == SLAVE_TEST_A_VALUE, got.value);

	printf("overlay: end\n");
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, _failed ? COLOR_FAILED : COLOR_PASSED);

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
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();
}
