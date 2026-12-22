/**
 *    Name:         main.c
 *    Description:  The job system's test disc (#49): does jobs.h's workload a step at a time, each step three ways
 *                  (the master alone, the master and the slave, the two and the SCU DSP) in the order jobs.h's
 *                  rows give, through Janus's job system (cpu/job.h), and writes each way's time, each worker's
 *                  jobs and time, and the hash of what was left to VDP2 VRAM, which jobs.py reads; the pages show
 *                  the same for a console. After the steps, what the slave runs while the master is away from the
 *                  job system (#976).
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     22-12-2026 (0.2.0: what the slave does with the master away, #976), 17-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>

#include <janus.h>

#include "jobs.h"
#include "transform.h"

// The back screen's colour word, the last word of bank B1 (tests/mic3d's BACK_VRAM).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + JOBS_RECORD_OFFSET))

// The pages, as frt_perf's: 8 s at 60 Hz, so a photo can be taken at any time.
#define PAGE_FIELDS		480
#define PAGES			4
// A page of steps: this many, from row STEP_ROW.
#define PAGE_STEPS		12
#define STEP_ROW		4
// A speedup's two decimals, in integers.
#define SPEEDUP_SCALE		100
#ifdef JOBS_CONTROL
#define TITLE			"jobs 0.2.0 (#49) CONTROL: " JOBS_CONTROL
#else
#define TITLE			"jobs 0.2.0 (#49)"
#endif

// The DSP's parameters, in its data RAM 3 from word 0 (transform.dsp).
#define DSP_PARAM_POINTS	0
#define DSP_PARAM_RESULTS	1
#define DSP_PARAM_BLOCKS	2
#define DSP_PARAM_MATRIX	3
#define DSP_PARAMS		4
// RA0 and WA0 hold an address in long words, 25 bits: A26-A2 (SCU User's Manual p. 121, the 25-bit immediate MVI
// loads them with; transform.dsp).
#define DSP_ADDRESS_MASK	0x07FFFFFFUL
#define DSP_ADDRESS_SHIFT	2

// A job's argument: the blocks it does and the step's matrix, by value, so the job system's purge of the block
// (cpu/job.h's arg_size) is all the slave needs before it reads it.
typedef struct {
	const int32_t *points;
	int32_t *results;
	uint32_t blocks;
	int32_t matrix[JOBS_MATRIX_WORDS];
} transform_arg_t;

static const uint8_t _orders[JOBS_ORDER_COUNT][JOBS_WAYS] = JOBS_ORDERS;
static const uint8_t _way_workers[JOBS_WAYS] = {
	[JOBS_WAY_MASTER] = CPU_JOB_MASTER,
	[JOBS_WAY_SLAVE] = CPU_JOB_MASTER | CPU_JOB_SLAVE,
	[JOBS_WAY_DSP] = CPU_JOB_MASTER | CPU_JOB_SLAVE | CPU_JOB_DSP
};
static const char * const _way_names[JOBS_WAYS] = { "master alone", "with the slave", "with the DSP" };

static int32_t _points[JOBS_POINTS * JOBS_POINT_WORDS];
static int32_t _results[JOBS_OUT_WORDS];

// The pool of argument blocks and of the DSP's forms of the jobs: one a job, taken a different one each run
// (jobs.h's JOBS_ARG_ROTATION).
static transform_arg_t _args[JOBS_JOBS];
static uint32_t _dsp_params[JOBS_JOBS][DSP_PARAMS];
static cpu_job_dsp_t _dsp_forms[JOBS_JOBS];
static uint32_t _runs;

static cpu_perf_t _wall;

// The cases of the master away (jobs.h), and the jobs a case has run, in order: written by the CPU that runs each and
// read by the master with no purge, as it asks the job system nothing before it reads them. One CPU writes at a time:
// what the slave wasn't handed at the posts goes to it when the master comes back, whose cpu_jobs_wait finds none left.
static const uint32_t _away_cases[JOBS_AWAY_CASES][JOBS_AWAY_COLUMNS] = JOBS_AWAY_LIST;
static volatile struct {
	uint32_t ran;
	uint8_t order[JOBS_JOBS];
} _away __uncached;

// The SH-2's cache line (SH7604 hardware manual 8.2, p.212): the probe's block and its cell start on one, so the
// two share none and purging one says nothing of the other.
#define CACHE_LINE		16

// The slave's probe (jobs.h): its argument block and the cell it writes.
static struct {
	uint32_t value;
} _probe_arg __aligned(CACHE_LINE);
static uint32_t _probe_cell[JOBS_PROBE_CELL_WORDS] __aligned(CACHE_LINE);
// What the DSP's probe must leave: the same block by the master's own code.
static int32_t _probe_expected[JOBS_BLOCK_OUT_WORDS];

static void
_probe_run(void *arg)
{
	const uint32_t value = *(const uint32_t *)arg;

	for (uint32_t w = 0; w < JOBS_PROBE_CELL_WORDS; w++) {
		_probe_cell[w] = value;
	}
}

// What an SH-2 does for a job: each block's points through the matrix, the results by rows (jobs.h). The products
// and sums are of unsigned 32-bit numbers, which wrap as the DSP's low 32 bits do; the values are signed.
static void
_transform(void *arg)
{
	const transform_arg_t * const a = arg;
	const int32_t *points = a->points;
	int32_t *results = a->results;

	for (uint32_t b = 0; b < a->blocks; b++) {
		for (uint32_t r = 0; r < JOBS_RESULT_WORDS; r++) {
			const uint32_t m0 = (uint32_t)a->matrix[r * JOBS_POINT_WORDS + 0];
			const uint32_t m1 = (uint32_t)a->matrix[r * JOBS_POINT_WORDS + 1];
			const uint32_t m2 = (uint32_t)a->matrix[r * JOBS_POINT_WORDS + 2];
			const uint32_t m3 = (uint32_t)a->matrix[r * JOBS_POINT_WORDS + 3];

			for (uint32_t p = 0; p < JOBS_BLOCK_POINTS; p++) {
				const int32_t * const point = &points[p * JOBS_POINT_WORDS];

				results[r * JOBS_BLOCK_POINTS + p] = (int32_t)(m0 * (uint32_t)point[0] + m1 * (uint32_t)point[1]
				    + m2 * (uint32_t)point[2] + m3 * (uint32_t)point[3]);
			}
		}
		points += JOBS_BLOCK_IN_WORDS;
		results += JOBS_BLOCK_OUT_WORDS;
	}
}

// An address as the DSP's RA0 and WA0 take it.
static uint32_t
_dsp_address(const void *p)
{
	return ((uintptr_t)p & DSP_ADDRESS_MASK) >> DSP_ADDRESS_SHIFT;
}

// FNV-1a over the results' memory, each word's bytes high first.
static uint32_t
_results_hash(void)
{
	uint32_t h = JOBS_FNV_OFFSET;

	for (uint32_t w = 0; w < JOBS_OUT_WORDS; w++) {
		const uint32_t word = (uint32_t)_results[w];
		const uint8_t b[4] = {
			(uint8_t)(word >> 24),
			(uint8_t)(word >> 16),
			(uint8_t)(word >> 8),
			(uint8_t)(word)
		};
		for (uint32_t i = 0; i < 4; i++) {
			h ^= b[i];
			h *= JOBS_FNV_PRIME;
		}
	}
	return h;
}

// The step's matrix (jobs.h).
static void
_matrix_set(int32_t *matrix, uint32_t step)
{
	for (uint32_t e = 0; e < JOBS_MATRIX_WORDS; e++) {
		matrix[e] = ((int32_t)((step * JOBS_MATRIX_STEP_MUL + e * JOBS_MATRIX_ENTRY_MUL) % JOBS_MATRIX_RANGE)
		    - JOBS_MATRIX_BIAS) * (1 << JOBS_MATRIX_SHIFT);
	}
}

// The coherence probes (jobs.h), rep by rep into the record.
static void
_probes_run(void)
{
	cpu_jobs_workers_set(CPU_JOB_ANY);

	for (uint32_t rep = 0; rep < JOBS_PROBE_REPS; rep++) {
		volatile uint32_t * const record = &RECORD[JOBS_W_PROBE + rep * JOBS_PROBE_WORDS];

		// The slave's: the block and the cell written through the master's cache, as a program writes them.
		_probe_arg.value = JOBS_PROBE_BASE + rep;
		for (uint32_t w = 0; w < JOBS_PROBE_CELL_WORDS; w++) {
			_probe_cell[w] = JOBS_POISON;
		}

		const cpu_job_t slave_job = {
			.run = _probe_run,
			.arg = &_probe_arg,
			.arg_size = sizeof(_probe_arg),
			.out = _probe_cell,
			.out_size = sizeof(_probe_cell),
			.dsp = NULL,
			.where = CPU_JOB_SLAVE
		};
		cpu_jobs_job_wait(cpu_jobs_post(&slave_job));

		uint32_t right = 0;
		for (uint32_t w = 0; w < JOBS_PROBE_CELL_WORDS; w++) {
			if (_probe_cell[w] == JOBS_PROBE_BASE + rep) {
				right++;
			}
		}
		record[JOBS_P_SLAVE] = right;

		// The DSP's: the first block with step rep's matrix, by the master's own code first.
		transform_arg_t * const a = &_args[0];

		a->points = _points;
		a->results = _probe_expected;
		a->blocks = 1;
		_matrix_set(a->matrix, rep);
		_transform(a);

		a->results = _results;
		for (uint32_t w = 0; w < JOBS_BLOCK_OUT_WORDS; w++) {
			_results[w] = (int32_t)JOBS_POISON;
		}
		// The results' lines into the master's cache, holding the poison: the cache doesn't take a line on a
		// write that misses (write-through, SH7604 hardware manual 8.4.2, p.219), and the lines the rep before read
		// may all be replaced by then, as the code's place decides (jobs.h). Every word and not one a line: the
		// results don't start on a line.
		for (uint32_t w = 0; w < JOBS_BLOCK_OUT_WORDS; w++) {
			(void)((volatile const int32_t *)_results)[w];
		}
		_dsp_params[0][DSP_PARAM_POINTS] = _dsp_address(a->points);
		_dsp_params[0][DSP_PARAM_RESULTS] = _dsp_address(a->results);
		_dsp_params[0][DSP_PARAM_BLOCKS] = 1;
		_dsp_params[0][DSP_PARAM_MATRIX] = _dsp_address(a->matrix);

		const cpu_job_t dsp_job = {
			.run = NULL,
			.arg = a,
			.arg_size = sizeof(*a),
			.out = _results,
			.out_size = JOBS_BLOCK_OUT_WORDS * sizeof(int32_t),
			.dsp = &_dsp_forms[0],
			.where = CPU_JOB_DSP
		};
		cpu_jobs_job_wait(cpu_jobs_post(&dsp_job));

		right = 0;
		for (uint32_t w = 0; w < JOBS_BLOCK_OUT_WORDS; w++) {
			if (_results[w] == _probe_expected[w]) {
				right++;
			}
		}
		record[JOBS_P_DSP] = right;
	}
}

// A step's work, one way. The record's words for the way are written when record is not NULL (the warm-up's
// aren't).
static void
_way_run(uint32_t step, uint32_t way, volatile uint32_t *record)
{
	int32_t matrix[JOBS_MATRIX_WORDS];
	_matrix_set(matrix, step);

	// Through the cache, as any program writes its memory: the master's cache holds these lines when another
	// worker's results reach memory.
	for (uint32_t w = 0; w < JOBS_OUT_WORDS; w++) {
		_results[w] = (int32_t)JOBS_POISON;
	}

	cpu_jobs_workers_set(_way_workers[way]);
	cpu_jobs_perf_clear();

	const uint32_t rotation = _runs * JOBS_ARG_ROTATION;
	_runs++;

	cpu_perf_clear(&_wall);
	cpu_perf_start(&_wall);

	for (uint32_t j = 0; j < JOBS_JOBS; j++) {
		const uint32_t slot = (j + rotation) % JOBS_JOBS;
		transform_arg_t * const a = &_args[slot];

		a->points = &_points[j * JOBS_JOB_BLOCKS * JOBS_BLOCK_IN_WORDS];
		a->results = &_results[j * JOBS_JOB_BLOCKS * JOBS_BLOCK_OUT_WORDS];
		a->blocks = JOBS_JOB_BLOCKS;
		for (uint32_t e = 0; e < JOBS_MATRIX_WORDS; e++) {
			a->matrix[e] = matrix[e];
		}

		_dsp_params[slot][DSP_PARAM_POINTS] = _dsp_address(a->points);
		_dsp_params[slot][DSP_PARAM_RESULTS] = _dsp_address(a->results);
		_dsp_params[slot][DSP_PARAM_BLOCKS] = JOBS_JOB_BLOCKS;
		_dsp_params[slot][DSP_PARAM_MATRIX] = _dsp_address(a->matrix);

		const cpu_job_t job = {
			.run = _transform,
			.arg = a,
			.arg_size = sizeof(*a),
			.out = a->results,
			.out_size = JOBS_JOB_BLOCKS * JOBS_BLOCK_OUT_WORDS * sizeof(int32_t),
			.dsp = &_dsp_forms[slot],
			.where = CPU_JOB_ANY
		};
		// JOBS_JOBS is what the job system holds, and none was posted before: a job refused stops the program
		// here, and its record is left without its done marker.
		if (cpu_jobs_post(&job) == CPU_JOB_NONE) {
			for (;;) {
			}
		}
	}

	cpu_jobs_wait();

	cpu_perf_stop(&_wall);

	if (record != NULL) {
		record[JOBS_S_HASH + way] = _results_hash();
		record[JOBS_S_WALL + way] = cpu_perf_ticks_get(&_wall);
		for (uint32_t w = 0; w < JOBS_WORKERS; w++) {
			record[JOBS_S_COUNT + way * JOBS_WORKERS + w] = cpu_jobs_count_get((cpu_jobs_worker_t)w);
			record[JOBS_S_TICKS + way * JOBS_WORKERS + w] = cpu_perf_ticks_get(cpu_jobs_perf_get((cpu_jobs_worker_t)w));
		}
	}
}

// A job of the master away: JOBS_AWAY_JOB_TICKS on its CPU's own FRT, then its number, its argument, in the order.
static void
_away_job(void *arg)
{
	const uint16_t start = cpu_frt_count_get();

	while ((uint16_t)(cpu_frt_count_get() - start) < JOBS_AWAY_JOB_TICKS) {
	}

	const uint32_t ran = _away.ran;

	_away.order[ran % JOBS_JOBS] = (uint8_t)(uintptr_t)arg;
	_away.ran = ran + 1;
}

// The cases of the master away, each into the record (jobs.h).
static void
_away_run(void)
{
	for (uint32_t c = 0; c < JOBS_AWAY_CASES; c++) {
		const uint32_t jobs = _away_cases[c][0];
		const uint32_t either = _away_cases[c][1];
		const uint32_t early = _away_cases[c][2];
		volatile uint32_t * const record = &RECORD[JOBS_W_AWAY + c * JOBS_AWAY_WORDS];
		cpu_job_id_t last = CPU_JOB_NONE;

		_away.ran = 0;
		for (uint32_t j = 0; j < JOBS_JOBS; j++) {
			_away.order[j] = JOBS_AWAY_NONE;
		}

		for (uint32_t j = 0; j < jobs; j++) {
			const cpu_job_t job = {
				.run = _away_job,
				.arg = (void *)(uintptr_t)j,
				.where = ((either & (1UL << j)) != 0) ? CPU_JOB_CPUS : CPU_JOB_SLAVE
			};

			cpu_jobs_workers_set((j < early) ? CPU_JOB_MASTER : CPU_JOB_ANY);
			last = cpu_jobs_post(&job);
		}

		vdp2_tvmd_vblank_in_next_wait(JOBS_AWAY_FIELDS);

		record[JOBS_A_RAN] = _away.ran;
		record[JOBS_A_LAST] = cpu_jobs_done(last) ? 1 : 0;

		cpu_jobs_wait();

		record[JOBS_A_ALL] = _away.ran;
		for (uint32_t w = 0; w < JOBS_A_ORDER_WORDS; w++) {
			uint32_t word = 0;

			for (uint32_t b = 0; b < 4; b++) {
				word = (word << 8) | _away.order[w * 4 + b];
			}
			record[JOBS_A_ORDER + w] = word;
		}
	}
}

// The page dbgio holds, on the screen for PAGE_FIELDS.
static void
_page_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
	vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
}

static uint32_t
_us(uint32_t ticks)
{
	return cpu_perf_ticks_us(ticks, (uint8_t)RECORD[JOBS_W_CLOCK_DIV], (cpu_perf_clock_t)RECORD[JOBS_W_CLOCK]);
}

// The means over the steps, and how the ways compare.
static void
_page_summary(void)
{
	const uint32_t steps = RECORD[JOBS_W_STEPS];
	uint32_t wall[JOBS_WAYS] = { 0, 0, 0 };
	uint32_t counts[JOBS_WAYS][JOBS_WORKERS] = { { 0 } };
	uint32_t equal[JOBS_WAYS] = { 0, 0, 0 };
	uint32_t faster[JOBS_WAYS] = { 0, 0, 0 };
	uint32_t fold = JOBS_FNV_OFFSET;

	for (uint32_t k = 0; k < steps; k++) {
		volatile uint32_t * const s = &RECORD[JOBS_W_STEP + k * JOBS_STEP_WORDS];
		const uint32_t hash = s[JOBS_S_HASH + JOBS_WAY_MASTER];

		for (uint32_t way = 0; way < JOBS_WAYS; way++) {
			wall[way] += s[JOBS_S_WALL + way];
			if (s[JOBS_S_HASH + way] == hash) {
				equal[way]++;
			}
			if (s[JOBS_S_WALL + way] < s[JOBS_S_WALL + JOBS_WAY_MASTER]) {
				faster[way]++;
			}
			for (uint32_t w = 0; w < JOBS_WORKERS; w++) {
				counts[way][w] += s[JOBS_S_COUNT + way * JOBS_WORKERS + w];
			}
		}
		// Each step's master-alone hash, its bytes high first, folded into one for the photo.
		for (int32_t shift = 24; shift >= 0; shift -= 8) {
			fold ^= (uint8_t)(hash >> shift);
			fold *= JOBS_FNV_PRIME;
		}
	}

	dbgio_printf("\x1b[2J\x1b[1;1H" TITLE);
	dbgio_printf("\x1b[2;1H%lu points, %lu jobs a step, %lu steps", (unsigned long)JOBS_POINTS,
	    (unsigned long)JOBS_JOBS, (unsigned long)steps);
	for (uint32_t way = 0; way < JOBS_WAYS; way++) {
		const uint32_t row = 4 + way * 5;
		const uint32_t mean = wall[way] / steps;
		const uint32_t alone = wall[JOBS_WAY_MASTER] / steps;
		const uint32_t speedup = (mean != 0) ? (alone * SPEEDUP_SCALE) / mean : 0;

		dbgio_printf("\x1b[%lu;1H%s: %lu us", (unsigned long)row, _way_names[way], (unsigned long)_us(mean));
		dbgio_printf("\x1b[%lu;1H jobs m/s/d: %lu %lu %lu", (unsigned long)(row + 1),
		    (unsigned long)counts[way][CPU_JOBS_WORKER_MASTER], (unsigned long)counts[way][CPU_JOBS_WORKER_SLAVE],
		    (unsigned long)counts[way][CPU_JOBS_WORKER_DSP]);
		dbgio_printf("\x1b[%lu;1H results equal: %lu of %lu", (unsigned long)(row + 2), (unsigned long)equal[way],
		    (unsigned long)steps);
		if (way != JOBS_WAY_MASTER) {
			dbgio_printf("\x1b[%lu;1H speedup %lu.%02lu, faster %lu of %lu", (unsigned long)(row + 3),
			    (unsigned long)(speedup / SPEEDUP_SCALE), (unsigned long)(speedup % SPEEDUP_SCALE),
			    (unsigned long)faster[way], (unsigned long)steps);
		}
	}
	uint32_t probes_slave = 0;
	uint32_t probes_dsp = 0;
	for (uint32_t rep = 0; rep < JOBS_PROBE_REPS; rep++) {
		volatile uint32_t * const p = &RECORD[JOBS_W_PROBE + rep * JOBS_PROBE_WORDS];

		if (p[JOBS_P_SLAVE] == JOBS_PROBE_CELL_WORDS) {
			probes_slave++;
		}
		if (p[JOBS_P_DSP] == JOBS_BLOCK_OUT_WORDS) {
			probes_dsp++;
		}
	}
	dbgio_printf("\x1b[19;1Hprobes right: slave %lu, DSP %lu of %lu", (unsigned long)probes_slave,
	    (unsigned long)probes_dsp, (unsigned long)JOBS_PROBE_REPS);
	dbgio_printf("\x1b[20;1Hfirst hash: %08lX", (unsigned long)RECORD[JOBS_W_STEP + JOBS_S_HASH + JOBS_WAY_MASTER]);
	dbgio_printf("\x1b[21;1Hfold hash:  %08lX", (unsigned long)fold);
	// The jobs the slave had run of each case's when the master came back.
	dbgio_printf("\x1b[22;1Haway:");
	for (uint32_t c = 0; c < JOBS_AWAY_CASES; c++) {
		dbgio_printf(" %lu/%lu", (unsigned long)RECORD[JOBS_W_AWAY + c * JOBS_AWAY_WORDS + JOBS_A_RAN],
		    (unsigned long)_away_cases[c][0]);
	}
	dbgio_printf("\x1b[27;1Hcomplete! page 1 of %lu", (unsigned long)PAGES);
}

// PAGE_STEPS steps: the order, each way's time, and whether its results are the master alone's.
static void
_page_steps(uint32_t page, uint32_t first)
{
	const uint32_t steps = RECORD[JOBS_W_STEPS];

	dbgio_printf("\x1b[2J\x1b[1;1H" TITLE);
	dbgio_printf("\x1b[3;1H # ord  alone +slave   +dsp eq");
	for (uint32_t i = 0; i < PAGE_STEPS && first + i < steps; i++) {
		volatile uint32_t * const s = &RECORD[JOBS_W_STEP + (first + i) * JOBS_STEP_WORDS];
		const uint8_t * const order = _orders[s[JOBS_S_ORDER]];
		const uint32_t hash = s[JOBS_S_HASH + JOBS_WAY_MASTER];

		dbgio_printf("\x1b[%lu;1H%2lu %u%u%u %6lu %6lu %6lu %c%c", (unsigned long)(STEP_ROW + i),
		    (unsigned long)(first + i), order[0], order[1], order[2],
		    (unsigned long)_us(s[JOBS_S_WALL + JOBS_WAY_MASTER]), (unsigned long)_us(s[JOBS_S_WALL + JOBS_WAY_SLAVE]),
		    (unsigned long)_us(s[JOBS_S_WALL + JOBS_WAY_DSP]),
		    (s[JOBS_S_HASH + JOBS_WAY_SLAVE] == hash) ? '=' : '!', (s[JOBS_S_HASH + JOBS_WAY_DSP] == hash) ? '=' : '!');
	}
	dbgio_printf("\x1b[27;1Hcomplete! page %lu of %lu", (unsigned long)page, (unsigned long)PAGES);
}

// The DSP as the last job left it: what the console can tell of it, for the emulator's dump to be read against.
static void
_page_dsp(void)
{
	scu_dsp_status_t status;
	uint32_t params[DSP_PARAMS];

	scu_dsp_status_get(&status);
	scu_dsp_data_read(DSP_RAM_PAGE_3, 0, params, DSP_PARAMS);

	dbgio_printf("\x1b[2J\x1b[1;1H" TITLE);
	dbgio_printf("\x1b[3;1HSCU DSP after the last job");
	dbgio_printf("\x1b[4;1H program: %lu commands, start %lu", (unsigned long)TRANSFORM_WORDS,
	    (unsigned long)TRANSFORM_START);
	dbgio_printf("\x1b[5;1H PC %02lX  EX %u E %u", (unsigned long)status.pc, status.ex, status.e);
	dbgio_printf("\x1b[6;1H S %u Z %u C %u V %u T0 %u", status.s, status.z, status.c, status.v, status.t0);
	for (uint32_t i = 0; i < DSP_PARAMS; i++) {
		dbgio_printf("\x1b[%lu;1H RAM3[%lu] %08lX", (unsigned long)(8 + i), (unsigned long)i, (unsigned long)params[i]);
	}
	dbgio_printf("\x1b[27;1Hcomplete! page %lu of %lu", (unsigned long)PAGES, (unsigned long)PAGES);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	// The points (jobs.h): x, y, z from the LCG, and the 1 the matrix's last column multiplies.
	uint32_t s = JOBS_LCG_SEED;
	for (uint32_t p = 0; p < JOBS_POINTS; p++) {
		for (uint32_t c = 0; c < JOBS_POINT_WORDS - 1; c++) {
			s = s * JOBS_LCG_MUL + JOBS_LCG_ADD;
			_points[p * JOBS_POINT_WORDS + c] = (int32_t)((s >> JOBS_LCG_SHIFT) & JOBS_COORD_MASK) - JOBS_COORD_BIAS;
		}
		_points[p * JOBS_POINT_WORDS + JOBS_POINT_WORDS - 1] = 1;
	}

	// The DSP's program, and each job's DSP form: its four parameters into data RAM 3 (transform.dsp).
	scu_dsp_program_load(transform, TRANSFORM_WORDS);
	for (uint32_t j = 0; j < JOBS_JOBS; j++) {
		_dsp_forms[j].pc = TRANSFORM_START;
		_dsp_forms[j].ram_page = DSP_RAM_PAGE_3;
		_dsp_forms[j].offset = 0;
		_dsp_forms[j].count = DSP_PARAMS;
		_dsp_forms[j].params = _dsp_params[j];
		_dsp_forms[j].collect = NULL;
	}

	cpu_jobs_init();
	cpu_jobs_perf_set(true);

	_probes_run();

	// The warm-up steps, each way, not recorded (jobs.h).
	for (uint32_t k = 0; k < JOBS_WARMUP_STEPS; k++) {
		for (uint32_t way = 0; way < JOBS_WAYS; way++) {
			_way_run(k, way, NULL);
		}
	}

	for (uint32_t k = 0; k < JOBS_STEPS; k++) {
		const uint32_t step = k + JOBS_WARMUP_STEPS;
		const uint32_t order = k % JOBS_ORDER_COUNT;
		volatile uint32_t * const record = &RECORD[JOBS_W_STEP + k * JOBS_STEP_WORDS];

		for (uint32_t i = 0; i < JOBS_WAYS; i++) {
			_way_run(step, _orders[order][i], record);
		}
		record[JOBS_S_ORDER] = order;
	}

	_away_run();

	RECORD[JOBS_W_CLOCK] = cpu_perf_clock_get();
	RECORD[JOBS_W_CLOCK_DIV] = _wall.clock_div;
	RECORD[JOBS_W_STEPS] = JOBS_STEPS;
	RECORD[JOBS_W_DONE] = JOBS_DONE;

	// The screen comes after every step and the record: dbgio's flush is a CPU-DMAC transfer, which would share
	// the bus with a step, and its text is in bank B1, away from the record in B0 (tests/mic3d's dual.c).
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	while (true) {
		_page_summary();
		_page_show();

		_page_steps(2, 0);
		_page_show();

		_page_steps(3, PAGE_STEPS);
		_page_show();

		_page_dsp();
		_page_show();
	}
}
