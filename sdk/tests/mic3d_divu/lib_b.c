/**
 *    Name:         lib_b.c
 *    Description:  sdk/tests/mic3d_divu's overlay DIVUB (#1168): a split frame with its copy of libmic3d, the second of the two,
 *                  and the division by 0 on the slave that its assert must see.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <cpu/divu.h>
#include <cpu/job.h>

#include "divu_test.h"
#include "frame.h"

// Any level above the 14 the job system's slave runs its jobs at with polling, so the interrupt is taken in the job.
#define DIVU_LEVEL		15

// The level the slave had, written by the slave's job and read through the cache-through partition.
static uint32_t _level_before;

static void
_raise(void *arg)
{
	(void)arg;

	// Janus and libmic3d leave the DIVU's level as the chip has it: 0 after a reset (SH7604 5.3.1), never taken.
	*(volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_level_before) = cpu_divu_interrupt_priority_get();

	// OVF is still set from the divisions that overflowed at level 0
	cpu_divu_ovfi_clear();
	cpu_divu_interrupt_priority_set(DIVU_LEVEL);
}

static void
_overflow(void *arg)
{
	(void)arg;

	// A divisor of 0 is an overflow (SH7604 10.3.3); reading the quotient waits for the division to end.
	cpu_divu_32_32_set(1, 0);
	(void)cpu_divu_quotient_get();
}

// The slave's OVF, written by its job and read through the cache-through partition.
static uint32_t _overflowed;

static void
_status(void *arg)
{
	(void)arg;

	*(volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_overflowed) = cpu_divu_status_get();
}

uint32_t
divb_slave_overflowed(void)
{
	const cpu_job_t job = {
		.run = _status,
		.where = CPU_JOB_SLAVE
	};

	cpu_jobs_job_wait(cpu_jobs_post(&job));

	return *(volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_overflowed);
}

uint32_t
divb_draw(workarea_mic3d_t *workarea)
{
	return _frame_draw(workarea);
}

uint32_t
divb_raise(void)
{
	const cpu_job_t job = {
		.run = _raise,
		.where = CPU_JOB_SLAVE
	};

	cpu_jobs_job_wait(cpu_jobs_post(&job));

	return *(volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_level_before);
}

void
divb_overflow(void)
{
	const cpu_job_t job = {
		.run = _overflow,
		.where = CPU_JOB_SLAVE
	};

	cpu_jobs_job_wait(cpu_jobs_post(&job));
}
