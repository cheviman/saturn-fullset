/**
 *    Name:         main.c
 *    Description:  A DSP job's collect that calls the job system (#949): three DSP jobs, whose collects post the next
 *                  one after or before they read their own result, or ask for a job while the next one waits. Every
 *                  result must be its own job's and every job must be done. Leaves a record sdk/tests/jobs_collect.py
 *                  reads, and the same on the screen for a console.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>

#include <janus.h>

#include "add.h"
#include "jobs_collect.h"

#define RECORD			((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + JOBS_COLLECT_RECORD_OFFSET))
// The times a job is asked for before it counts as never done: cpu_jobs_wait would stop the control's disc on its
// assert, with no record. The DSP's program is four commands, and each asking is a call.
#define ASKS_MAX		10000

typedef enum {
	POST_AFTER_READ,
	POST_BEFORE_READ,
	ASK_BEFORE_READ,
	CASES
} collect_case_t;

static const char * const _names[CASES] = {
	"reads, posts the next",
	"posts the next, reads",
	"asks, the next waiting"
};

static collect_case_t _case;
static uint32_t _params[JOBS_COLLECT_JOBS];
static uint32_t _results[JOBS_COLLECT_JOBS];
static cpu_job_dsp_t _forms[JOBS_COLLECT_JOBS];
static cpu_job_id_t _ids[JOBS_COLLECT_JOBS];
static uint32_t _collects;

static void _collect(void *arg);

static void
_post(uint32_t n)
{
	_params[n] = JOBS_COLLECT_PARAM + n;
	_forms[n] = (cpu_job_dsp_t){
		.pc = ADD_START, .ram_page = DSP_RAM_PAGE_3, .count = 1, .params = &_params[n], .collect = _collect
	};

	const cpu_job_t job = { .arg = (void *)(uintptr_t)n, .dsp = &_forms[n], .where = CPU_JOB_DSP };

	_ids[n] = cpu_jobs_post(&job);
}

static void
_collect(void *arg)
{
	const uint32_t n = (uint32_t)(uintptr_t)arg;
	const bool last = (n == JOBS_COLLECT_JOBS - 1);

	_collects++;
	if (_case == POST_BEFORE_READ && !last) {
		_post(n + 1);
	} else if (_case == ASK_BEFORE_READ) {
		(void)cpu_jobs_done(_ids[0]);
	}
	scu_dsp_data_read(DSP_RAM_PAGE_3, 0, &_results[n], 1);
	if (_case == POST_AFTER_READ && !last) {
		_post(n + 1);
	}
}

static void
_case_run(collect_case_t which, volatile uint32_t *words)
{
	_case = which;
	_collects = 0;
	for (uint32_t n = 0; n < JOBS_COLLECT_JOBS; n++) {
		_results[n] = 0;
		_ids[n] = CPU_JOB_NONE;
	}

	// From an empty table: a case that failed leaves a job in it that is never done.
	cpu_jobs_init();
	_post(0);
	if (which == ASK_BEFORE_READ) {
		for (uint32_t n = 1; n < JOBS_COLLECT_JOBS; n++) {
			_post(n);
		}
	}

	// Asked for in turn, as a job's number is there once the collect before it has posted it.
	uint32_t done = 0;
	for (uint32_t n = 0; n < JOBS_COLLECT_JOBS; n++) {
		for (uint32_t asks = 0; asks < ASKS_MAX; asks++) {
			if (cpu_jobs_done(_ids[n]) && _ids[n] != CPU_JOB_NONE) {
				done |= 1UL << n;
				break;
			}
		}
	}

	for (uint32_t n = 0; n < JOBS_COLLECT_JOBS; n++) {
		words[n] = _results[n];
	}
	words[JOBS_COLLECT_JOBS] = done;
	words[JOBS_COLLECT_JOBS + 1] = _collects;
	words[JOBS_COLLECT_JOBS + 2] = cpu_jobs_count_get(CPU_JOBS_WORKER_DSP);
}

void
main(void)
{
	scu_dsp_program_load(add, ADD_WORDS);

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_puts("jobs_collect 0.1.0 (#949)\n\n");

	RECORD[1] = CASES;
	for (uint32_t i = 0; i < CASES; i++) {
		volatile uint32_t * const words = &RECORD[2 + (i * JOBS_COLLECT_WORDS)];

		_case_run((collect_case_t)i, words);

		bool good = (words[3] == (1UL << JOBS_COLLECT_JOBS) - 1) && (words[4] == JOBS_COLLECT_JOBS) &&
		    (words[5] == JOBS_COLLECT_JOBS);
		for (uint32_t n = 0; n < JOBS_COLLECT_JOBS; n++) {
			good = good && (words[n] == JOBS_COLLECT_PARAM + JOBS_COLLECT_ADDED + n);
		}
		dbgio_printf("%s: %s\n  %lu %lu %lu, done %lX, %lu, %lu\n", _names[i], good ? "ok" : "FAIL",
		    (unsigned long)words[0], (unsigned long)words[1], (unsigned long)words[2], (unsigned long)words[3],
		    (unsigned long)words[4], (unsigned long)words[5]);
	}
	RECORD[0] = JOBS_COLLECT_DONE;
	dbgio_puts("\ncomplete! page 1 of 1\n");

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}
