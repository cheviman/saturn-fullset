/**
 *    Name:         cpu_job.c
 *    Description:  The job system (#49): see cpu/job.h. The master's table of posted jobs, the slave's queue, the
 *                  DSP's one job, and the hand-off between them.
 *    Version:      0.7.0
 *    Created:      29-11-2026
 *    Modified:     29-12-2026 (0.7.0: __cpu_jobs_slave_post, for the overlays' purge, #1201),
 *                  24-12-2026 (0.6.0: cpu_jobs_wait_begin and cpu_jobs_wait_end, #1003),
 *                  24-12-2026 (0.5.1: neither CPU waits on the notification's flag alone, #992),
 *                  22-12-2026 (0.5.0: what only the slave may run is handed to it at once, in a queue as long as the
 *                  table, #976), 21-12-2026 (0.4.1: the DSP is a job's until its collect is back, #949; 0.4.0: the
 *                  master's bookkeeping in two lines of its cache, no scan for a worker with nothing to take, #931),
 *                  08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/cache.h>
#include <cpu/dual.h>
#include <cpu/frt.h>
#include <cpu/job.h>
#include <cpu/map.h>
#include <cpu/perf.h>
#include <cpu/registers.h>

#include <scu/dsp.h>
#include <watch.h>

// kernel/crash/crash.c's (crash-internal.h says what it does). Declared here, and not included, because the stale
// controls build a copy of this file with the installed headers alone (tests/jobs, tests/mic3d).
extern void __crash_slave_check(void);
// cpu_dual.c's, the same way: what the slave looks at now and then while it waits with no notification (#992).
extern void __cpu_dual_slave_look_set(void (*look)(void));

// The jobs the slave holds when it is handed one another worker may run too: the one it runs and one more, so it goes
// from one to the next without waiting for the master, which hands out only between its own jobs. More would leave the
// slave with work the master, idle at the end of a batch, can't take back: the queue is the slave's alone to empty.
// A job only the slave may run is nothing the master could take back, so it doesn't wait for the depth: it is handed
// at once, however many the slave holds, and the slave has it even if the master doesn't come back here (#976).
#define SLAVE_DEPTH		2

// FTCSR's ICF (SH7604 hardware manual 11.2.5, p.301): the input capture flag cpu_dual's notifications set.
#define FTCSR_ICF		0x80
// The turns of _idle's loop from one look at the slave's count in memory to the next (#992). A choice: a turn
// is some ten instructions, so one read past the cache in about 0.1 ms is nothing on the bus the slave works through,
// and a notification that is lost costs the master that.
#define IDLE_LOOK_TURNS		256
// A job's number is the count of jobs posted before it, in 31 bits, so it is never CPU_JOB_NONE. CPU_JOBS_MAX
// divides the numbers' range, so a number's place in the table stays its remainder across the wrap.
#define ID_MASK			0x7FFFFFFFUL

static_assert((CPU_JOBS_MAX & (CPU_JOBS_MAX - 1)) == 0);
// A place in the table, and a count of its jobs, fit in a byte (_own, the slave's queue).
static_assert(CPU_JOBS_MAX <= UINT8_MAX);

typedef enum {
	JOB_PENDING,
	JOB_RUNNING,
	JOB_DONE
} job_state_t;

typedef struct {
	cpu_job_t job;
	job_state_t state;
} entry_t;

// The master's own: only the master writes these, and of them the slave reads only the job it is handed, from memory
// (_job_through), so they are in memory as any variable is. A call comes from the middle of a program's frame, with
// neither its code nor its data in the cache any more: what every call reads is together, in two lines, and a job in
// two of its own (#931).
static entry_t _entries[CPU_JOBS_MAX] __aligned(CPU_CACHE_LINE_SIZE);
static struct {
	// The oldest job still in the table, and the next job's place: free-running counts of jobs.
	uint32_t first;
	uint32_t next;
	// Every job from first to here has been taken: a search for a pending one starts here. Never before first.
	uint32_t oldest;
	// The jobs handed to the slave, and how many of them the master has seen done.
	uint32_t slave_handed;
	uint32_t slave_seen;
	// The pending jobs the DSP may run, and those only the slave may.
	uint8_t dsp_pending;
	uint8_t slave_pending;
	bool dsp_running;
	uint8_t workers;
	bool perf;
	// The place in the table of the DSP's job.
	uint8_t dsp_job;
	bool started;
	// The DSP's job has ended and its collect is running: what it calls here gives the DSP nothing.
	bool dsp_collecting;
} _own __aligned(CPU_CACHE_LINE_SIZE);

static_assert(sizeof(_own) <= (2 * CPU_CACHE_LINE_SIZE));

static uint32_t _counts[CPU_JOBS_WORKERS];
// Read and written through the cache-through partition by cpu_perf's own functions (cpu/perf.h).
static cpu_perf_t _perfs[CPU_JOBS_WORKERS];
// The hand-off's own costs (#328), the same way: the master's two on its FRT, the slave's purge on the slave's.
static cpu_perf_t _costs[CPU_JOBS_COSTS];

// What the two CPUs share, in the cache-through partition (janus.x's .uncached): every access is memory's, so
// neither cache holds a copy the other CPU has since changed. One writer each: the master writes the queue, head
// and perf; the slave writes done.
static volatile struct {
	// The slave's queue: queue[n % CPU_JOBS_MAX] is the place in the table of the n-th job handed to it. A job stays in
	// the table until the master sees it done, so the slave never holds more than the table does: the queue has a
	// place for every one, and is never full (#976).
	uint8_t queue[CPU_JOBS_MAX];
	// Jobs handed to the slave: a job and its place in the queue are in memory before head counts it.
	uint32_t head;
	// Jobs the slave has done: a job's writes are in memory before done counts it.
	uint32_t done;
	// The counters are on.
	uint32_t perf;
	// The slave's starts (#328): the slave's FRT ticks from a notification to the first job it starts, and how
	// many. The slave writes them, the master sets them to 0 with no job running.
	uint32_t start_ticks;
	uint32_t starts;
} _shared __uncached;

// The slave's own: _slave_entry was called by _slave_look, not by a notification.
static bool _slave_looked;

static void _slave_entry(void);
static void _slave_look(void);

static inline entry_t *
_entry(uint32_t number)
{
	return &_entries[number % CPU_JOBS_MAX];
}

// A job of the table as the slave reads it: through the cache-through partition, so the slave's cache never holds a
// line of the table, which the master writes again for another job.
static inline const volatile cpu_job_t *
_job_through(uint32_t place)
{
	return (const volatile cpu_job_t *)((uintptr_t)&_entries[place].job | CPU_CACHE_THROUGH);
}

// Whether the DSP may run the job: it runs a job's DSP form, so a job without one can't go to it.
static inline bool
_dsp_may(const entry_t *e)
{
	return ((e->job.where & CPU_JOB_DSP) != 0) && (e->job.dsp != NULL);
}

// Whether the slave alone may run the job, whatever workers the system uses now: cpu_jobs_workers_set may give the
// master back at any time.
static inline bool
_slave_only(const entry_t *e)
{
	return ((e->job.where & CPU_JOB_CPUS) == CPU_JOB_SLAVE) && (e->job.run != NULL) && !_dsp_may(e);
}

// Frees the table's oldest jobs that are done: after a job is.
static inline void
_table_free(void)
{
	uint32_t first = _own.first;

	while (first != _own.next && _entry(first)->state == JOB_DONE) {
		if (_own.oldest == first) {
			_own.oldest++;
		}
		first++;
	}
	_own.first = first;
}

// A job another worker did: what it wrote is not in the master's cache, which may hold those lines from before.
static void
_job_finish(uint32_t number, cpu_jobs_worker_t worker)
{
	entry_t * const e = _entry(number);

	if (e->job.out_size != 0) {
		if (_own.perf) {
			cpu_perf_start(&_costs[CPU_JOBS_COST_MASTER_PURGE]);
		}
		cpu_cache_area_purge(e->job.out, e->job.out_size);
		if (_own.perf) {
			cpu_perf_stop(&_costs[CPU_JOBS_COST_MASTER_PURGE]);
		}
	}
	e->state = JOB_DONE;
	_counts[worker]++;
}

// Marks done what the slave, whose count of jobs done is given, and the DSP have finished.
static void __noinline
_finished_mark(uint32_t done)
{
	while (_own.slave_seen != done) {
		_job_finish(_shared.queue[_own.slave_seen % CPU_JOBS_MAX], CPU_JOBS_WORKER_SLAVE);
		_own.slave_seen++;
	}

	if (_own.dsp_running && scu_dsp_program_end()) {
		entry_t * const e = _entry(_own.dsp_job);

		if (_own.perf) {
			cpu_perf_stop(&_perfs[CPU_JOBS_WORKER_DSP]);
		}
		_own.dsp_running = false;
		// Before the DSP gets another job: its data RAM is this job's until then, and so is dsp_job. collect may
		// post, or ask for a job, and _dispatch would give the DSP the next one from there (#949).
		if (e->job.dsp->collect != NULL) {
			_own.dsp_collecting = true;
			e->job.dsp->collect(e->job.arg);
			_own.dsp_collecting = false;
		}
		_job_finish(_own.dsp_job, CPU_JOBS_WORKER_DSP);
	}

	_table_free();
}

// Most calls find nothing finished, and leave before a register is saved.
static inline void
_collect(void)
{
	const uint32_t done = _shared.done;

	if (_own.slave_seen != done || _own.dsp_running) {
		_finished_mark(done);
	}
}

// A pending job goes to a worker.
static inline void
_entry_run(entry_t *e)
{
	e->state = JOB_RUNNING;
	if (_dsp_may(e)) {
		_own.dsp_pending--;
	}
}

// The oldest pending job the worker may run, marked running: its number, or _own.next for none.
static uint32_t
_take(uint8_t worker_bit)
{
	const uint32_t next = _own.next;
	uint32_t n = _own.oldest;

	while (n != next && _entry(n)->state != JOB_PENDING) {
		n++;
	}
	_own.oldest = n;

	for (; n != next; n++) {
		entry_t * const e = _entry(n);

		if (e->state != JOB_PENDING || (e->job.where & worker_bit) == 0) {
			continue;
		}
		// The DSP runs a job's DSP form, an SH-2 its function: a job without the one can't go to that worker.
		if ((worker_bit == CPU_JOB_DSP) ? (e->job.dsp == NULL) : (e->job.run == NULL)) {
			continue;
		}
		_entry_run(e);
		if (n == _own.oldest) {
			_own.oldest = n + 1;
		}
		break;
	}
	return n;
}

// The oldest pending job only the slave may run, marked running: its number. There is one (_own.slave_pending).
static uint32_t
_slave_only_take(void)
{
	uint32_t n = _own.oldest;

	while (_entry(n)->state != JOB_PENDING || !_slave_only(_entry(n))) {
		n++;
	}
	_entry_run(_entry(n));
	if (n == _own.oldest) {
		_own.oldest = n + 1;
	}
	return n;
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

	_own.dsp_job = (uint8_t)(number % CPU_JOBS_MAX);
	_own.dsp_running = true;
	if (_own.perf) {
		cpu_perf_start(&_perfs[CPU_JOBS_WORKER_DSP]);
	}
	scu_dsp_program_start();
}

static void
_slave_hand(uint32_t number)
{
	if (_slave_only(_entry(number))) {
		_own.slave_pending--;
	}

	// The job is in memory before the queue has it, the queue before head counts it, and head before the notify: the
	// cache is write-through and the CPU waits until each write is done (SH7604 hardware manual 8.4.2, p.219). The
	// table isn't volatile, and GCC moves an ordinary write past a volatile one (#391): not past this.
	__asm__ volatile ("" : : : "memory");
	_shared.queue[_own.slave_handed % CPU_JOBS_MAX] = (uint8_t)(number % CPU_JOBS_MAX);
	_own.slave_handed++;
	_shared.head = _own.slave_handed;

	cpu_dual_slave_notify();
}

// Gives the DSP and the slave what they can take. The DSP first: what it runs costs neither SH-2 anything.
static void __noinline
_pending_give(void)
{
	if (_own.dsp_pending != 0 && (_own.workers & CPU_JOB_DSP) != 0 && !_own.dsp_running &&
	    !_own.dsp_collecting) {
		_dsp_start(_take(CPU_JOB_DSP));
	}

	if ((_own.workers & CPU_JOB_SLAVE) != 0) {
		// Up to the depth, the oldest job the slave may run, whoever else may.
		while (_own.slave_handed - _own.slave_seen < SLAVE_DEPTH && _own.oldest != _own.next) {
			const uint32_t number = _take(CPU_JOB_SLAVE);

			if (number == _own.next) {
				break;
			}
			_slave_hand(number);
		}
		// Past it, only what no other worker may run, oldest first (SLAVE_DEPTH, #976). A count, as the DSP's: with
		// none, which is nearly every call, the table isn't walked (#931).
		while (_own.slave_pending != 0) {
			_slave_hand(_slave_only_take());
		}
	}
}

// What has finished, and then what can start.
static void
_dispatch(void)
{
	_collect();
	if (_own.oldest != _own.next) {
		_pending_give();
	}
}

static void
_master_run(uint32_t number)
{
	entry_t * const e = _entry(number);

	if (_own.perf) {
		cpu_perf_start(&_perfs[CPU_JOBS_WORKER_MASTER]);
	}
	e->job.run(e->job.arg);
	if (_own.perf) {
		cpu_perf_stop(&_perfs[CPU_JOBS_WORKER_MASTER]);
	}
	e->state = JOB_DONE;
	_counts[CPU_JOBS_WORKER_MASTER]++;
	_table_free();
}

// Waits until the slave may have finished a job or the DSP has ended. The slave's notification is the master's
// FRT input capture flag, on the master's own chip: watching it puts nothing on the bus the slave works through.
// The flag is cleared here, before the caller reads what the slave has done: a notification that lands between
// the two is then read as done work, not lost.
//
// A slave that fails stops this CPU with an NMI (#368, kernel/crash/crash.c), and no time is measured here: a job
// takes as long as it takes. If the program has its own NMI handler, the slave's crash comes as a notification
// too, which is checked when it is seen, and before the wait, as its flag may have been cleared already.
//
// The flag alone can't end the wait: one notification lost would stop the program for good with the job done (#992).
// What the slave has done is in memory before it notifies, so it is looked at there too, now and then.
static void
_idle(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
	uint32_t turns = IDLE_LOOK_TURNS;

	WATCH_SCOPE("cpu_jobs: a slave or DSP job");

	__crash_slave_check();

	if (_own.perf) {
		cpu_perf_start(&_costs[CPU_JOBS_COST_MASTER_WAIT]);
	}
	for (;;) {
		if ((cpu_ioregs->ftcsr & FTCSR_ICF) != 0) {
			cpu_ioregs->ftcsr &= ~FTCSR_ICF;
			break;
		}
		//? The DSP's end is polled at its control port, a read on the bus the slave works through, every
		// turn of this loop while the DSP runs. ENDI's interrupt would tell the master without it; what the
		// polling costs the slave on the console is not measured (#602: on the native the DSP takes no time, so the polling never runs).
		if (_own.dsp_running && scu_dsp_program_end()) {
			break;
		}
		if (--turns == 0) {
			turns = IDLE_LOOK_TURNS;
			if (_shared.done != _own.slave_seen) {
				break;
			}
			// A crash that came as a notification may be lost as any other.
			__crash_slave_check();
		}
	}
	if (_own.perf) {
		cpu_perf_stop(&_costs[CPU_JOBS_COST_MASTER_WAIT]);
	}
	// Checked again whatever ended the wait: a slave's crash that came as the notification (#368).
	__crash_slave_check();
}

// Whether the job is among the table's and not done yet.
static bool
_job_live(cpu_job_id_t id)
{
	const uint32_t age = ((uint32_t)id - _own.first) & ID_MASK;

	if (id == CPU_JOB_NONE || age >= ((_own.next - _own.first) & ID_MASK)) {
		return false;
	}
	return _entry((uint32_t)id)->state != JOB_DONE;
}

void
cpu_jobs_init(void)
{
	_own.first = 0;
	_own.next = 0;
	_own.oldest = 0;
	_own.workers = CPU_JOB_ANY;
	_own.slave_handed = 0;
	_own.slave_seen = 0;
	_own.dsp_pending = 0;
	_own.slave_pending = 0;
	_own.dsp_running = false;
	_own.dsp_collecting = false;
	_own.perf = false;

	_shared.head = 0;
	_shared.done = 0;
	_shared.perf = 0;

	cpu_jobs_perf_clear();

	// The master's input capture is the slave's "a job is done": taken as a flag, with no entry.
	cpu_dual_master_clear();
	cpu_dual_slave_set(_slave_entry);
	__cpu_dual_slave_look_set(_slave_look);

	_own.started = true;
}

bool
cpu_jobs_started(void)
{
	return _own.started;
}

void
cpu_jobs_workers_set(uint8_t workers)
{
	_own.workers = workers & CPU_JOB_ANY;
}

cpu_job_id_t
cpu_jobs_post(const cpu_job_t *job)
{
	assert(_own.started);
	assert((job->where & CPU_JOB_ANY) != 0);
	assert(job->run != NULL || job->dsp != NULL);

	if (_own.next - _own.first == CPU_JOBS_MAX) {
		_collect();
		if (_own.next - _own.first == CPU_JOBS_MAX) {
			return CPU_JOB_NONE;
		}
	}

	const uint32_t number = _own.next;
	entry_t * const e = _entry(number);

	e->job = *job;
	e->state = JOB_PENDING;
	if (_dsp_may(e)) {
		_own.dsp_pending++;
	}
	if (_slave_only(e)) {
		_own.slave_pending++;
	}
	_own.next++;

	_dispatch();

	return (cpu_job_id_t)(number & ID_MASK);
}

// For mm/overlay.c (#1201): a job handed to the slave at once, whatever workers the system uses now, behind what the
// slave already has. CPU_JOB_NONE with the table full, as cpu_jobs_post's. No other job is handed out here.
cpu_job_id_t
__cpu_jobs_slave_post(const cpu_job_t *job)
{
	assert(_own.started);
	assert(job->where == CPU_JOB_SLAVE && job->run != NULL && job->dsp == NULL);

	_collect();
	if (_own.next - _own.first == CPU_JOBS_MAX) {
		return CPU_JOB_NONE;
	}

	const uint32_t number = _own.next;
	entry_t * const e = _entry(number);

	e->job = *job;
	e->state = JOB_RUNNING;
	_own.slave_pending++;       // _slave_hand takes it off
	_own.next++;
	_slave_hand(number);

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
		_dispatch();
		if (!_job_live(id)) {
			return;
		}
		// Still pending and the master's to run too: nobody else has taken it, so the master does.
		entry_t * const e = _entry((uint32_t)id);
		if (e->state == JOB_PENDING && (_own.workers & e->job.where & CPU_JOB_MASTER) != 0 && e->job.run != NULL) {
			_entry_run(e);
			_master_run((uint32_t)id);
			continue;
		}
		// Nothing runs anywhere and the job is not done: no worker in use may run it.
		assert(_own.slave_handed != _own.slave_seen || _own.dsp_running);
		_idle();
	}
}

void
cpu_jobs_wait(void)
{
	for (;;) {
		_dispatch();
		if (_own.first == _own.next) {
			return;
		}
		if ((_own.workers & CPU_JOB_MASTER) != 0) {
			const uint32_t number = _take(CPU_JOB_MASTER);

			if (number != _own.next) {
				_master_run(number);
				continue;
			}
		}
		// Nothing runs anywhere and jobs are left: no worker in use may run them.
		assert(_own.slave_handed != _own.slave_seen || _own.dsp_running);
		_idle();
	}
}

void
cpu_jobs_perf_set(bool enabled)
{
	// The master's wraps counted from here, unless they are already: cpu_perf_init would put their count back to 0
	// under an interval the program is measuring (#390). The slave's at its next job (_slave_entry).
	if (enabled && !cpu_perf_counting()) {
		cpu_perf_init();
	}
	_own.perf = enabled;
	_shared.perf = enabled ? 1 : 0;
}

void
cpu_jobs_perf_clear(void)
{
	for (uint32_t w = 0; w < CPU_JOBS_WORKERS; w++) {
		cpu_perf_clear(&_perfs[w]);
		_counts[w] = 0;
	}
	for (uint32_t c = 0; c < CPU_JOBS_COSTS; c++) {
		cpu_perf_clear(&_costs[c]);
	}
	_shared.start_ticks = 0;
	_shared.starts = 0;
}

bool
cpu_jobs_perf_enabled(void)
{
	return _own.perf;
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

const cpu_perf_t *
cpu_jobs_cost_get(cpu_jobs_cost_t cost)
{
	return &_costs[cost];
}

void
cpu_jobs_wait_begin(void)
{
	if (_own.perf) {
		cpu_perf_start(&_costs[CPU_JOBS_COST_MASTER_WAIT]);
	}
}

void
cpu_jobs_wait_end(void)
{
	if (_own.perf) {
		cpu_perf_stop(&_costs[CPU_JOBS_COST_MASTER_WAIT]);
	}
}

uint32_t
cpu_jobs_slave_start_get(uint32_t *starts)
{
	if (starts != NULL) {
		*starts = _shared.starts;
	}
	return _shared.start_ticks;
}

// The slave's side: cpu_dual calls it at each notification (cpu_dual.c's polling loop). It runs every job in its
// queue, and goes back to wait once there is none.
static void
_slave_entry(void)
{
	// The notification's moment, which this CPU's FRT latched in its input capture register (SH7604 hardware
	// manual 11.2.3, p.299): read first, before another notification can latch a later one.
	const uint16_t notified = cpu_frt_input_capture_get();
	// A job _slave_look found has no such moment, and its start isn't counted.
	bool first = !_slave_looked;

	// Here and not when _slave_look ends: a slave stopped in a job never gets there.
	_slave_looked = false;

	for (;;) {
		const uint32_t done = _shared.done;

		if (done == _shared.head) {
			return;
		}

		// The job is the slave's until done counts it: only then may the master give its place to another.
		const volatile cpu_job_t * const job = _job_through(_shared.queue[done % CPU_JOBS_MAX]);
		const cpu_job_run_t run = job->run;
		void * const arg = job->arg;
		const uint32_t arg_size = job->arg_size;
		const bool perf = (_shared.perf != 0);

		if (perf) {
			// The slave's counter of FRC's wraps, set again whenever cpu_dual has started the slave again
			// (after a clock change, #238): cpu_frt_init turns its FRT's overflow interrupt off then.
			if (!cpu_perf_counting()) {
				cpu_perf_init();
			}
			// FRC counts on from the capture by 16 bits' wrap: a start is far below 2^16 ticks.
			if (first) {
				_shared.start_ticks += (uint16_t)(cpu_frt_count_get() - notified);
				_shared.starts++;
			}
			cpu_perf_start(&_perfs[CPU_JOBS_WORKER_SLAVE]);
		}
		first = false;

		// The argument block's lines: this CPU's cache can hold them from an earlier job (no snoop function,
		// SH7604 hardware manual 8.5.2 and 8.5.3, p.227).
		if (arg_size != 0) {
			if (perf) {
				cpu_perf_start(&_costs[CPU_JOBS_COST_SLAVE_PURGE]);
			}
			cpu_cache_area_purge(arg, arg_size);
			if (perf) {
				cpu_perf_stop(&_costs[CPU_JOBS_COST_SLAVE_PURGE]);
			}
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

// cpu_dual calls it now and then while the slave waits: a job handed whose notification was lost is taken here (#992).
// The notification of a job handed just now may come after this has taken it: it finds the queue empty.
static void
_slave_look(void)
{
	if (_shared.done != _shared.head) {
		_slave_looked = true;
		_slave_entry();
	}
}
