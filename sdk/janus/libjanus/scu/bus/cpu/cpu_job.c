/**
 *    Name:         cpu_job.c
 *    Description:  The job system (#49): see cpu/job.h. The master's table of posted jobs, the slave's queue, the
 *                  DSP's one job, and the hand-off between them.
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/cache.h>
#include <cpu/dual.h>
#include <cpu/job.h>
#include <cpu/map.h>
#include <cpu/perf.h>
#include <cpu/registers.h>

#include <scu/dsp.h>

// kernel/crash/crash.c's (crash-internal.h says what it does). Declared here, and not included, because the stale
// controls build a copy of this file with the installed headers alone (tests/jobs, tests/mic3d).
extern void __crash_slave_check(void);

// The jobs the slave holds at once: the one it runs and one more, so it goes from one to the next without waiting
// for the master, which hands out only between its own jobs. More would leave the slave with work the master, idle
// at the end of a batch, can't take back: the queue is the slave's alone to empty.
#define SLAVE_DEPTH		2

// FTCSR's ICF (SH7604 hardware manual 11.2.5, p.301): the input capture flag cpu_dual's notifications set.
#define FTCSR_ICF		0x80
// TIER's OVIE (11.2.4, p.300): cpu_perf_init turns this CPU's FRT overflow interrupt on to count its wraps, and
// cpu_frt_init, which cpu_dual's start of the slave runs, turns it off.
#define FRT_TIER_OVIE		0x02

// A job's number is the count of jobs posted before it, in 31 bits, so it is never CPU_JOB_NONE. CPU_JOBS_MAX
// divides the numbers' range, so a number's place in the table stays its remainder across the wrap.
#define ID_MASK			0x7FFFFFFFUL

static_assert((CPU_JOBS_MAX & (CPU_JOBS_MAX - 1)) == 0);

typedef enum {
	JOB_FREE,
	JOB_PENDING,
	JOB_RUNNING,
	JOB_DONE
} job_state_t;

typedef struct {
	cpu_job_t job;
	job_state_t state;
} entry_t;

// The master's own: only the master reads or writes these, so they are in memory as any variable is.
static entry_t _entries[CPU_JOBS_MAX];
// The oldest job still in the table, and the next job's place: free-running counts of jobs.
static uint32_t _first;
static uint32_t _next;
static uint8_t _workers;
static bool _started;
static bool _perf;
// The jobs handed to the slave, by the count of jobs handed to it when each was, and how many of them the master
// has seen done.
static uint32_t _slave_jobs[SLAVE_DEPTH];
static uint32_t _slave_handed;
static uint32_t _slave_seen;
// The DSP's job.
static bool _dsp_running;
static uint32_t _dsp_job;

static uint32_t _counts[CPU_JOBS_WORKERS];
// Read and written through the cache-through partition by cpu_perf's own functions (cpu/perf.h).
static cpu_perf_t _perfs[CPU_JOBS_WORKERS];

typedef struct {
	cpu_job_run_t run;
	void *arg;
	uint32_t arg_size;
} slave_slot_t;

// What the two CPUs share, in the cache-through partition (janus.x's .uncached): every access is memory's, so
// neither cache holds a copy the other CPU has since changed. One writer each: the master writes the slots, head
// and perf; the slave writes done.
static volatile struct {
	// The slave's queue: slot n % SLAVE_DEPTH holds the n-th job handed to it.
	slave_slot_t slots[SLAVE_DEPTH];
	// Jobs handed to the slave: a slot is written whole before head counts it.
	uint32_t head;
	// Jobs the slave has done: a job's writes are in memory before done counts it.
	uint32_t done;
	// The counters are on.
	uint32_t perf;
} _shared __uncached;

static void _slave_entry(void);

static inline entry_t *
_entry(uint32_t number)
{
	return &_entries[number % CPU_JOBS_MAX];
}

// A job another worker did: what it wrote is not in the master's cache, which may hold those lines from before.
static void
_job_finish(uint32_t number, cpu_jobs_worker_t worker)
{
	entry_t * const e = _entry(number);

	if (e->job.out_size != 0) {
		cpu_cache_area_purge(e->job.out, e->job.out_size);
	}
	e->state = JOB_DONE;
	_counts[worker]++;
}

// Marks done what the slave and the DSP have finished, and frees the table's oldest jobs that are done.
static void
_collect(void)
{
	const uint32_t done = _shared.done;

	while (_slave_seen != done) {
		_job_finish(_slave_jobs[_slave_seen % SLAVE_DEPTH], CPU_JOBS_WORKER_SLAVE);
		_slave_seen++;
	}

	if (_dsp_running && scu_dsp_program_end()) {
		entry_t * const e = _entry(_dsp_job);

		if (_perf) {
			cpu_perf_stop(&_perfs[CPU_JOBS_WORKER_DSP]);
		}
		_dsp_running = false;
		// Before the DSP gets another job: its data RAM is this job's until then.
		if (e->job.dsp->collect != NULL) {
			e->job.dsp->collect(e->job.arg);
		}
		_job_finish(_dsp_job, CPU_JOBS_WORKER_DSP);
	}

	while (_first != _next && _entry(_first)->state == JOB_DONE) {
		_entry(_first)->state = JOB_FREE;
		_first++;
	}
}

// The oldest pending job the worker may run, marked running: its number in *number. False for none.
static bool
_take(uint8_t worker_bit, uint32_t *number)
{
	for (uint32_t n = _first; n != _next; n++) {
		entry_t * const e = _entry(n);

		if (e->state != JOB_PENDING || (e->job.where & worker_bit) == 0) {
			continue;
		}
		// The DSP runs a job's DSP form, an SH-2 its function: a job without the one can't go to that worker.
		if ((worker_bit == CPU_JOB_DSP) ? (e->job.dsp == NULL) : (e->job.run == NULL)) {
			continue;
		}
		e->state = JOB_RUNNING;
		*number = n;
		return true;
	}
	return false;
}

static void
_dsp_start(uint32_t number)
{
	const cpu_job_dsp_t * const dsp = _entry(number)->job.dsp;

	if (dsp->count != 0) {
		// scu_dsp_data_write takes a pointer it only reads through.
		scu_dsp_data_write(dsp->ram_page, dsp->offset, (void *)(uintptr_t)dsp->params, dsp->count);
	}
	scu_dsp_program_pc_set(dsp->pc);

	_dsp_job = number;
	_dsp_running = true;
	if (_perf) {
		cpu_perf_start(&_perfs[CPU_JOBS_WORKER_DSP]);
	}
	scu_dsp_program_start();
}

static void
_slave_hand(uint32_t number)
{
	const entry_t * const e = _entry(number);
	volatile slave_slot_t * const slot = &_shared.slots[_slave_handed % SLAVE_DEPTH];

	slot->run = e->job.run;
	slot->arg = e->job.arg;
	slot->arg_size = e->job.arg_size;

	_slave_jobs[_slave_handed % SLAVE_DEPTH] = number;
	_slave_handed++;
	// The slot is in memory before head counts it, and head before the notify: the cache is write-through and
	// the CPU waits until each write is done (SH7604 hardware manual 8.4.2, p.219).
	_shared.head = _slave_handed;

	cpu_dual_slave_notify();
}

// Gives the DSP and the slave what they can take. The DSP first: what it runs costs neither SH-2 anything.
static void
_dispatch(void)
{
	uint32_t number;

	_collect();

	if ((_workers & CPU_JOB_DSP) != 0 && !_dsp_running && _take(CPU_JOB_DSP, &number)) {
		_dsp_start(number);
	}

	if ((_workers & CPU_JOB_SLAVE) != 0) {
		// A slot is free once the job that was in it is seen done: the slave copied it out before it ran it.
		while (_slave_handed - _slave_seen < SLAVE_DEPTH && _take(CPU_JOB_SLAVE, &number)) {
			_slave_hand(number);
		}
	}
}

static void
_master_run(uint32_t number)
{
	entry_t * const e = _entry(number);

	if (_perf) {
		cpu_perf_start(&_perfs[CPU_JOBS_WORKER_MASTER]);
	}
	e->job.run(e->job.arg);
	if (_perf) {
		cpu_perf_stop(&_perfs[CPU_JOBS_WORKER_MASTER]);
	}
	e->state = JOB_DONE;
	_counts[CPU_JOBS_WORKER_MASTER]++;
}

// Waits until the slave may have finished a job or the DSP has ended. The slave's notification is the master's
// FRT input capture flag, on the master's own chip: watching it puts nothing on the bus the slave works through.
// The flag is cleared here, before the caller reads what the slave has done: a notification that lands between
// the two is then read as done work, not lost.
//
// A slave that fails stops this CPU with an NMI (#368, kernel/crash/crash.c), and no time is measured here: a job
// takes as long as it takes. If the program has its own NMI handler, the slave's crash comes as a notification
// too, which is checked when it is seen, and before the wait, as its flag may have been cleared already.
static void
_idle(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	__crash_slave_check();

	for (;;) {
		if ((cpu_ioregs->ftcsr & FTCSR_ICF) != 0) {
			cpu_ioregs->ftcsr &= ~FTCSR_ICF;
			__crash_slave_check();
			return;
		}
		//? The DSP's end is polled at its control port, a read on the bus the slave works through, every
		// turn of this loop while the DSP runs. ENDI's interrupt would tell the master without it; what the
		// polling costs the slave on the console is not measured.
		if (_dsp_running && scu_dsp_program_end()) {
			return;
		}
	}
}

// Whether the job is among the table's and not done yet.
static bool
_job_live(cpu_job_id_t id)
{
	const uint32_t age = ((uint32_t)id - _first) & ID_MASK;

	if (id == CPU_JOB_NONE || age >= ((_next - _first) & ID_MASK)) {
		return false;
	}
	return _entry((uint32_t)id)->state != JOB_DONE;
}

void
cpu_jobs_init(void)
{
	for (uint32_t i = 0; i < CPU_JOBS_MAX; i++) {
		_entries[i].state = JOB_FREE;
	}
	_first = 0;
	_next = 0;
	_workers = CPU_JOB_ANY;
	_slave_handed = 0;
	_slave_seen = 0;
	_dsp_running = false;
	_perf = false;

	_shared.head = 0;
	_shared.done = 0;
	_shared.perf = 0;

	cpu_jobs_perf_clear();

	// The master's input capture is the slave's "a job is done": taken as a flag, with no entry.
	cpu_dual_master_clear();
	cpu_dual_slave_set(_slave_entry);

	_started = true;
}

bool
cpu_jobs_started(void)
{
	return _started;
}

void
cpu_jobs_workers_set(uint8_t workers)
{
	_workers = workers & CPU_JOB_ANY;
}

cpu_job_id_t
cpu_jobs_post(const cpu_job_t *job)
{
	assert(_started);
	assert((job->where & CPU_JOB_ANY) != 0);
	assert(job->run != NULL || job->dsp != NULL);

	if (_next - _first == CPU_JOBS_MAX) {
		_collect();
		if (_next - _first == CPU_JOBS_MAX) {
			return CPU_JOB_NONE;
		}
	}

	const uint32_t number = _next;
	entry_t * const e = _entry(number);

	e->job = *job;
	e->state = JOB_PENDING;
	_next++;

	_dispatch();

	return (cpu_job_id_t)(number & ID_MASK);
}

bool
cpu_jobs_done(cpu_job_id_t id)
{
	_dispatch();

	if (!_job_live(id)) {
		return true;
	}

	// A program that asks over and over waits here, as _idle does (#368).
	__crash_slave_check();

	return false;
}

void
cpu_jobs_job_wait(cpu_job_id_t id)
{
	for (;;) {
		uint32_t number;

		_dispatch();
		if (!_job_live(id)) {
			return;
		}
		// Still pending and the master's to run too: nobody else has taken it, so the master does.
		entry_t * const e = _entry((uint32_t)id);
		if (e->state == JOB_PENDING && (_workers & e->job.where & CPU_JOB_MASTER) != 0 && e->job.run != NULL) {
			e->state = JOB_RUNNING;
			number = (uint32_t)id;
			_master_run(number);
			continue;
		}
		// Nothing runs anywhere and the job is not done: no worker in use may run it.
		assert(_slave_handed != _slave_seen || _dsp_running);
		_idle();
	}
}

void
cpu_jobs_wait(void)
{
	for (;;) {
		uint32_t number;

		_dispatch();
		if (_first == _next) {
			return;
		}
		if ((_workers & CPU_JOB_MASTER) != 0 && _take(CPU_JOB_MASTER, &number)) {
			_master_run(number);
			continue;
		}
		// Nothing runs anywhere and jobs are left: no worker in use may run them.
		assert(_slave_handed != _slave_seen || _dsp_running);
		_idle();
	}
}

void
cpu_jobs_perf_set(bool enabled)
{
	if (enabled) {
		// The master's wraps counted from here; the slave's at its next job (_slave_entry).
		cpu_perf_init();
	}
	_perf = enabled;
	_shared.perf = enabled ? 1 : 0;
}

void
cpu_jobs_perf_clear(void)
{
	for (uint32_t w = 0; w < CPU_JOBS_WORKERS; w++) {
		cpu_perf_clear(&_perfs[w]);
		_counts[w] = 0;
	}
}

const cpu_perf_t *
cpu_jobs_perf_get(cpu_jobs_worker_t worker)
{
	return &_perfs[worker];
}

uint32_t
cpu_jobs_count_get(cpu_jobs_worker_t worker)
{
	return _counts[worker];
}

// The slave's side: cpu_dual calls it at each notification (cpu_dual.c's polling loop). It runs every job in its
// queue, and goes back to wait once there is none.
static void
_slave_entry(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	for (;;) {
		const uint32_t done = _shared.done;

		if (done == _shared.head) {
			return;
		}

		// Copied out first: once done counts this job, the master may write the slot again.
		volatile slave_slot_t * const slot = &_shared.slots[done % SLAVE_DEPTH];
		const cpu_job_run_t run = slot->run;
		void * const arg = slot->arg;
		const uint32_t arg_size = slot->arg_size;
		const bool perf = (_shared.perf != 0);

		if (perf) {
			// The slave's counter of FRC's wraps, set again whenever cpu_dual has started the slave again
			// (after a clock change, #238): its FRT's overflow interrupt is off then.
			if ((cpu_ioregs->tier & FRT_TIER_OVIE) == 0) {
				cpu_perf_init();
			}
			cpu_perf_start(&_perfs[CPU_JOBS_WORKER_SLAVE]);
		}

		// The argument block's lines: this CPU's cache can hold them from an earlier job (no snoop function,
		// SH7604 hardware manual 8.5.2 and 8.5.3, p.227).
		if (arg_size != 0) {
			cpu_cache_area_purge(arg, arg_size);
		}

		run(arg);

		if (perf) {
			cpu_perf_stop(&_perfs[CPU_JOBS_WORKER_SLAVE]);
		}

		// What the job wrote is in memory before done counts it, and done before the notify (8.4.2, p.219).
		_shared.done = done + 1;
		cpu_dual_master_notify();
	}
}
