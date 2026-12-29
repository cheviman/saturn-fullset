/**
 *    Name:         main.c
 *    Description:  The watch for waits that never end (#1203). WATCH_CASE says which of these the disc is:
 *                    MASTER   the master waits for a job that never ends
 *                    SLAVE    the slave, in a job the master waits for, waits for a flag that is never set
 *                    READ     a background read that never comes: the program turns the FRT's compare B off, which the
 *                             reads' engine ticks by, and waits for it
 *                    SLOW     the control: reads that are slow but come, in the background and blocking, longer each
 *                             than the watch's fields, and watch_alive() never called
 *                    PROGRAM  a wait that never ends, with the program's own function, which returns: called again
 *                    COST     what the watch costs a field, and its waits' names a call, by the FRT
 *                    OFF      no watch at all, and Janus's waits: the program has nothing of the watch
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines go on the master's SCI: the watch's own when it fires, and the program's "watch ..." ones.
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CASE_MASTER	1
#define CASE_SLAVE	2
#define CASE_READ	3
#define CASE_SLOW	4
#define CASE_PROGRAM	5
#define CASE_COST	6
#define CASE_OFF	7

/* Fields with no sign of life: 2 seconds at 60 Hz */
#define FIELDS		120U
/* SLOW's, below what each of its two reads takes */
#define SLOW_FIELDS	60U

/* The disc's own sectors from its 16th on (FILL.BIN makes sure it has them) */
#define READ_FAD	(150U + 16U)
/* In the background: an update each 8 fields takes a few sectors, so the reads last far past SLOW_FIELDS */
#define SLOW_SECTORS	48U
#define SLOW_UPDATE	8U
/* Blocking: 2x a drive reads 150 sectors a second, so this is some 100 fields */
#define SYNC_SECTORS	256U

/* COST: the fields each count is over, and the calls of a wait's name timed */
#define COST_FIELDS	300U
#define COST_CALLS	10000U

/* A FRT count's time at phi/32, in 320 dots: enough range for the calls timed without an overflow */
#define FRT_PHI		32U

static volatile uint32_t _fields;

static void
_vblank_out(void *work __unused)
{
	_fields++;
}

#if WATCH_CASE == CASE_MASTER || WATCH_CASE == CASE_SLAVE || WATCH_CASE == CASE_OFF
static volatile uint32_t _never __uncached;

static void
_job(void *arg __unused)
{
#if WATCH_CASE == CASE_SLAVE
	WATCH_SCOPE("the master's flag");
#endif

	while (_never == 0) {
	}
}
#endif

#if WATCH_CASE == CASE_PROGRAM
static volatile uint32_t _told;

static void
_stands(const watch_report_t *report, void *work)
{
	_told++;
	printf("watch program %lu work %s master %s slave %s fields %lu\n", _told, (const char *)work,
	    (report->master != NULL) ? report->master : "-", (report->slave != NULL) ? report->slave : "-",
	    report->fields);
	printf("%s", report->text);
	fflush(stdout);
}
#endif

#if WATCH_CASE == CASE_SLOW
static uint8_t * const _low = (uint8_t *)LWRAM(0);
#endif

#if WATCH_CASE == CASE_READ || WATCH_CASE == CASE_SLOW || WATCH_CASE == CASE_COST
static uint8_t _buffer[SLOW_SECTORS * CDFS_SECTOR_SIZE] __aligned(4);

static cd_read_t _read;

static void
_read_start(void)
{
	if (cd_block_init() != 0) {
		printf("watch error: no CD block\n");
	}

	_read = (cd_read_t){
		.fad    = READ_FAD,
		.length = sizeof(_buffer),
		.buffer = _buffer
	};

	if (cd_read_start(&_read) != CD_READ_OK) {
		printf("watch error: the read didn't start\n");
	}
}
#endif

#if WATCH_CASE == CASE_COST
/* The loop turns made in COST_FIELDS fields, each counted: what the V-blank-in takes is what is missing */
static uint32_t
_turns_count(void)
{
	uint32_t turns = 0;
	const uint32_t first = _fields;

	while (_fields == first) {
	}

	const uint32_t end = _fields + COST_FIELDS;

	while (_fields != end) {
		turns++;
	}

	return turns;
}

/* FRT counts for COST_CALLS names begun and ended */
static uint32_t
_names_time(void)
{
	cpu_frt_count_set(0);

	for (uint32_t i = 0; i < COST_CALLS; i++) {
		watch_wait_end(watch_wait_begin("a wait"));
		__asm__ volatile ("" : : : "memory");
	}

	return cpu_frt_count_get();
}
#endif

int
main(void)
{
	vdp_sync_vblank_out_set(_vblank_out, NULL);

	for (uint32_t i = 0; i < 30; i++) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	printf("watch case %d\n", WATCH_CASE);
	fflush(stdout);

#if WATCH_CASE == CASE_COST
	/* The reader in the program, as in a game: the watch takes its count of sectors each field */
	_read_start();
	(void)cd_read_wait(&_read, 0);
	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);

	const uint32_t off = _turns_count();

	watch_start(NULL);
	/* Alive in the loop would add its own cost: the count is shorter than the watch's default */
	const uint32_t on = _turns_count();

	watch_alive();

	const uint32_t names = _names_time();

	printf("watch cost turns off %lu on %lu fields %u\n", off, on, COST_FIELDS);
	printf("watch cost names %lu calls %u phi %u\n", names, COST_CALLS, FRT_PHI);
	printf("watch done\n");
	fflush(stdout);

	while (true) {
	}
#elif WATCH_CASE == CASE_OFF
	/* A job that ends, and a read by the CD block: their waits are in the program, and the watch is not */
	_never = 1;
	cpu_jobs_init();

	const cpu_job_t ends = {
		.run   = _job,
		.where = CPU_JOB_SLAVE
	};

	cpu_jobs_job_wait(cpu_jobs_post(&ends));
	(void)cd_block_init();
	(void)cd_block_sectors_read(166, (void *)LWRAM(0), CDFS_SECTOR_SIZE);

	while (true) {
	}
#else
	const watch_config_t config = {
#if WATCH_CASE == CASE_SLOW
		.fields = SLOW_FIELDS,
#else
		.fields = FIELDS,
#endif
#if WATCH_CASE == CASE_PROGRAM
		.stands = _stands,
		.work   = "mine"
#endif
	};

	watch_start(&config);

	/* A program that runs: alive each frame, for longer than the watch's fields, and no report */
	for (uint32_t i = 0; i < FIELDS + 60U; i++) {
		watch_alive();
		vdp2_sync();
		vdp2_sync_wait();
	}

	printf("watch ran %lu fields\n", _fields);
	fflush(stdout);
#endif

#if WATCH_CASE == CASE_MASTER || WATCH_CASE == CASE_SLAVE
	cpu_jobs_init();

	const cpu_job_t job = {
		.run   = _job,
		.where = CPU_JOB_SLAVE
	};

	cpu_jobs_job_wait(cpu_jobs_post(&job));
#elif WATCH_CASE == CASE_READ
	_read_start();
	cpu_frt_ocb_clear();
	(void)cd_read_wait(&_read, 0);
#elif WATCH_CASE == CASE_PROGRAM
	WATCH_SCOPE("the program's own");

	while (_told < 2) {
	}

	/* Off: no more calls, however long the program stands */
	watch_stop();

	printf("watch told %lu\n", _told);

	for (const uint32_t until = _fields + FIELDS * 2U; _fields != until;) {
	}

	printf("watch told %lu\n", _told);
	printf("watch done\n");
	fflush(stdout);
#elif WATCH_CASE == CASE_SLOW
	uint32_t from = _fields;

	_read_start();

	while (cd_read_busy()) {
		const uint32_t until = _fields + SLOW_UPDATE;

		while (_fields != until) {
		}

		cd_read_update();
	}

	printf("watch slow background state %d fields %lu\n", (int)_read.state, _fields - from);
	fflush(stdout);

	from = _fields;

	const int ret = cd_block_sectors_read(READ_FAD, _low, SYNC_SECTORS * CDFS_SECTOR_SIZE);

	watch_stop();

	printf("watch slow blocking ret %d fields %lu\n", ret, _fields - from);
	printf("watch done\n");
	fflush(stdout);
#endif

	while (true) {
	}
}
