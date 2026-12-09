/**
 *    Name:         main.c
 *    Description:  libtask's task list and work blocks (#570) on the native: lists run through adds at the end and
 *                  after a task, closes from inside and outside the running task, the entries and the blocks taken
 *                  until none is free and given back. The program writes what each run called, each list's order,
 *                  the counts and the entries and blocks taken to Mednafen's debug port; task_list.py checks every
 *                  line against what task_list.h's rules give.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>
#include <string.h>

#include <task_list.h>

// Each line goes out whole: dbgio keeps what it is given until a flush.
#define PRINT(...)	do { dbgio_printf(__VA_ARGS__); dbgio_flush(); } while (0)

// The list's size: few enough that the scenarios empty both pools.
#define TEST_TASKS		8
#define TEST_BLOCKS		8
#define TEST_BLOCK_SIZE		32

// What a task does in its first run (one time: the action is cleared once done).
typedef enum {
	ACTION_NONE,
	ACTION_CLOSE_SELF,
	ACTION_CLOSE_TARGET,
	ACTION_ADD_AFTER_SELF,
	ACTION_ADD_AFTER_TARGET,
	ACTION_ADD_END,
	ACTION_CLOSE_SELF_ADD_END
} action_t;

typedef struct {
	char id;
	char new_id;
	uint8_t action;
	task_t *target;
} memory_t;

TASK_LIST_STORAGE(_storage, TEST_TASKS, sizeof(memory_t), TEST_BLOCKS, TEST_BLOCK_SIZE);
static task_list_t _list;

// The ids each run called, in order.
static char _called[32];
static uint32_t _called_count;

static void _task(task_t *task);

static uint32_t
_entry_index(const task_t *task)
{
	return ((uintptr_t)task - (uintptr_t)_storage.tasks) / TASK_LIST_TASK_SIZE(sizeof(memory_t));
}

static uint32_t
_block_index(const void *block)
{
	return ((uintptr_t)block - (uintptr_t)_storage.blocks) / TASK_LIST_BLOCK_SIZE(TEST_BLOCK_SIZE);
}

static memory_t *
_memory(task_t *task)
{
	return task_memory(task);
}

// A task with id and action, added at the end (after == NULL) or after `after`; prints the entry it took.
static task_t *
_add(char id, task_t *after, action_t action, task_t *target, char new_id)
{
	task_t * const task = (after == NULL) ? task_list_add(&_list, _task) :
	    task_list_add_after(&_list, after, _task);

	if (task == NULL) {
		PRINT("task_list entry %c: none\n", id);
		return NULL;
	}

	memory_t * const memory = _memory(task);
	memory->id = id;
	memory->new_id = new_id;
	memory->action = action;
	memory->target = target;

	PRINT("task_list entry %c: %lu\n", id, (unsigned long)_entry_index(task));

	return task;
}

static void
_task(task_t *task)
{
	memory_t * const memory = _memory(task);

	_called[_called_count++] = memory->id;
	if (task_list_running(&_list) != task) {
		_called[_called_count++] = '?';
	}

	const uint8_t action = memory->action;
	memory->action = ACTION_NONE;

	switch (action) {
	case ACTION_CLOSE_SELF:
		task_close(task);
		// Closed: task_list_running gives no task.
		if (task_list_running(&_list) != NULL) {
			_called[_called_count++] = '?';
		}
		break;
	case ACTION_CLOSE_TARGET:
		task_close(memory->target);
		break;
	case ACTION_ADD_AFTER_SELF:
		(void)_add(memory->new_id, task, ACTION_NONE, NULL, 0);
		break;
	case ACTION_ADD_AFTER_TARGET:
		(void)_add(memory->new_id, memory->target, ACTION_NONE, NULL, 0);
		break;
	case ACTION_ADD_END:
		(void)_add(memory->new_id, NULL, ACTION_NONE, NULL, 0);
		break;
	case ACTION_CLOSE_SELF_ADD_END: {
		const char new_id = memory->new_id;

		task_close(task);
		(void)_add(new_id, NULL, ACTION_NONE, NULL, 0);
		break;
	}
	default:
		break;
	}
}

static void
_run(const char *label)
{
	_called_count = 0;
	task_list_run(&_list);
	_called[_called_count] = '\0';

	PRINT("task_list run %s: %s%s\n", label, _called,
	    (task_list_running(&_list) != NULL) ? " running-left" : "");
}

static void
_walk(const char *label)
{
	char ids[TEST_TASKS + 1];
	uint32_t count = 0;

	for (task_t *task = task_list_first(&_list); (task != NULL) && (count < TEST_TASKS); task = task_next(task)) {
		ids[count++] = _memory(task)->id;
	}
	ids[count] = '\0';

	PRINT("task_list list %s: %s\n", label, ids);
}

static void
_counts(const char *label)
{
	PRINT("task_list count %s: list %lu free %lu blocks %lu\n", label,
	    (unsigned long)task_list_count(&_list), (unsigned long)task_list_free_count(&_list),
	    (unsigned long)task_list_block_free_count(&_list));
}

// True when every byte of [p, p + size) is 0.
static bool
_zero(const void *p, uint32_t size)
{
	const uint8_t *b = p;

	for (uint32_t i = 0; i < size; i++) {
		if (b[i] != 0) {
			return false;
		}
	}

	return true;
}

// Adds at the end and after a task, closes from outside a run, and takes every entry.
static void
_scenario_order(void)
{
	task_list_init(&_list, &_storage);
	_counts("init");

	task_t * const a = task_list_add(&_list, _task);
	PRINT("task_list zero memory: %d\n", _zero(task_memory(a), sizeof(memory_t)) ? 1 : 0);
	_memory(a)->id = 'A';
	PRINT("task_list entry A: %lu\n", (unsigned long)_entry_index(a));
	task_t * const b = _add('B', NULL, ACTION_NONE, NULL, 0);
	task_t * const c = _add('C', NULL, ACTION_NONE, NULL, 0);
	_walk("abc");
	_run("abc");
	_counts("abc");

	(void)_add('D', a, ACTION_NONE, NULL, 0);
	task_t * const e = _add('E', c, ACTION_NONE, NULL, 0);
	_walk("after");
	_run("after");

	task_close(b);
	task_close(a);
	task_close(e);
	_walk("closed");
	_run("closed");
	_counts("closed");

	(void)_add('F', NULL, ACTION_NONE, NULL, 0);
	(void)_add('G', NULL, ACTION_NONE, NULL, 0);
	(void)_add('H', NULL, ACTION_NONE, NULL, 0);
	(void)_add('I', NULL, ACTION_NONE, NULL, 0);
	(void)_add('J', NULL, ACTION_NONE, NULL, 0);
	(void)_add('K', NULL, ACTION_NONE, NULL, 0);
	(void)_add('L', NULL, ACTION_NONE, NULL, 0);
	_walk("full");
	_counts("full");
}

// Closes and adds from inside the running task.
static void
_scenario_inside(void)
{
	task_list_init(&_list, &_storage);

	(void)_add('A', NULL, ACTION_CLOSE_SELF, NULL, 0);
	(void)_add('B', NULL, ACTION_ADD_AFTER_SELF, NULL, 'X');
	task_t * const c = _add('C', NULL, ACTION_CLOSE_TARGET, NULL, 0);
	task_t * const d = _add('D', NULL, ACTION_NONE, NULL, 0);
	(void)_add('E', NULL, ACTION_CLOSE_TARGET, c, 0);
	(void)_add('F', NULL, ACTION_ADD_END, NULL, 'Y');
	_memory(c)->target = d;

	_run("inside1");
	_walk("inside1");
	_counts("inside1");
	_run("inside2");
}

// The edges: the next task, the last one, closed; the last closing itself and adding; an add after a task that ran.
static void
_scenario_edges(void)
{
	task_list_init(&_list, &_storage);

	task_t * const p = _add('P', NULL, ACTION_CLOSE_TARGET, NULL, 0);
	task_t * const q = _add('Q', NULL, ACTION_NONE, NULL, 0);
	_memory(p)->target = q;
	_run("closenext");
	_walk("closenext");

	(void)_add('R', NULL, ACTION_ADD_END, NULL, 'S');
	_run("lastadds");
	_walk("lastadds");

	(void)_add('T', NULL, ACTION_CLOSE_SELF_ADD_END, NULL, 'U');
	_run("lastcloses");
	_walk("lastcloses");

	(void)_add('V', NULL, ACTION_ADD_AFTER_TARGET, p, 'W');
	_run("afterran1");
	_walk("afterran1");
	_run("afterran2");
	_counts("edges");
}

static void
_take(task_t *task, char id)
{
	void * const block = task_block_take(task);

	if (block == NULL) {
		PRINT("task_list take %c: none\n", id);
	} else {
		PRINT("task_list take %c: %lu\n", id, (unsigned long)_block_index(block));
	}
}

static void *
_block(uint32_t index)
{
	return (void *)((uintptr_t)_storage.blocks + (index * TASK_LIST_BLOCK_SIZE(TEST_BLOCK_SIZE)));
}

static void
_give(task_t *task, char id, uint32_t index)
{
	PRINT("task_list give %c %lu: %d\n", id, (unsigned long)index, task_block_give(task, _block(index)) ? 1 : 0);
}

// The blocks: emptied, given back one by one and with a close, from outside and inside a run, and refilled.
static void
_scenario_blocks(void)
{
	task_list_init(&_list, &_storage);

	task_t * const p = _add('P', NULL, ACTION_NONE, NULL, 0);
	PRINT("task_list zero blocks: %d\n",
	    _zero(_storage.blocks, TEST_BLOCKS * TASK_LIST_BLOCK_SIZE(TEST_BLOCK_SIZE)) ? 1 : 0);
	for (uint32_t i = 0; i <= TEST_BLOCKS; i++) {
		_take(p, 'P');
	}
	_counts("taken");

	(void)memset(_block(3), 0xA5, TEST_BLOCK_SIZE);
	_give(p, 'P', 3);
	_counts("gave3");
	_take(p, 'P');
	PRINT("task_list kept 3: %d\n", (((const uint8_t *)_block(3))[TEST_BLOCK_SIZE - 1] == 0xA5) ? 1 : 0);

	_give(p, 'P', 5);
	_give(p, 'P', 2);
	_take(p, 'P');
	_take(p, 'P');

	task_t * const q = _add('Q', NULL, ACTION_NONE, NULL, 0);
	_give(q, 'Q', 0);
	_take(q, 'Q');
	PRINT("task_list held P %lu Q %lu\n", (unsigned long)task_block_count(p),
	    (unsigned long)task_block_count(q));

	task_close(p);
	_counts("closedP");
	for (uint32_t i = 0; i < TEST_BLOCKS; i++) {
		_take(q, 'Q');
	}
	_counts("refilled");

	(void)_add('R', NULL, ACTION_CLOSE_TARGET, q, 0);
	_run("blocks");
	_counts("closedQ");
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_MEDNAFEN_DEBUG);

	vdp2_sync();
	vdp2_sync_wait();

	_scenario_order();
	_scenario_inside();
	_scenario_edges();
	_scenario_blocks();

	PRINT("task_list done\n");

	for (;;) {
	}
}
