/**
 *    Name:         draw_list_work_slave.c
 *    Description:  draw_list_work_slave.h on the Saturn, over Janus's job system (cpu/job.h) and cache (cpu/cache.h)
 *    Version:      0.1.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026
 *    Author:       Sebastian Toyos
 */

#include <cpu/cache.h>
#include <cpu/dual.h>
#include <cpu/instructions.h>
#include <cpu/job.h>

#include "draw_list_work_slave.h"

// The turns of an empty loop between two looks at what the other CPU has: each look is a read or a TAS.B on the bus the
// other CPU draws through (SH7604 hardware manual, TAS.B). A choice: some 40 cycles.
#define _WAIT_TURNS	8

volatile _draw_list_work_shared_t _draw_list_work_shared __uncached;
static volatile uint8_t _lock __uncached;

bool
_draw_list_work_slave_run(void (*run)(void *))
{
	// The job system's calls are the master's alone.
	if (cpu_dual_executor_get() != CPU_MASTER) {
		return false;
	}
	if (!cpu_jobs_started()) {
		cpu_jobs_init();
	}

	const cpu_job_t job = {
		.run = run,
		.where = CPU_JOB_SLAVE
	};

	return cpu_jobs_post(&job) != CPU_JOB_NONE;
}

void
_draw_list_work_slave_wait(void)
{
	for (uint32_t k = 0; k < _WAIT_TURNS; k++) {
		cpu_instr_nop();
	}
}

void
_draw_list_work_slave_lock(void)
{
	uint32_t was_free;

	while (true) {
		__asm__ volatile ("tas.b @%1\n"
		                  "\tmovt %0"
		    : "=r" (was_free)
		    : "r" (&_lock)
		    : "t", "memory");
		if (was_free != 0) {
			return;
		}
		_draw_list_work_slave_wait();
	}
}

void
_draw_list_work_slave_unlock(void)
{
	// What was written under the lock is in memory before the lock is free: the cache writes through, and only GCC
	// could move a write past this one.
	__asm__ volatile ("" : : : "memory");
	_lock = 0;
}

void
_draw_list_work_slave_cache_purge(void)
{
	cpu_cache_purge();
}
