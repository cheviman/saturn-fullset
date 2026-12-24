/**
 *    Name:         job.h
 *    Description:  The job system (#49): work posted by the master and run by whichever worker is free, the master
 *                  itself, the slave SH-2 and the SCU DSP, with the caches' coherence between the two SH-2 taken
 *                  care of at the hand-off.
 *    Version:      0.3.0
 *    Created:      29-11-2026
 *    Modified:     24-12-2026 (0.3.0: a wait of the program's own, cpu_jobs_wait_begin and _end, #1003);
 *                  22-12-2026 (0.2.3: how many jobs the slave holds, and which, #976);
 *                  21-12-2026 (0.2.2: what a DSP job's collect may call, #949);
 *                  18-12-2026 (0.2.1: an example for every function, #44);
 *                  08-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_CPU_JOB_H_
#define _JANUS_CPU_JOB_H_

/// @file
/// @brief The job system: work posted by the master and run by whichever worker is free (master, slave,
/// DSP).
/// @details The master is the only one that hands out jobs; the slave has a private queue, the DSP one
/// job at a time.

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <cpu/perf.h>
#include <scu/dsp.h>

__BEGIN_DECLS

/// @defgroup CPU_JOB CPU jobs
/// @{

// How it works. The master posts jobs and is the only one that hands them out: the slave has a queue of its own
// that only the master fills and only the slave empties, and the DSP runs one job at a time, started and
// collected by the master. Nothing is written by two CPUs, so no lock is needed and none is used: the SH-2's
// TAS.B is not relied on between the two CPUs. The slave is told there is work through cpu_dual's notification
// (the FRT's input capture, cpu/dual.h), and tells the master a job is done the same way, so a waiting master
// watches a flag on its own chip and puts no traffic on the bus the slave is working through.
//
// What the slave holds. The master hands jobs out only inside a call to cpu_jobs_post, cpu_jobs_done,
// cpu_jobs_job_wait or cpu_jobs_wait, so what the slave does while the program is away from them is what it was
// handed before (#976):
//  - a job only the slave may run (where is CPU_JOB_SLAVE) is handed to it when it is posted, however many it holds:
//    a program can post all of the slave's work for the frame, go on with its own and find it done;
//  - a job another worker may run too is handed to the slave while it holds fewer than two, the one it runs and the
//    next. The third waits in the master's table for the master's next call here, which gives it to whichever is
//    free then: once in the slave's queue the master couldn't take it back at the end of a batch.
// Each kind goes in the order it was posted. Between the two there is no order: a job only the slave may run goes
// ahead of one that waits for either SH-2.
//
// The caches. Each SH-2 has its own, and neither sees what the other CPU or the DSP writes to memory (the SH-2's
// cache has no snoop function, SH7604 hardware manual 8.5.2 and 8.5.3, p.227). The job system's own state is in
// the cache-through partition. For a job's data:
//  - the job's argument block (arg, arg_size) is purged from the slave's cache before the slave runs the job;
//  - what the job writes for the master (out, out_size) is purged from the master's cache when the master sees
//    the job done by the slave or the DSP;
//  - anything else a job reads that another CPU or the DSP wrote, the job purges itself first
//    (cpu_cache_area_purge, cpu/cache.h): the job knows what it reads.
// A job reaches memory before it is counted done: the cache is write-through (8.4.2, p.219).
//
// Every call here is the master's, outside interrupt handlers. A job's function runs on the CPU that took it: on
// the slave it runs at interrupt mask 14 with the slave's own stack (IP_SLAVE_STACK_SIZE), its own thread-local
// block, its own DIVU and FRT.

/// @brief Jobs posted and not yet seen done, at most.
#define CPU_JOBS_MAX		32

/// @brief The workers a job may run on, and the workers the system uses: a bit each.
/// @{
#define CPU_JOB_MASTER		(1 << 0)
/// @brief The slave SH-2 may run the job.
#define CPU_JOB_SLAVE		(1 << 1)
/// @brief The SCU DSP may run the job.
#define CPU_JOB_DSP		(1 << 2)
/// Either SH-2.
#define CPU_JOB_CPUS		(CPU_JOB_MASTER | CPU_JOB_SLAVE)
/// Either SH-2, or the DSP for a job that has a DSP form.
#define CPU_JOB_ANY		(CPU_JOB_MASTER | CPU_JOB_SLAVE | CPU_JOB_DSP)
/// @}

/// @brief The workers, as cpu_jobs_perf_get and cpu_jobs_count_get name them.
typedef enum cpu_jobs_worker {
	/// @brief The master SH-2's time and job count.
	CPU_JOBS_WORKER_MASTER,
	/// @brief The slave SH-2's time and job count.
	CPU_JOBS_WORKER_SLAVE,
	/// @brief The SCU DSP's time and job count.
	CPU_JOBS_WORKER_DSP,
	/// @brief The number of workers, for sizing arrays.
	CPU_JOBS_WORKERS
} cpu_jobs_worker_t;

/// @brief What an SH-2 runs for a job.
typedef void (*cpu_job_run_t)(void *arg);

/// @brief How the SCU DSP runs a job: a program already loaded (scu_dsp_program_load, a satdsp program), started
/// at pc after count words of params are written to its data RAM (scu_dsp_data_write). The job is done when the
/// program ends (END or ENDI). The program fetches the job's data and leaves its results by its own DMA, or in
/// its data RAM for collect to read.
typedef struct cpu_job_dsp {
	/// Where the program starts: a label's address, from satdsp's header.
	scu_dsp_pc_t pc;
	/// The data RAM page and the offset in it the parameters go to.
	scu_dsp_ram_t ram_page;
	/// @brief The offset in the data RAM page where the parameters go.
	uint8_t offset;
	/// The parameters: count words, or 0 for none.
	uint8_t count;
	/// @brief The parameters written to data RAM, count words, or NULL when count is 0.
	const uint32_t *params;
	/// Called by the master, with the job's arg, once the program has ended and before the DSP gets another
	/// job, to read what it left in data RAM (scu_dsp_data_read); NULL for nothing. It may post jobs, the
	/// DSP's next among them, and ask for them (cpu_jobs_done): the DSP starts none until it returns. So it
	/// can't wait for its own job, for a job only the DSP runs or for every job (cpu_jobs_wait): an assert.
	cpu_job_run_t collect;
} cpu_job_dsp_t;

/// @brief A job. cpu_jobs_post copies it: the struct need not outlive the call; what arg, out and dsp point at
/// must, until the job is done.
typedef struct cpu_job {
	/// What an SH-2 runs: run(arg). NULL for a job only the DSP runs.
	cpu_job_run_t run;
	/// Its argument, and the bytes of it the slave purges from its cache before it runs the job; 0 for none.
	void *arg;
	/// @brief The bytes of the argument block the slave purges from its cache before running the job; 0 for
	/// none.
	uint32_t arg_size;
	/// What the job writes, purged from the master's cache when the slave or the DSP did the job; 0 for none.
	void *out;
	/// @brief The bytes the job writes, purged from the master's cache when the slave or the DSP did it; 0
	/// for none.
	uint32_t out_size;
	/// How the DSP runs it, or NULL for a job only an SH-2 runs.
	const cpu_job_dsp_t *dsp;
	/// The workers that may run it (CPU_JOB_*): the first free one of them takes it. CPU_JOB_SLAVE alone hands it to
	/// the slave at its post, behind what the slave already has; with another worker in it, the slave is handed it
	/// only while it holds fewer than two jobs, and otherwise it waits for the master's next call here.
	uint8_t where;
} cpu_job_t;

/// @brief A posted job's number, for cpu_jobs_done and cpu_jobs_job_wait.
typedef int32_t cpu_job_id_t;

/// @brief What cpu_jobs_post returns when CPU_JOBS_MAX jobs are posted and not done.
#define CPU_JOB_NONE		(-1)

/// @brief Starts the job system: no job posted, every worker in use, the counters off.
///
/// @details It takes cpu_dual's two entries (cpu_dual_slave_set and cpu_dual_master_clear): a program that uses
/// the job system gives its slave work through it, and sets no master entry. Call it again after anything else
/// has set them. The slave must be in polling mode (CPU_DUAL_ENTRY_POLLING), as Janus starts it.
///
/// ### Example
/// @code{.c}
/// cpu_jobs_init();
/// @endcode
void cpu_jobs_init(void);

/// @brief Whether cpu_jobs_init has been called: a library that posts jobs starts the system only if the program
/// has not (libmic3d's split, render_cpus_set).
/// @return true when cpu_jobs_init has been called, false otherwise.
///
/// ### Example
/// @code{.c}
/// if (!cpu_jobs_started())
/// 	cpu_jobs_init();
/// @endcode
bool cpu_jobs_started(void);

/// @brief The workers the system hands jobs to (CPU_JOB_*). The master always runs jobs in cpu_jobs_wait; without
/// CPU_JOB_MASTER it runs none. Changes nothing of the jobs already handed out.
/// @param workers Bitmask of CPU_JOB_* values; masked to CPU_JOB_ANY.
///
/// ### Example
/// @code{.c}
/// cpu_jobs_workers_set(CPU_JOB_MASTER | CPU_JOB_SLAVE);
/// @endcode
void cpu_jobs_workers_set(uint8_t workers);

/// @brief Posts a job, and hands out what can be handed out.
///
/// @details A job only the slave may run (where is CPU_JOB_SLAVE) is the slave's when this returns, if the slave is
/// among the workers in use (cpu_jobs_workers_set): the slave runs its jobs one after another, in the order they were
/// posted, with no other call from the master. One that another worker may run too can wait for the master's next
/// call.
///
/// @returns The job's number, or CPU_JOB_NONE when CPU_JOBS_MAX jobs wait: cpu_jobs_wait first.
/// @param job The job to post; copied, so it need not outlive the call.
///
/// ### Example
/// @code{.c}
/// static void scale(void *arg)
/// {
/// 	// the job's work, on the CPU the system gives it
/// }
///
/// static void start(void)
/// {
/// 	static uint32_t params[4];
/// 	const cpu_job_t job = {
/// 		.run = scale, .arg = params, .arg_size = sizeof params, .where = CPU_JOB_CPUS
/// 	};
/// 	if (cpu_jobs_post(&job) == CPU_JOB_NONE) {
/// 		cpu_jobs_wait(); // the table is full: the jobs posted so far first
/// 	}
/// }
/// @endcode
cpu_job_id_t cpu_jobs_post(const cpu_job_t *job);

/// @brief Whether the job is done. Hands out what can be handed out, so calling it keeps the workers fed.
/// @param id A job's number from cpu_jobs_post.
/// @return true when the job is done, false while it is still pending.
///
/// ### Example
/// @code{.c}
/// static void scale(void *arg)
/// {
/// }
///
/// static void start(void)
/// {
/// 	const cpu_job_t job = { .run = scale, .where = CPU_JOB_SLAVE };
/// 	const cpu_job_id_t id = cpu_jobs_post(&job);
/// 	while ((id != CPU_JOB_NONE) && !cpu_jobs_done(id)) {
/// 	}
/// }
/// @endcode
bool cpu_jobs_done(cpu_job_id_t id);

/// @brief Waits until the job is done, handing jobs out meanwhile; the master runs none here.
/// @param id A job's number from cpu_jobs_post.
///
/// ### Example
/// @code{.c}
/// static void scale(void *arg)
/// {
/// }
///
/// static void start(void)
/// {
/// 	const cpu_job_t job = { .run = scale, .where = CPU_JOB_SLAVE };
/// 	const cpu_job_id_t id = cpu_jobs_post(&job);
/// 	if (id != CPU_JOB_NONE) {
/// 		cpu_jobs_job_wait(id);
/// 	}
/// }
/// @endcode
void cpu_jobs_job_wait(cpu_job_id_t id);

/// @brief Runs jobs on the master and hands them out until every posted job is done.
///
/// @details A job that no worker in use may run stops the program (an assert): nothing would ever take it.
///
/// ### Example
/// @code{.c}
/// cpu_jobs_wait();
/// @endcode
void cpu_jobs_wait(void);

/// @brief Turns each worker's time counter on or off. On, every job is timed: the SH-2 that runs it on its own
/// FRT (cpu/perf.h), the DSP by the master's FRT from the program's start to the master seeing its end.
///
/// @details Turning it on calls cpu_perf_init on each CPU whose wraps aren't counted yet (cpu_perf_counting; the
/// slave at its next job), which takes that CPU's FRT overflow interrupt. A CPU whose wraps are counted keeps its
/// count, and an interval cpu_perf_start began on it stays right (#390). cpu_jobs_init turns them off.
/// @param enabled true to turn the counters on, false to turn them off.
///
/// ### Example
/// @code{.c}
/// cpu_jobs_perf_set(true);
/// @endcode
void cpu_jobs_perf_set(bool enabled);

/// @brief Whether the workers' time counters are on: cpu_jobs_perf_set's last value since cpu_jobs_init (#390).
/// @return true when the counters are on, false when off.
///
/// ### Example
/// @code{.c}
/// bool on = cpu_jobs_perf_enabled();
/// @endcode
bool cpu_jobs_perf_enabled(void);

/// @brief Sets every worker's time and count of jobs to 0. With no job running.
///
/// ### Example
/// @code{.c}
/// cpu_jobs_perf_clear();
/// @endcode
void cpu_jobs_perf_clear(void);

/// @brief A worker's time running jobs since cpu_jobs_perf_clear, for cpu_perf_ticks_get and cpu_perf_us_get.
/// @param worker Which worker's time to read.
/// @return Pointer to the worker's cpu_perf_t, valid until the next clear.
///
/// ### Example
/// @code{.c}
/// const cpu_perf_t *slave = cpu_jobs_perf_get(CPU_JOBS_WORKER_SLAVE);
/// @endcode
const cpu_perf_t *cpu_jobs_perf_get(cpu_jobs_worker_t worker);

/// @brief The jobs a worker has done since cpu_jobs_perf_clear.
/// @param worker Which worker's job count to read.
/// @return The number of jobs the worker has done since the last clear.
///
/// ### Example
/// @code{.c}
/// uint32_t done = cpu_jobs_count_get(CPU_JOBS_WORKER_DSP);
/// @endcode
uint32_t cpu_jobs_count_get(cpu_jobs_worker_t worker);

/// @brief What the hand-off itself costs, as cpu_jobs_cost_get names it (#328): the time around the jobs, not in them.
typedef enum cpu_jobs_cost {
	/// The master waiting for the slave or the DSP: no job of its own left to run and the workers' not done
	/// (cpu_jobs_wait, cpu_jobs_job_wait), on the master's FRT, and the program's own waits for a job that is still
	/// running (cpu_jobs_wait_begin).
	CPU_JOBS_COST_MASTER_WAIT,
	/// The master purging from its cache what a job the slave or the DSP did wrote (the job's out), on its FRT.
	CPU_JOBS_COST_MASTER_PURGE,
	/// The slave purging a job's argument block from its cache before it runs it, on the slave's FRT.
	CPU_JOBS_COST_SLAVE_PURGE,
	/// @brief The number of hand-off costs.
	CPU_JOBS_COSTS
} cpu_jobs_cost_t;

/// @brief A hand-off cost's time since cpu_jobs_perf_clear, counted while the counters are on (cpu_jobs_perf_set),
/// for cpu_perf_ticks_get and cpu_perf_us_get.
/// @param cost Which hand-off cost to read.
/// @return Pointer to the cost's cpu_perf_t, valid until the next clear.
///
/// ### Example
/// @code{.c}
/// const cpu_perf_t *cost = cpu_jobs_cost_get(CPU_JOBS_COST_MASTER_WAIT);
/// uint32_t ticks = cpu_perf_ticks_get(cost);
/// @endcode
const cpu_perf_t *cpu_jobs_cost_get(cpu_jobs_cost_t cost);

/// @brief Counts the master's time from here to cpu_jobs_wait_end in CPU_JOBS_COST_MASTER_WAIT, while the counters
/// are on.
///
/// @details For a wait the job system can't see: the master waiting for a part of a job that goes on running, by a
/// word the two CPUs share, as libmic3d waits for the slave's points of a mesh before its faces (#1003). Without it
/// that time reads as the master's own work. Master only, and not around cpu_jobs_wait or cpu_jobs_job_wait, which
/// count theirs.
///
/// ### Example
/// @code{.c}
/// extern volatile uint32_t half_done; // Through the cache: the slave's job sets it halfway
///
/// if (half_done == 0) {
/// 	cpu_jobs_wait_begin();
/// 	while (half_done == 0) {
/// 	}
/// 	cpu_jobs_wait_end();
/// }
/// @endcode
void cpu_jobs_wait_begin(void);

/// @brief Ends what cpu_jobs_wait_begin began. Master only.
///
/// ### Example
/// @code{.c}
/// cpu_jobs_wait_begin();
/// cpu_jobs_wait_end();
/// @endcode
void cpu_jobs_wait_end(void);

/// @brief The slave's start: from the master's notification to the slave starting the first job it finds, in the
/// slave's FRT ticks, summed since cpu_jobs_perf_clear while the counters are on. The notification is the slave's
/// FRT input capture (cpu/dual.h), so its moment is the capture register's, latched by the slave's own hardware.
///
/// @details A notification that comes while the slave is still running jobs leaves the next start counted from
/// that one: what the slave's queue waited is in the figure.
///
/// @param[out] starts The starts counted, or NULL.
/// @returns The ticks.
///
/// ### Example
/// @code{.c}
/// uint32_t starts;
/// uint32_t ticks = cpu_jobs_slave_start_get(&starts);
/// @endcode
uint32_t cpu_jobs_slave_start_get(uint32_t *starts);

/// @}

__END_DECLS

#endif /* !_JANUS_CPU_JOB_H_ */
