/**
 *    Name:         cost.c
 *    Description:  What libtask's calls cost the master SH-2 (#620): task_list_add, task_list_add_after, task_close,
 *                  task_list_run's step, task_block_take and task_block_give, each timed with the free-running timer.
 *                  task_list_cost.py reads what it prints. The first row is a loop whose cycles are known, the
 *                  control. The rows are shown on the screen too, for a console, whose SCI nobody reads (#439).
 *    Version:      0.2.0
 *    Created:      22-12-2026
 *    Modified:     23-12-2026 (0.2.0: the rows on the screen),
 *                  22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The method is game2d's cost.c (#46): each row the least of PASSES passes, with the interrupts masked and the
 *    code in the cache after the first pass.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <task_list.h>

#define PASSES 8

/* SR's highest level (SH7604 Hardware Manual, SR's I3-I0): nothing but NMI interrupts a pass. */
#define PASS_MASK 15

/* The control: a loop of DT and a taken BF, 1 and 3 cycles (SH7604 Hardware Manual, the instructions' execution
 * states), as game2d's cost.c. */
#define CONTROL_TURNS 4000
/* The loop's cycles, its last BF not taken, and the most the call and the timer's two reads add (task_list_cost.py's
 * CONTROL_CYCLES and CONTROL_EXTRA). */
#define CONTROL_CYCLES ((CONTROL_TURNS * 4) - 2)
#define CONTROL_EXTRA 150

/* The timer counts the SH-2's clock over 8 (CPU_FRT_CLOCK_DIV_8). */
#define CLOCK_DIV 8

/* //? The native reads the timer 256 low when its low byte carries between the two bytes of a read (#313): a read is
 * taken when the next one is at most this many counts after it, as game2d's cost.c. */
#define READ_COUNTS 32

#define TASKS		32
#define TASK_MEMORY	16
#define BLOCKS		32
#define BLOCK_SIZE	32

/* The calls a pass of the add, close, take and give rows makes. */
#define CALLS		16
/* The tasks of the long run: its cost less a run of one task's is RUN_TASKS - 1 steps. */
#define RUN_TASKS	17

TASK_LIST_STORAGE(_storage, TASKS, TASK_MEMORY, BLOCKS, BLOCK_SIZE);

static task_list_t _list;
static task_t *_tasks[TASKS];
static void *_blocks[BLOCKS];
static task_t *_task;
static uint32_t _turn;

typedef struct row {
	const char *name;
	/* Untimed: the list as the timed calls find it. */
	void (*before)(void);
	void (*call)(void);
	unsigned int calls;
} row_t;

static uint16_t
_counts_get(void)
{
	while (true) {
		const uint16_t first = cpu_frt_count_get();
		const uint16_t second = cpu_frt_count_get();

		if ((uint16_t)(second - first) <= READ_COUNTS) {
			return first;
		}
	}
}

static void
_control(void)
{
	uint32_t turns = CONTROL_TURNS;

	__asm__ volatile (
		"1:\n"
		"\tdt %0\n"
		"\tbf 1b\n"
		: "+r" (turns)
		:
		: "t");
}

static void _nothing(void) { __asm__ volatile (""); }

static void
_idle(task_t *task)
{
	(void)task;
}

/* A list of count tasks, their entries the first count of the pool. */
static void
_list_of(uint32_t count)
{
	task_list_init(&_list, &_storage);

	for (uint32_t i = 0; i < count; i++) {
		_tasks[i] = task_list_add(&_list, _idle);
	}

	_task = _tasks[0];
	_turn = 0;
}

static void _list_empty(void) { _list_of(0); }
static void _list_one(void) { _list_of(1); }
static void _list_calls(void) { _list_of(CALLS); }
static void _list_run_tasks(void) { _list_of(RUN_TASKS); }

/* The pool's only free entry 30 past the mark: entries 0 and 31 are given back, and 0 taken again. */
static void
_list_past(void)
{
	_list_of(TASKS);
	task_close(_tasks[TASKS - 1]);
	task_close(_tasks[0]);
	_tasks[0] = task_list_add(&_list, _idle);
}

static void
_list_blocks(void)
{
	_list_one();

	for (uint32_t i = 0; i < CALLS; i++) {
		_blocks[i] = task_block_take(_task);
	}
}

/* CALLS tasks, each with a block. */
static void
_list_holding(void)
{
	_list_calls();

	for (uint32_t i = 0; i < CALLS; i++) {
		(void)task_block_take(_tasks[i]);
	}
}

static void _add(void) { (void)task_list_add(&_list, _idle); }
static void _add_after(void) { (void)task_list_add_after(&_list, _task, _idle); }
static void _close(void) { task_close(_tasks[_turn++]); }
static void _run(void) { task_list_run(&_list); }
static void _take(void) { (void)task_block_take(_task); }
/* The blocks given back from the last taken, which task_block_give finds first. */
static void _give_last(void) { (void)task_block_give(_task, _blocks[CALLS - 1 - _turn++]); }
/* The first block taken, behind the CALLS - 1 taken after it. */
static void _give_first(void) { (void)task_block_give(_task, _blocks[0]); }

/* task_list_cost.py's ROWS has the same names, in this order. */
static const row_t _rows[] = {
	{ "control", NULL, _control, 1 },
	{ "nothing", NULL, _nothing, 64 },
	{ "task_list_add", _list_empty, _add, CALLS },
	{ "task_list_add past 30 taken", _list_past, _add, 1 },
	{ "task_list_add_after", _list_one, _add_after, CALLS },
	{ "task_close", _list_calls, _close, CALLS },
	{ "task_close holding a block", _list_holding, _close, CALLS },
	{ "task_list_run of 1 task", _list_one, _run, 1 },
	{ "task_list_run of 17 tasks", _list_run_tasks, _run, 1 },
	{ "task_block_take", _list_one, _take, CALLS },
	{ "task_block_give the last taken", _list_blocks, _give_last, CALLS },
	{ "task_block_give past 15", _list_blocks, _give_first, 1 }
};

#define ROWS (sizeof(_rows) / sizeof(_rows[0]))
#define ROW_CONTROL 0
#define ROW_NOTHING 1

#define VERSION "task_list_cost 0.2.0 (#620)"

/* A row's cycles a call, in tenths. */
static int32_t
_tenths_get(const uint16_t *least, unsigned int row)
{
	return ((int32_t)least[row] * CLOCK_DIV * 10) / (int32_t)_rows[row].calls;
}

/* The rows on the screen, after the last pass: nothing of it is in what is timed. */
static void
_screen_show(const uint16_t *least)
{
	const int32_t control = _tenths_get(least, ROW_CONTROL) / 10;
	const bool ok = (control >= (CONTROL_CYCLES - CLOCK_DIV)) && (control <= (CONTROL_CYCLES + CONTROL_EXTRA));

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	vdp2_tvmd_display_set();

	dbgio_printf("\x1b[2J\x1b[3;1H" VERSION "\ncycles a call, less the empty call's\n\n");
	dbgio_printf("%-31s%6ld\n", _rows[ROW_CONTROL].name, (long)control);
	for (unsigned int i = ROW_NOTHING + 1; i < ROWS; i++) {
		const int32_t tenths = _tenths_get(least, i) - _tenths_get(least, ROW_NOTHING);

		dbgio_printf("%-31s%4ld.%ld\n", _rows[i].name, (long)(tenths / 10), (long)(tenths % 10));
	}
	dbgio_printf("\ncontrol %d to %d: %s\n", CONTROL_CYCLES - CLOCK_DIV, CONTROL_CYCLES + CONTROL_EXTRA,
		ok ? "ALL OK" : "NO");
	dbgio_flush();
}

int
main(void)
{
	static uint16_t least[ROWS];

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);

	for (unsigned int i = 0; i < ROWS; i++) {
		least[i] = UINT16_MAX;
		for (unsigned int pass = 0; pass < PASSES; pass++) {
			if (_rows[i].before != NULL) {
				_rows[i].before();
			}

			const uint8_t mask = cpu_intc_mask_get();

			cpu_intc_mask_set(PASS_MASK);
			cpu_frt_count_set(0);
			for (unsigned int call = 0; call < _rows[i].calls; call++) {
				_rows[i].call();
			}

			const uint16_t counts = _counts_get();

			cpu_intc_mask_set(mask);
			if (counts < least[i]) {
				least[i] = counts;
			}
		}
	}

	for (unsigned int i = 0; i < ROWS; i++) {
		printf("COST %u %u %u %s\n", i, (unsigned)least[i], _rows[i].calls, _rows[i].name);
	}
	printf("done\n");

	_screen_show(least);

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
