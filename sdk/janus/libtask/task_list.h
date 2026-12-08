/**
 *    Name:         task_list.h
 *    Description:  A frame's task list (#570): tasks run in order once a frame, each a function with memory of its
 *                  own, added at the end or after another task and closed, also by itself while the list runs; and
 *                  a pool of work blocks of one size that a task takes and gives back. Both pools are Janus's memb
 *                  (mm/memb.h) over memory the program gives.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A program links it with LIBRARIES task:
 *
 *        #include <task_list.h>
 *
 *        typedef struct { int16_t x, dx; } ball_t;
 *
 *        // 32 tasks with 64 bytes of memory each, 16 blocks of 256 bytes.
 *        TASK_LIST_STORAGE(_storage, 32, 64, 16, 256);
 *        static task_list_t _tasks;
 *
 *        static void
 *        _ball(task_t *task)
 *        {
 *            ball_t * const ball = task_memory(task);
 *
 *            ball->x += ball->dx;
 *            if (ball->x > 320) {
 *                task_close(task);       // the run goes on with the task after it
 *            }
 *        }
 *
 *        task_list_init(&_tasks, &_storage);
 *        ball_t * const ball = task_memory(task_list_add(&_tasks, _ball));
 *        ball->dx = 2;
 *        for (;;) {
 *            task_list_run(&_tasks);    // once a frame, where the program wants it
 *            ...
 *        }
 *
 *    Nothing runs the list but task_list_run: no interrupt and no sync call of Janus calls it.
 *
 *    THE RUN. task_list_run calls the function of each task in the list, from the first along the list, with the
 *    task itself as its argument; while a function runs, task_list_running gives its task. The run goes on with
 *    the task that follows the running one when its function returns:
 *    - a task added at the end during the run runs in that run, after the tasks before it;
 *    - a task added right after the running one runs right after it;
 *    - a task added after one that already ran, or before the running one, runs in the next run, not in this one;
 *    - a task closed before its turn doesn't run;
 *    - a running task that closes itself is followed by the task that followed it;
 *    - closing a task that already ran changes nothing in the rest of the run.
 *    The tasks stay in the list after the run: the next run calls the same ones, in the list's order.
 *    task_list_run from a task's function is not allowed (it asserts), nor task_list_init of a running list.
 *
 *    THE TASKS' ENTRIES. A list has task_count entries, each a task_t and memory_size bytes of the task's own
 *    memory (task_memory), at TASK_LIST_ALIGN. Adding a task takes an entry and closing it gives it back. The
 *    memory holds what its last holder left: task_list_init zeroes all of it, and nothing writes it after that but
 *    the program. With no entry free, an add returns NULL and changes nothing.
 *
 *    THE WORK BLOCKS. A list has block_count blocks of block_size bytes each, at TASK_LIST_ALIGN, all the
 *    program's: the library's link of a block taken is kept past its block_size bytes. A task takes a block with
 *    task_block_take and gives it back with task_block_give; closing a task gives back the blocks it holds, the
 *    last one taken first. A block holds what its last holder left (zero after task_list_init). With no block free,
 *    task_block_take returns NULL and changes nothing.
 *
 *    WHICH ENTRY OR BLOCK IS TAKEN. Each pool has a mark, as memb has (mm/memb.c): task_list_init puts it at the
 *    pool's first; a take returns the first free one at or after the mark, going past the last back to the first,
 *    and puts the mark on the one after it (the first, after the last); a give puts the mark on the one given
 *    back. So the takes from task_list_init on go 0, 1, 2... in address order, and the next take after a give
 *    returns what was given (after a close, the closed task's entry, and its block taken first).
 *    A closed task's entry can be the next one taken, also by the function that closed it: after task_close(task)
 *    a function doesn't touch task or its memory again.
 *
 *    THE COSTS. An add, a close (but for its blocks, one give each), a take and the run's step from one task to
 *    the next are a few loads and stores; a take, and an add, may look past taken entries up to the next free
 *    one (memb_alloc); task_block_give looks for the block among the task's, from its last one taken.
 *    //? Their cycles haven't been measured, on the native or on the console.
 */

#ifndef _TASK_TASK_LIST_H_
#define _TASK_TASK_LIST_H_

// The C library's headers first, as vram_pool.h has them.
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <mm/memb.h>

__BEGIN_DECLS

// The alignment of a task's memory and of a block: the compiler's largest (__BIGGEST_ALIGNMENT__, 4 on the
// SH-2's gcc), so any type the program keeps there is aligned.
#define TASK_LIST_ALIGN		__BIGGEST_ALIGNMENT__
#define TASK_LIST_ROUND(n)	((((n) + TASK_LIST_ALIGN - 1) / TASK_LIST_ALIGN) * TASK_LIST_ALIGN)

// The bytes one entry and one block take in their pools: a task_t and its memory; a block and the link kept past
// it.
#define TASK_LIST_TASK_SIZE(memory_size)	(TASK_LIST_ROUND(sizeof(task_t)) + TASK_LIST_ROUND(memory_size))
#define TASK_LIST_BLOCK_SIZE(block_size)	(TASK_LIST_ROUND(block_size) + TASK_LIST_ROUND(sizeof(void *)))

// Declares, static, the memory of a list of task_count tasks (1 or more) with memory_size bytes each and
// block_count blocks (0 or more) of block_size bytes, and a task_list_storage_t `name` that task_list_init takes.
// A program whose memory comes from elsewhere fills a task_list_storage_t itself, with the sizes above.
#define TASK_LIST_STORAGE(name, task_count, memory_size, block_count, block_size)                            \
static memb_ref_t __CONCAT(name, _task_refs)[(task_count)];                                                \
static uint8_t __CONCAT(name, _task_pool)[(task_count) * TASK_LIST_TASK_SIZE(memory_size)]                   \
    __aligned(TASK_LIST_ALIGN);                                                                              \
static memb_ref_t __CONCAT(name, _block_refs)[((block_count) <= 0) ? 1 : (block_count)];                   \
static uint8_t __CONCAT(name, _block_pool)[(((block_count) <= 0) ? 1 : (block_count)) *                      \
    TASK_LIST_BLOCK_SIZE(block_size)] __aligned(TASK_LIST_ALIGN);                                            \
static const task_list_storage_t name = {                                                                    \
	__CONCAT(name, _task_pool), __CONCAT(name, _task_refs), (task_count), (memory_size),                    \
	__CONCAT(name, _block_pool), __CONCAT(name, _block_refs), (block_count), (block_size)                   \
}

typedef struct task task_t;
typedef struct task_list task_list_t;

// A task's function: called once a run, with its own task.
typedef void (*task_func_t)(task_t *task);

// A task. The fields are the library's: task_next, task_memory and task_block_count read them.
struct task {
	task_t *next;
	task_t *prev;
	task_func_t func;
	task_list_t *list;	// NULL once closed
	void *blocks;		// the last block taken, whose link leads to the one taken before
	uint32_t block_count;
};

// The memory of a list (TASK_LIST_STORAGE): task_count entries of TASK_LIST_TASK_SIZE(memory_size) bytes at
// `tasks`, block_count blocks of TASK_LIST_BLOCK_SIZE(block_size) bytes at `blocks`, both at TASK_LIST_ALIGN, and
// a memb reference for each.
typedef struct task_list_storage {
	void *tasks;
	memb_ref_t *task_refs;
	uint32_t task_count;
	uint32_t memory_size;
	void *blocks;
	memb_ref_t *block_refs;
	uint32_t block_count;
	uint32_t block_size;
} task_list_storage_t;

// A list. The fields are the library's: the functions below read them.
struct task_list {
	task_t *first;
	task_t *last;
	task_t *running;	// the task whose function is running; NULL outside a run and once it closed itself
	task_t *run_next;	// the task the run goes on with
	bool in_run;
	uint32_t count;
	uint32_t block_link;	// where a block's link is, from its start
	memb_t tasks;
	memb_t blocks;
};

// Empties the list and frees every entry and block, with both marks at their pool's first; zeroes the storage's
// pools. Not of a list while it runs.
void task_list_init(task_list_t *list, const task_list_storage_t *storage);

// Adds a task with func at the end of the list and returns it, or NULL when no entry is free.
task_t *task_list_add(task_list_t *list, task_func_t func);

// Adds a task with func right after `after`, a task of this list, and returns it, or NULL when no entry is free.
// After the last, it is the new last.
task_t *task_list_add_after(task_list_t *list, task_t *after, task_func_t func);

// Takes the task out of its list and gives back its blocks, the last one taken first, then its entry.
void task_close(task_t *task);

// Calls every task's function, as THE RUN above says.
void task_list_run(task_list_t *list);

// A block for the task, or NULL when none is free.
void *task_block_take(task_t *task);

// Gives back a block the task holds. false, and nothing changes, when the block isn't one of the task's.
bool task_block_give(task_t *task, void *block);

// The tasks in the list; the entries free; the blocks free.
uint32_t task_list_count(const task_list_t *list);
uint32_t task_list_free_count(const task_list_t *list);
uint32_t task_list_block_free_count(const task_list_t *list);

static inline task_t * __always_inline
task_list_first(const task_list_t *list)
{
	return list->first;
}

// The task whose function is running, NULL outside a run and once that task closed itself.
static inline task_t * __always_inline
task_list_running(const task_list_t *list)
{
	return list->running;
}

// The task after this one in its list, NULL after the last.
static inline task_t * __always_inline
task_next(const task_t *task)
{
	return task->next;
}

// The task's own memory: the storage's memory_size bytes, at TASK_LIST_ALIGN.
static inline void * __always_inline
task_memory(task_t *task)
{
	return (void *)((uintptr_t)task + TASK_LIST_ROUND(sizeof(task_t)));
}

// The blocks the task holds.
static inline uint32_t __always_inline
task_block_count(const task_t *task)
{
	return task->block_count;
}

__END_DECLS

#endif /* !_TASK_TASK_LIST_H_ */
