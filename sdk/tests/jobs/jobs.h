/**
 *    Name:         jobs.h
 *    Description:  The job system's test disc (#49): its workload, its steps and where it leaves what it measured.
 *                  The one source for main.c and jobs.py, which reads it.
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     22-12-2026 (0.2.0: what the slave does with the master away, #976), 17-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef JOBS_H
#define JOBS_H

// The workload: JOBS_POINTS points (x, y, z, 1), each coordinate an integer, through a 3x4 matrix of 16.16 fixed
// point numbers: three results a point, row r's m[r][0] * x + m[r][1] * y + m[r][2] * z + m[r][3] * 1, 16.16 fixed
// point, as a 3D engine moves a mesh's points. Sums of products of 32-bit numbers, kept to their low 32 bits: an
// SH-2 gives them with its multiplier and the SCU DSP with its own, 48 bits wide, bit for bit the same, so what
// each worker leaves can be compared by a hash.
#define JOBS_POINTS		2048
#define JOBS_POINT_WORDS	4
#define JOBS_RESULT_WORDS	3
#define JOBS_MATRIX_WORDS	(JOBS_RESULT_WORDS * JOBS_POINT_WORDS)
// A block: the points one page of the DSP's data RAM holds, 64 words (SCU User's Manual 4.1, p. 76), 4 a point.
// A block's results are stored by rows: its 16 first results, then its 16 second, then its 16 third, the order
// the DSP's program leaves them in (transform.dsp).
#define JOBS_BLOCK_POINTS	16
#define JOBS_BLOCK_IN_WORDS	(JOBS_BLOCK_POINTS * JOBS_POINT_WORDS)
#define JOBS_BLOCK_OUT_WORDS	(JOBS_BLOCK_POINTS * JOBS_RESULT_WORDS)
// A job: JOBS_JOB_BLOCKS blocks in a row. JOBS_JOBS of them a step, as many as the job system holds at once
// (cpu/job.h's CPU_JOBS_MAX).
#define JOBS_JOB_BLOCKS		4
#define JOBS_BLOCKS		(JOBS_POINTS / JOBS_BLOCK_POINTS)
#define JOBS_JOBS		(JOBS_BLOCKS / JOBS_JOB_BLOCKS)
#define JOBS_OUT_WORDS		(JOBS_POINTS * JOBS_RESULT_WORDS)

// The points: coordinate n (x, y and z of point 0, then of point 1...) is ((s >> JOBS_LCG_SHIFT) & JOBS_COORD_MASK)
// - JOBS_COORD_BIAS, s the LCG's state after n + 1 steps of s = s * JOBS_LCG_MUL + JOBS_LCG_ADD from JOBS_LCG_SEED
// (tests/sound_stream's LCG): -512 to 511.
#define JOBS_LCG_SEED		0x4A4F4253UL	/* "JOBS" */
#define JOBS_LCG_MUL		1103515245UL
#define JOBS_LCG_ADD		12345UL
#define JOBS_LCG_SHIFT		16
#define JOBS_COORD_MASK		0x3FF
#define JOBS_COORD_BIAS		512
// The matrix of step k: entry e (row by row) is (((k * JOBS_MATRIX_STEP_MUL + e * JOBS_MATRIX_ENTRY_MUL) %
// JOBS_MATRIX_RANGE) - JOBS_MATRIX_BIAS) << JOBS_MATRIX_SHIFT: -1.0 to just under 1.0 in steps of 1/32. With the
// coordinates' range a result is under 2^28 in size, so no sum leaves 32 bits.
#define JOBS_MATRIX_STEP_MUL	7
#define JOBS_MATRIX_ENTRY_MUL	13
#define JOBS_MATRIX_RANGE	64
#define JOBS_MATRIX_BIAS	32
#define JOBS_MATRIX_SHIFT	11
// What the results' memory holds before each way of a step runs: a way that leaves a result unwritten, or a
// master that reads its cache's copy of what another worker wrote, hashes this instead.
#define JOBS_POISON		0xDEADBEEFUL

// The coherence probes, before the steps, JOBS_PROBE_REPS times each. They are what the controls fail (CMakeLists.txt):
// the steps' own work goes through each CPU's 4 KB cache several times over, so no line is still there to be read
// stale.
//  - The slave's: a job only the slave may run copies its argument block's value, JOBS_PROBE_BASE + rep, into
//    every word of a cell the master holds JOBS_POISON in, and the master counts the words it reads as the rep's
//    value: all JOBS_PROBE_CELL_WORDS only if the slave purged the block, which it holds from the rep before, and
//    the master the cell. The cell is 1 KB: 64 lines of 16 bytes, one in each of the cache's 64 entries (SH7604
//    hardware manual 8.2, p.212), so whatever lines the master's own code replaces meanwhile, some of the cell's
//    are still in its cache. A cell of one line was replaced before the master read it (29-11-2026, the native).
//  - The DSP's: a job only the DSP may run does the workload's first block with step rep's matrix, into results
//    the master holds JOBS_POISON in, and the master counts the results that are what its own SH-2 code gives:
//    all JOBS_BLOCK_OUT_WORDS only if the master purged them. The master reads the results after the poison,
//    before posting the job, so that its cache holds their lines: which of the lines the rep before read are
//    still in its cache depends on where the code and the data sit, and code moved by 0x44 bytes and .bss by 0x40
//    left none (the control passed, 17-12-2026, the native; #851's join).
#define JOBS_PROBE_REPS		8
#define JOBS_PROBE_BASE		0x50524F00UL	/* "PRO", the rep in the low byte */
#define JOBS_PROBE_CELL_WORDS	256

// The master away (#976), after the steps: each case posts its jobs in a row, the master then makes no call to the
// job system for JOBS_AWAY_FIELDS fields, longer than all of them take, and what the slave has run when it comes back
// is what it was handed at the posts (cpu/job.h): every job only the slave may run, and of those either SH-2 may, what
// fits in the two the slave holds.
// A row is a case: its jobs, those of them either SH-2 may run (a bit a job, the first posted in bit 0; the others are
// only the slave's), and how many are posted first with the slave out of the workers in use, which then wait in the
// master's table and must still go before the ones posted after them.
//  - three only the slave's: the frame of #976, where the third stood waiting for the master;
//  - three of either: the third isn't handed, so the master could still take it;
//  - three of either and one only the slave's, which doesn't wait behind the third;
//  - as many only the slave's as the job system holds (CPU_JOBS_MAX): the slave's queue at its longest;
//  - three only the slave's, two of them posted before the slave was among the workers.
#define JOBS_AWAY_LIST		{ { 3, 0, 0 }, { 3, 7, 0 }, { 4, 7, 0 }, { 32, 0, 0 }, { 3, 0, 2 } }
#define JOBS_AWAY_CASES		5
#define JOBS_AWAY_COLUMNS	3
// A job spins this long on the FRT of the CPU that runs it, in ticks of phi/8, as Janus starts both: 0.6 ms. The posts
// of a case take less than one job, so none ends before the last is posted; 32 take 19 ms.
#define JOBS_AWAY_JOB_TICKS	2000
// Counted by the V blank from anywhere in a field: two whole ones at least, 33 ms.
#define JOBS_AWAY_FIELDS	3
// What the order's bytes hold where no job ran.
#define JOBS_AWAY_NONE		0xFF

// The ways a step's work is done: by the master alone, by the master and the slave, and by the two and the DSP.
#define JOBS_WAY_MASTER		0
#define JOBS_WAY_SLAVE		1
#define JOBS_WAY_DSP		2
#define JOBS_WAYS		3
// The steps: each does the same work the three ways, in the order JOBS_ORDERS's row (step % JOBS_ORDER_COUNT)
// gives, so each way takes each place as often (counterbalanced), and what is read is the sign step by step.
// JOBS_WARMUP_STEPS go first and aren't recorded: the first runs pay the caches' first misses. A step's argument
// blocks are taken JOBS_ARG_ROTATION further round the pool than the step before's, so a block's contents change
// from one use to the next: a slave that read its cache's copy of a block would do another job's work.
#define JOBS_STEPS		24
#define JOBS_WARMUP_STEPS	2
#define JOBS_ORDER_COUNT	6
#define JOBS_ORDERS		{ { 0, 1, 2 }, { 0, 2, 1 }, { 1, 0, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 } }
#define JOBS_ARG_ROTATION	5

// The record, in VDP2 VRAM bank B0 (dbgio's text is in bank B1), which the emulator's --dump writes: longwords,
// big-endian.
//	JOBS_W_CLOCK		cpu_perf_clock_get(), for the ticks' microseconds
//	JOBS_W_CLOCK_DIV	the FRT divisor the ticks are counted with (cpu_perf_t's clock_div)
//	JOBS_W_STEPS		JOBS_STEPS
//	then each probe rep r at JOBS_W_PROBE + r * JOBS_PROBE_WORDS:
//	  JOBS_P_SLAVE		the cell's words the master read as the rep's value after the slave's probe job
//	  JOBS_P_DSP		the DSP's probe job's results that are the SH-2's
//	then each step k at JOBS_W_STEP + k * JOBS_STEP_WORDS:
//	  JOBS_S_ORDER		the row of JOBS_ORDERS the step ran in
//	  JOBS_S_HASH		the hash of the results' memory after each way (JOBS_OUT_WORDS words: FNV-1a, 32
//				bits, each word's bytes high first), JOBS_WAYS words
//	  JOBS_S_WALL		the master's ticks from the first job posted to the last seen done, each way
//	  JOBS_S_COUNT		the jobs each worker did: JOBS_WAYS rows of master, slave, DSP
//	  JOBS_S_TICKS		each worker's ticks running jobs (cpu_jobs_perf_get), the same rows; the DSP's are
//				the master's ticks from its program's start to the master seeing its end
//	then each case c of the master away at JOBS_W_AWAY + c * JOBS_AWAY_WORDS:
//	  JOBS_A_RAN		the jobs that had run when the master came back, before it called the job system
//	  JOBS_A_LAST		what cpu_jobs_done said then of the last job posted, the master's first call: 1 for done
//	  JOBS_A_ALL		the jobs run once cpu_jobs_wait returned
//	  JOBS_A_ORDER		the jobs in the order they ran, a byte each, JOBS_AWAY_NONE after the last
//	JOBS_W_DONE		JOBS_DONE, written last
#define JOBS_RECORD_OFFSET	0x5E000
#define JOBS_W_CLOCK		0
#define JOBS_W_CLOCK_DIV	1
#define JOBS_W_STEPS		2
#define JOBS_W_PROBE		3
#define JOBS_P_SLAVE		0
#define JOBS_P_DSP		1
#define JOBS_PROBE_WORDS	2
#define JOBS_W_STEP		(JOBS_W_PROBE + JOBS_PROBE_REPS * JOBS_PROBE_WORDS)
#define JOBS_WORKERS		3
#define JOBS_S_ORDER		0
#define JOBS_S_HASH		1
#define JOBS_S_WALL		(JOBS_S_HASH + JOBS_WAYS)
#define JOBS_S_COUNT		(JOBS_S_WALL + JOBS_WAYS)
#define JOBS_S_TICKS		(JOBS_S_COUNT + JOBS_WAYS * JOBS_WORKERS)
#define JOBS_STEP_WORDS		(JOBS_S_TICKS + JOBS_WAYS * JOBS_WORKERS)
#define JOBS_W_AWAY		(JOBS_W_STEP + JOBS_STEPS * JOBS_STEP_WORDS)
#define JOBS_A_RAN		0
#define JOBS_A_LAST		1
#define JOBS_A_ALL		2
#define JOBS_A_ORDER		3
#define JOBS_A_ORDER_WORDS	(JOBS_JOBS / 4)
#define JOBS_AWAY_WORDS		(JOBS_A_ORDER + JOBS_A_ORDER_WORDS)
#define JOBS_W_DONE		(JOBS_W_AWAY + JOBS_AWAY_CASES * JOBS_AWAY_WORDS)
#define JOBS_RECORD_WORDS	(JOBS_W_DONE + 1)
#define JOBS_DONE		0x4A4F4253UL	/* "JOBS" */

// FNV-1a's 32-bit offset basis and prime (tests/cdda's).
#define JOBS_FNV_OFFSET		0x811C9DC5UL
#define JOBS_FNV_PRIME		0x01000193UL

#endif /* !JOBS_H */
