/**
 *    Name:         task_list.h
 *    Description:  A frame's task list (#570): tasks run in order once a frame, each a function with memory of its
 *                  own, added at the end or after another task and closed, also by itself while the list runs; and
 *                  a pool of work blocks of one size that a task takes and gives back. Both pools are Janus's memb
 *                  (mm/memb.h) over memory the program gives. And a list over the caller's memory (#578): its links
 *                  at the caller's offsets, its pools the caller's free stacks, its run from the running entry's link.
 *    Version:      0.2.4
 *    Created:      08-12-2026
 *    Modified:     18-12-2026 (0.2.4: examples under ### Example, which clangd's hover shows as a title, #867; an
 *                  example for every function, #44);
 *                  13-12-2026 (0.2.3: a doc comment for every public name, #44);
 *                  08-12-2026 (0.2.0: a list over the caller's memory, #578)
 *                  09-12-2026 (0.2.1: each free stack bounded by its capacity, an add's link a call of its own, #578)
 *                  09-12-2026 (0.2.2: the guard's comment, after the console's answer, #364)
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
 *
 *    The master SH-2's cycles with the code in the cache, on the native (sdk/tests/task_list_cost.py, #620):
 *        task_list_add                              96    past 30 taken entries       590
 *        task_list_add_after                       113
 *        task_close, a task with no block          259    holding one block           429
 *        task_list_run, one step to the next task   17    a run of one task            54
 *        task_block_take                            83
 *        task_block_give, the last block taken     210    behind 15 taken after it    350 to 382
 *    //? Not measured on the console (#439 runs the disc there).
 */

/**
 * @file
 * @brief A frame's task list (#570): tasks run in order once a frame, each a function with memory of its own, added at
 * the end or after another task and closed, also by itself while the list runs; and a pool of work blocks of one size
 * that a task takes and gives back. Both pools are Janus's memb (mm/memb.h) over memory the program gives. And a list
 * over the caller's memory (#578): its links at the caller's offsets, its pools the caller's free stacks, its run from
 * the running entry's link.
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

/// The alignment of a task's memory and of a block: the compiler's largest (__BIGGEST_ALIGNMENT__, 4 on the
/// SH-2's gcc), so any type the program keeps there is aligned.
#define TASK_LIST_ALIGN		__BIGGEST_ALIGNMENT__
/** Rounds a byte count up to the next multiple of TASK_LIST_ALIGN, so a task's memory or a block starts aligned. */
#define TASK_LIST_ROUND(n)	((((n) + TASK_LIST_ALIGN - 1) / TASK_LIST_ALIGN) * TASK_LIST_ALIGN)

/// The bytes one entry and one block take in their pools: a task_t and its memory; a block and the link kept past
/// it.
#define TASK_LIST_TASK_SIZE(memory_size)	(TASK_LIST_ROUND(sizeof(task_t)) + TASK_LIST_ROUND(memory_size))
/**
 * The bytes one block takes in its pool: block_size rounded up, plus a pointer-sized link kept past it for the chain.
 */
#define TASK_LIST_BLOCK_SIZE(block_size)	(TASK_LIST_ROUND(block_size) + TASK_LIST_ROUND(sizeof(void *)))

/// Declares, static, the memory of a list of task_count tasks (1 or more) with memory_size bytes each and
/// block_count blocks (0 or more) of block_size bytes, and a task_list_storage_t `name` that task_list_init takes.
/// A program whose memory comes from elsewhere fills a task_list_storage_t itself, with the sizes above.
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

/** A task in a list: its links, its function, its list, and the blocks it holds. */
typedef struct task task_t;
/** A list of tasks: the entries, the free-entry pool, the block pool, and the run's state. */
typedef struct task_list task_list_t;

/// A task's function: called once a run, with its own task.
typedef void (*task_func_t)(task_t *task);

/// A task. The fields are the library's: task_next, task_memory and task_block_count read them.
struct task {
	/** The task after this one in the list, NULL after the last. */
	task_t *next;
	/** The task before this one in the list, NULL before the first. */
	task_t *prev;
	/** The function the run calls for this task. */
	task_func_t func;
	task_list_t *list;	///< NULL once closed
	void *blocks;		///< the last block taken, whose link leads to the one taken before
	/** How many blocks the task holds; closing the task gives them all back, last taken first. */
	uint32_t block_count;
};

/// The memory of a list (TASK_LIST_STORAGE): task_count entries of TASK_LIST_TASK_SIZE(memory_size) bytes at
/// `tasks`, block_count blocks of TASK_LIST_BLOCK_SIZE(block_size) bytes at `blocks`, both at TASK_LIST_ALIGN, and
/// a memb reference for each.
typedef struct task_list_storage {
	/**
	 * The task entry pool: task_count entries of TASK_LIST_TASK_SIZE(memory_size) bytes each, at TASK_LIST_ALIGN.
	 */
	void *tasks;
	/** One memb reference per task entry, tracking which entries are free. */
	memb_ref_t *task_refs;
	/** The number of task entries in the pool. */
	uint32_t task_count;
	/** The bytes of each task's own memory, past its task_t header. */
	uint32_t memory_size;
	/** The block pool: block_count blocks of TASK_LIST_BLOCK_SIZE(block_size) bytes each, at TASK_LIST_ALIGN. */
	void *blocks;
	/** One memb reference per block, tracking which blocks are free. */
	memb_ref_t *block_refs;
	/** The number of blocks in the pool. */
	uint32_t block_count;
	/** The bytes each block holds, before the link kept past it. */
	uint32_t block_size;
} task_list_storage_t;

/// A list. The fields are the library's: the functions below read them.
struct task_list {
	/** The first task in the list, NULL when empty. */
	task_t *first;
	/** The last task in the list, NULL when empty. */
	task_t *last;
	task_t *running;	///< the task whose function is running; NULL outside a run and once it closed itself
	task_t *run_next;	///< the task the run goes on with
	/** True while task_list_run is calling task functions. */
	bool in_run;
	/** The number of tasks currently in the list. */
	uint32_t count;
	uint32_t block_link;	///< where a block's link is, from its start
	/** The memb allocator that manages the task entry pool. */
	memb_t tasks;
	/** The memb allocator that manages the block pool. */
	memb_t blocks;
};

/// Empties the list and frees every entry and block, with both marks at their pool's first; zeroes the storage's
/// pools. Not of a list while it runs.
///
/// @param list The list to initialise.
/// @param storage The pools and sizes the list draws from.
///
/// ### Example
/// @code{.c}
/// TASK_LIST_STORAGE(store, 32, 64, 16, 256);	// 32 tasks of 64 bytes, 16 blocks of 256
/// static task_list_t tasks;
/// task_list_init(&tasks, &store);
/// @endcode
void task_list_init(task_list_t *list, const task_list_storage_t *storage);

/// Adds a task with func at the end of the list and returns it, or NULL when no entry is free.
///
/// @param list The list to add to.
/// @param func The function the new task runs.
/// @return The new task, or NULL when no entry is free.
///
/// ### Example
/// @code{.c}
/// static void ball_step(task_t *task)
/// {
/// 	int16_t *x = task_memory(task);
/// 	*x += 2;
/// }
///
/// static void start(task_list_t *tasks)
/// {
/// 	task_t *ball = task_list_add(tasks, ball_step);
/// 	if (ball != NULL) {
/// 		*(int16_t *)task_memory(ball) = 0;	// its memory, set before its first run
/// 	}
/// }
/// @endcode
task_t *task_list_add(task_list_t *list, task_func_t func);

/// Adds a task with func right after `after`, a task of this list, and returns it, or NULL when no entry is free.
/// After the last, it is the new last.
///
/// @param list The list to add to.
/// @param after The task to insert after.
/// @param func The function the new task runs.
/// @return The new task, or NULL when no entry is free.
///
/// ### Example
/// @code{.c}
/// static void draw_shadow(task_t *task) { (void)task; }
///
/// static void add_shadow(task_list_t *tasks, task_t *ball)
/// {
/// 	// runs right after ball in each task_list_run()
/// 	task_t *shadow = task_list_add_after(tasks, ball, draw_shadow);
/// 	if (shadow == NULL) {
/// 		// no free task
/// 	}
/// }
/// @endcode
task_t *task_list_add_after(task_list_t *list, task_t *after, task_func_t func);

/// Takes the task out of its list and gives back its blocks, the last one taken first, then its entry.
///
/// @param task The task to close, freeing its blocks and its entry.
///
/// ### Example
/// @code{.c}
/// static void ball_step(task_t *task)
/// {
/// 	int16_t *x = task_memory(task);
/// 	if (++*x > 320) {
/// 		task_close(task);	// off the screen: its memory and blocks go back
/// 	}
/// }
/// @endcode
void task_close(task_t *task);

/// Calls every task's function, as THE RUN above says.
///
/// @param list The list to run.
///
/// ### Example
/// @code{.c}
/// TASK_LIST_STORAGE(store, 32, 64, 16, 256);
/// static task_list_t tasks;
/// task_list_init(&tasks, &store);
/// for (;;) {
/// 	task_list_run(&tasks);	// each task's function once, in the list's order
/// }
/// @endcode
void task_list_run(task_list_t *list);

/// A block for the task, or NULL when none is free.
///
/// @param task The task that takes the block.
/// @return The block, or NULL when none is free.
///
/// ### Example
/// @code{.c}
/// static void enemy_step(task_t *task)
/// {
/// 	void *path = task_block_take(task);	// held by the task until given back or closed
/// 	if (path == NULL) {
/// 		task_close(task);	// no free block
/// 	}
/// }
/// @endcode
void *task_block_take(task_t *task);

/// Gives back a block the task holds. false, and nothing changes, when the block isn't one of the task's.
///
/// @param task The task that gives the block back.
/// @param block The block to give back.
/// @return true when the block was the task's and is given back.
///
/// ### Example
/// @code{.c}
/// static void enemy_step(task_t *task)
/// {
/// 	void *path = task_block_take(task);
/// 	if (path != NULL) {
/// 		// path's bytes, then back to the free stack
/// 		task_block_give(task, path);
/// 	}
/// }
/// @endcode
bool task_block_give(task_t *task, void *block);

/// The tasks in the list; the entries free; the blocks free.
///
/// @param list The list to query.
/// @return The number of tasks in the list.
///
/// ### Example
/// @code{.c}
/// extern task_list_t tasks;
/// uint32_t live = task_list_count(&tasks);
/// @endcode
uint32_t task_list_count(const task_list_t *list);
/**
 * The number of task entries not currently taken.
 *
 * @param list The list to query.
 *
 * @return The number of free entries, from 0 to the pool's task_count.
 *
 * ### Example
 * @code{.c}
 * extern task_list_t my_list; // the program's own
 * task_list_free_count(&my_list);
 * @endcode
 */
uint32_t task_list_free_count(const task_list_t *list);
/**
 * The number of blocks not currently taken.
 *
 * @param list The list to query.
 *
 * @return The number of free blocks, from 0 to the pool's block_count.
 *
 * ### Example
 * @code{.c}
 * extern task_list_t my_list; // the program's own
 * task_list_block_free_count(&my_list);
 * @endcode
 */
uint32_t task_list_block_free_count(const task_list_t *list);

/**
 * The first task in the list, or NULL when the list is empty.
 *
 * @param list The list to query.
 *
 * @return The first task_t in the list, or NULL.
 *
 * ### Example
 * @code{.c}
 * extern task_list_t my_list; // the program's own
 * task_t *t = task_list_first(&my_list);
 * @endcode
 */
static inline task_t * __always_inline
task_list_first(const task_list_t *list)
{
	return list->first;
}

/// The task whose function is running, NULL outside a run and once that task closed itself.
///
/// @param list The list to query.
/// @return The task whose function is running, or NULL.
///
/// ### Example
/// @code{.c}
/// static task_list_t tasks;
///
/// static void step(task_t *task)
/// {
/// 	// inside task_list_run(), the task that runs is the one called
/// 	bool self = (task_list_running(&tasks) == task);
/// }
/// @endcode
static inline task_t * __always_inline
task_list_running(const task_list_t *list)
{
	return list->running;
}

/// The task after this one in its list, NULL after the last.
///
/// @param task The task to follow.
/// @return The next task in the list, or NULL after the last.
///
/// ### Example
/// @code{.c}
/// static void leader_step(task_t *task)
/// {
/// 	task_t *follower = task_next(task);	// the one after it in the list, or NULL
/// 	if (follower != NULL) {
/// 		task_close(follower);
/// 	}
/// }
/// @endcode
static inline task_t * __always_inline
task_next(const task_t *task)
{
	return task->next;
}

/// The task's own memory: the storage's memory_size bytes, at TASK_LIST_ALIGN.
///
/// @param task The task whose memory is returned.
/// @return The task's own memory, storage's memory_size bytes at TASK_LIST_ALIGN.
///
/// ### Example
/// @code{.c}
/// typedef struct { int16_t x, dx; } ball_t;
///
/// static void ball_step(task_t *task)
/// {
/// 	ball_t *ball = task_memory(task);
/// 	ball->x += ball->dx;
/// }
/// @endcode
static inline void * __always_inline
task_memory(task_t *task)
{
	return (void *)((uintptr_t)task + TASK_LIST_ROUND(sizeof(task_t)));
}

/// The blocks the task holds.
///
/// @param task The task to query.
/// @return The number of blocks the task holds.
///
/// ### Example
/// @code{.c}
/// static void step(task_t *task)
/// {
/// 	if (task_block_count(task) == 0) {
/// 		void *block = task_block_take(task);
/// 	}
/// }
/// @endcode
static inline uint32_t __always_inline
task_block_count(const task_t *task)
{
	return task->block_count;
}

/*
 *    A LIST OVER THE CALLER'S MEMORY (#578). Everything above is a list that keeps its own memory: task_t entries,
 *    its heads in task_list_t, memb's pools. A program whose entries are already a structure of its own, or that
 *    wants its heads and its free entries where it can read them, describes them in a task_list_memory_t instead,
 *    and calls the task_list_memory_* functions below with it:
 *
 *        typedef struct actor { struct actor *next, *back; void (*func)(void); block_t *blocks; ... } actor_t;
 *
 *        static actor_t _actors[64];
 *        static actor_t *_free[64];
 *        static uint16_t _free_count;
 *        static const uint16_t _free_capacity = 64;
 *        static actor_t *_first, *_last, *_now;
 *        static const task_list_memory_t _list = {
 *            .entries = _actors, .entry_size = sizeof(actor_t),
 *            .entry_stack = { (void **)_free, &_free_count, &_free_capacity },
 *            .first = (void **)&_first, .last = (void **)&_last, .running = (void **)&_now,
 *            .layout = { offsetof(actor_t, next), offsetof(actor_t, back), offsetof(actor_t, func),
 *                offsetof(actor_t, blocks), offsetof(block_t, next) },
 *            .options = TASK_LIST_FUNC_NO_ARGUMENT
 *        };
 *
 *        task_list_memory_start(&_list, 64, 0);
 *        task_list_memory_add(&_list, _walk);
 *        task_list_memory_run(&_list);
 *
 *    The functions are inline: with the description a constant, as above, the compiler folds its offsets and
 *    options into each call.
 *
 *    - THE MEMORY. The entries are the caller's array, entry_size bytes apart, and so are the blocks. The list writes
 *      in an entry only its links, at the offsets the layout gives (next_at, prev_at, func_at, blocks_at), and in a
 *      block only its chain link (block_next_at); the rest of each is the program's, and task_list_memory_start
 *      writes no byte of either array. The heads and the running entry are the caller's pointers, written where
 *      `first`, `last` and `running` point. The description itself is never written.
 *    - THE LINKS. An add writes the new entry's blocks link NULL, its func, its prev and its next, then links it in:
 *      at the end, the last's next (or first) and then last; after `after`, the next one's prev (or last) and then
 *      after's next, `after`'s own next taken as it is, without looking for `after` in the list. An unlink reads the
 *      entry's own next and prev and writes the one before's next (or first), then the one after's prev (or last);
 *      it doesn't write the entry's own links and doesn't look for it in the list: an entry never linked is unlinked
 *      through whatever its links hold. Nothing is checked. task_list_memory_link and task_list_memory_link_after
 *      do an add's writes for an entry the caller already holds: an add is the entry's take and then its link.
 *    - THE FREE STACK. Each pool is a stack of the caller's (task_stack_t), in place of memb's mark: slots, an array
 *      of pointers, its count and its capacity, two 16-bit words, all where the caller says. A take refuses a count
 *      of 0 or one above the capacity, returning NULL with the count left; otherwise it subtracts one from the count
 *      and returns the slot the count then names. A give refuses a count at or above the capacity, returning false
 *      with nothing written; otherwise it writes the slot the count names and adds one to the count, returning true.
 *      So the last given back is the first taken, and no slot from the capacity on is read or written. Nothing else
 *      is checked: an entry given back twice is in two slots. task_list_memory_start fills each stack with its pool,
 *      slot i the pool's entry i, up to its capacity, and sets its count.
 *    - THE RUN. task_list_memory_run keeps nothing of its own: it writes each entry at `running` before calling its
 *      function and goes on with that entry's next link as it is when the function returns. An entry added at the
 *      end or right after the running one runs in this run; one added after an entry already run, in the next; one
 *      unlinked before its turn doesn't run. A running entry that unlinks itself is followed by what its own next
 *      still holds (the unlink doesn't write it): the entry after it, or, if that one was unlinked after it, still
 *      that one. `running` keeps the last entry that ran, and an empty run writes nothing. A function may run the
 *      list again.
 *    - THE FUNCTION. The function at func_at is called with its entry (a void (*)(void *) stored as a
 *      task_entry_func_t), or, with TASK_LIST_FUNC_NO_ARGUMENT, with nothing: it finds its entry at `running`.
 *    - THE BLOCKS. task_list_memory_block_take takes a block from its pool and writes its chain link NULL: a chain of
 *      one, which the program links where it wants (an entry's blocks link, another block's chain link).
 *      task_list_memory_block_give gives back one block; task_list_memory_block_chain_give a chain, from the block
 *      given along each one's chain link, each link read after its block is given back, and stops at the first
 *      block its stack refuses, which it returns: NULL when the whole chain went back.
 *    - THE LINK WRITES ALONE (TASK_LIST_LINK_WRITES_ALONE). An entry whose links hold no address of the list's
 *      (never linked, or memory the program wrote) sends the writes to its neighbours' links wherever its links
 *      point. On the SH-2 a write that takes an address error (a longword at an address that isn't a multiple of 4:
 *      SH7604 Hardware Manual, section 4.3.2, "CPU Address Errors") is taken late: the CPU completes one more
 *      instruction after it, two after a word write at an odd address in the first half of its fetch longword, one
 *      more when the write is in a delay slot (measured on the console, #162, #233; docs/decisions.md). With this
 *      option each write to a link of an entry reached through another entry's link (an unlink's two, the next
 *      one's prev in an add after) is one instruction of its own, never in a delay slot, with no other memory access
 *      moved across it, followed by TASK_LIST_LINK_GUARD instructions that write nothing: if it errs, it is the last
 *      write that reaches memory. Without it each is plain C, which the compiler may put in a delay slot with the next
 *      write after it.
 *    - THE COSTS. With a constant description each link is a load or store at a fixed offset, a stack's take or give
 *      a few loads and stores, and a guarded write TASK_LIST_LINK_GUARD cycles more. //? Measured only on the native
 *      (#578's report, docs/decisions.md), not on the console.
 */

/// A free stack: slots[], its count and its capacity, all the caller's (THE FREE STACK).
typedef struct task_stack {
	/** The array of pointers to free entries or blocks; a take reads one, a give writes one. */
	void **slots;
	/** The number of free slots currently held; a take decrements it, a give increments it. */
	uint16_t *count;
	/**
	 * The maximum number of slots the array holds; a take refuses a count of 0 or one above the capacity, and a
	 * give refuses a count at or above the capacity.
	 */
	const uint16_t *capacity;
} task_stack_t;

/// Where an entry's links are, in bytes from its start, and a block's chain link from the block's start.
typedef struct task_list_layout {
	/** Byte offset from an entry's start to its next link. */
	uint16_t next_at;
	/** Byte offset from an entry's start to its previous link. */
	uint16_t prev_at;
	/** Byte offset from an entry's start to its function pointer. */
	uint16_t func_at;
	/** Byte offset from an entry's start to its blocks pointer. */
	uint16_t blocks_at;
	/** Byte offset from a block's start to its chain link. */
	uint16_t block_next_at;
} task_list_layout_t;

// The options of a list over the caller's memory.
#define TASK_LIST_FUNC_NO_ARGUMENT	0x0001	///< the function is called with no argument
#define TASK_LIST_LINK_WRITES_ALONE	0x0002	///< a neighbour's link written alone, the last write before an error

/// The instructions that write nothing after a link write alone. The console's answer (#364, sdk/tests/sh2_write_error
/// 0.1.0, 08-12-2026): a second write right after the one that errs goes out, in work RAM and in sound RAM, in a
/// slot's branch target too, so the guard is needed; a longword write lets one instruction complete, in a slot too,
/// and one more when a second write errs right after it. //? 4 is more than any count measured (two).
#define TASK_LIST_LINK_GUARD		4

/// A function of a list over the caller's memory, as func_at holds it.
typedef void (*task_entry_func_t)(void);

/// A list over the caller's memory: where its entries, blocks, heads, free stacks and links are, and its options.
typedef struct task_list_memory {
	/** Base address of the entry pool in the caller's memory. */
	void *entries;
	/** Size in bytes of one entry in the entry pool. */
	uint32_t entry_size;
	/** Base address of the block pool in the caller's memory. */
	void *blocks;
	/** Size in bytes of one block in the block pool. */
	uint32_t block_size;
	/** Free stack for entries: its slots, count and capacity live in the caller's memory. */
	task_stack_t entry_stack;
	/** Free stack for blocks: its slots, count and capacity live in the caller's memory. */
	task_stack_t block_stack;
	/** Pointer to the caller's variable holding the address of the list's first entry. */
	void **first;
	/** Pointer to the caller's variable holding the address of the list's last entry. */
	void **last;
	/** Pointer to the caller's variable holding the address of the last entry that ran. */
	void **running;
	/** Where each entry's links and each block's chain link sit, as byte offsets from the entry or block start. */
	task_list_layout_t layout;
	/** Bitmask of TASK_LIST_FUNC_NO_ARGUMENT and TASK_LIST_LINK_WRITES_ALONE. */
	uint32_t options;
} task_list_memory_t;

// A link, a head or a slot, read and written as a pointer whatever the caller's type there is: may_alias, so
// -fstrict-aliasing doesn't move these accesses past the caller's own.
typedef void *__task_link_t __may_alias;
typedef task_entry_func_t __task_func_link_t __may_alias;

#define __TASK_LIST_STR(x)	#x
#define __TASK_LIST_XSTR(x)	__TASK_LIST_STR(x)

static inline __task_link_t * __always_inline
__task_link_at(const void *base, uint32_t at)
{
	return (__task_link_t *)((uintptr_t)base + at);
}

static inline void * __always_inline
__task_link_get(const void *base, uint32_t at)
{
	return *__task_link_at(base, at);
}

static inline void __always_inline
__task_link_put(void *where, void *value)
{
	*(__task_link_t *)where = value;
}

// A neighbour's link: alone or plain C (THE LINK WRITES ALONE). Alone, one mov.l of its own, which GCC never puts in
// a delay slot, the "memory" clobber keeping every other access on its side, and the guard after it.
static inline void __always_inline
__task_link_neighbour(const task_list_memory_t *memory, void *base, uint32_t at, void *value)
{
	__task_link_t * const where = __task_link_at(base, at);

	if ((memory->options & TASK_LIST_LINK_WRITES_ALONE) != 0) {
		__asm__ volatile (
			"mov.l	%1,@%0\n"
			"\t.rept	" __TASK_LIST_XSTR(TASK_LIST_LINK_GUARD) "\n"
			"\tnop\n"
			"\t.endr"
			: : "r" (where), "r" (value) : "memory");
	} else {
		*where = value;
	}
}

/// The last given back; NULL, with the count left, at a count of 0 or above the capacity (THE FREE STACK).
///
/// @param stack The free stack to take from.
/// @return The last given back, or NULL when the count is 0 or above the capacity.
///
/// ### Example
/// @code{.c}
/// static void *slots[8];
/// static uint16_t count;
/// static const uint16_t capacity = 8;
/// static uint8_t items[8][32];
/// const task_stack_t stack = { slots, &count, &capacity };
/// task_stack_fill(&stack, items, sizeof items[0], 8);
/// void *item = task_stack_take(&stack);	// NULL when the stack is empty
/// @endcode
static inline void * __always_inline
task_stack_take(const task_stack_t *stack)
{
	// One compare for both refusals: at a count of 0 the count less one is 0xFFFF, at or above any capacity.
	const uint16_t count = (uint16_t)(*stack->count - 1);

	if (count >= *stack->capacity) {
		return NULL;
	}

	*stack->count = count;

	return ((__task_link_t *)stack->slots)[count];
}

/// The item at the slot the count names, then the count plus one; false, with nothing written, at a count at or above
/// the capacity (THE FREE STACK).
///
/// @param stack The free stack to give to.
/// @param item The item to put back.
/// @return true when the item was placed and the count incremented.
///
/// ### Example
/// @code{.c}
/// extern const task_stack_t stack;	// filled as task_stack_take's example does
/// void *item = task_stack_take(&stack);
/// if (item != NULL && !task_stack_give(&stack, item)) {
/// 	// full: the stack holds its capacity already
/// }
/// @endcode
static inline bool __always_inline
task_stack_give(const task_stack_t *stack, void *item)
{
	const uint16_t count = *stack->count;

	if (count >= *stack->capacity) {
		return false;
	}

	((__task_link_t *)stack->slots)[count] = item;
	*stack->count = (uint16_t)(count + 1);

	return true;
}

/// Slot i the item i of `items`, item_size bytes apart, for count items up to the capacity; the count set to that.
///
/// @param stack The free stack to fill.
/// @param items Base address of the items to fill with.
/// @param item_size Size in bytes of one item.
/// @param count Number of items to fill, capped at the capacity.
///
/// ### Example
/// @code{.c}
/// static void *slots[8];
/// static uint16_t count;
/// static const uint16_t capacity = 8;
/// static uint8_t items[8][32];
/// const task_stack_t stack = { slots, &count, &capacity };
/// task_stack_fill(&stack, items, sizeof items[0], 8);	// the 8 items, each 32 bytes
/// @endcode
static inline void __always_inline
task_stack_fill(const task_stack_t *stack, void *items, uint32_t item_size, uint32_t count)
{
	const uint32_t capacity = *stack->capacity;

	if (count > capacity) {
		count = capacity;
	}

	for (uint32_t i = 0; i < count; i++) {
		((__task_link_t *)stack->slots)[i] = (void *)((uintptr_t)items + (i * item_size));
	}

	*stack->count = (uint16_t)count;
}

/// Empties the list (first and last NULL) and fills each stack with its pool's entry_count entries and block_count
/// blocks, each up to its capacity; writes nothing else (not `running`, no byte of the entries or blocks).
///
/// @param memory The list description to start.
/// @param entry_count Number of entries to put in the free stack.
/// @param block_count Number of blocks to put in the free stack.
///
/// ### Example
/// @code{.c}
/// static uint8_t entry_pool[32 * 64] __aligned(4), block_pool[16 * 256] __aligned(4);
/// static void *entry_slots[32], *block_slots[16];
/// static uint16_t entry_count, block_count, entry_cap = 32, block_cap = 16;
/// static void *first_entry, *last_entry, *running_entry;
/// static const task_list_memory_t memory = {
/// 	.entries = entry_pool, .entry_size = 64, .blocks = block_pool, .block_size = 256,
/// 	.entry_stack = { entry_slots, &entry_count, &entry_cap },
/// 	.block_stack = { block_slots, &block_count, &block_cap },
/// 	.first = &first_entry, .last = &last_entry, .running = &running_entry,
/// 	.layout = { .next_at = 0, .prev_at = 4, .func_at = 8, .blocks_at = 12, .block_next_at = 0 },
/// };
/// task_list_memory_start(&memory, 32, 16);
/// @endcode
static inline void __always_inline
task_list_memory_start(const task_list_memory_t *memory, uint32_t entry_count, uint32_t block_count)
{
	__task_link_put(memory->first, NULL);
	__task_link_put(memory->last, NULL);

	task_stack_fill(&memory->entry_stack, memory->entries, memory->entry_size, entry_count);
	task_stack_fill(&memory->block_stack, memory->blocks, memory->block_size, block_count);
}

/// An entry from the free stack, not linked and with nothing written in it; NULL when none is free.
///
/// @param memory The list to take from.
/// @return An unlinked entry, or NULL when none is free.
///
/// ### Example
/// @code{.c}
/// extern const task_list_memory_t actors;	// started as task_list_memory_start's example shows
/// void *entry = task_list_memory_entry_take(&actors);	// unlinked: link it, or give it back
/// if (entry != NULL) {
/// 	task_list_memory_entry_give(&actors, entry);
/// }
/// @endcode
static inline void * __always_inline
task_list_memory_entry_take(const task_list_memory_t *memory)
{
	return task_stack_take(&memory->entry_stack);
}

/// The entry back to the free stack; nothing else is written, its links and its blocks included. False, with
/// nothing written, when the stack is full (THE FREE STACK).
///
/// @param memory The list to give to.
/// @param entry The entry to give back.
/// @return true when the stack accepted the entry.
///
/// ### Example
/// @code{.c}
/// extern const task_list_memory_t actors;
/// void *entry = task_list_memory_entry_take(&actors);
/// if (entry != NULL && !task_list_memory_entry_give(&actors, entry)) {
/// 	// the stack is full
/// }
/// @endcode
static inline bool __always_inline
task_list_memory_entry_give(const task_list_memory_t *memory, void *entry)
{
	return task_stack_give(&memory->entry_stack, entry);
}

// The entry's blocks link NULL and its func (THE LINKS).
static inline void __always_inline
__task_list_memory_fields(const task_list_memory_t *memory, void *entry, task_entry_func_t func)
{
	__task_link_put(__task_link_at(entry, memory->layout.blocks_at), NULL);
	*(__task_func_link_t *)((uintptr_t)entry + memory->layout.func_at) = func;
}

/// An entry the caller holds added at the end with func (THE LINKS).
///
/// @param memory The list to link into.
/// @param entry The entry the caller holds.
/// @param func The function to store in the entry.
///
/// ### Example
/// @code{.c}
/// extern const task_list_memory_t actors;
/// extern void actor_step(void);	// the program's function, as func_at holds it
/// void *entry = task_list_memory_entry_take(&actors);
/// if (entry != NULL) {
/// 	task_list_memory_link(&actors, entry, actor_step);	// at the end of the list
/// }
/// @endcode
static inline void __always_inline
task_list_memory_link(const task_list_memory_t *memory, void *entry, task_entry_func_t func)
{
	void * const last = *(__task_link_t *)memory->last;

	__task_list_memory_fields(memory, entry, func);
	__task_link_put(__task_link_at(entry, memory->layout.prev_at), last);
	__task_link_put(__task_link_at(entry, memory->layout.next_at), NULL);

	if (last == NULL) {
		__task_link_put(memory->first, entry);
	} else {
		__task_link_put(__task_link_at(last, memory->layout.next_at), entry);
	}
	__task_link_put(memory->last, entry);
}

/// An entry taken and added at the end with func (THE LINKS); NULL, and nothing changes, when the take refuses.
///
/// @param memory The list to add to.
/// @param func The function to store in the entry.
/// @return The new entry, or NULL when none is free.
///
/// ### Example
/// @code{.c}
/// extern const task_list_memory_t actors;
/// extern void actor_step(void);
/// void *entry = task_list_memory_add(&actors, actor_step);	// taken and linked at the end
/// if (entry == NULL) {
/// 	// no free entry
/// }
/// @endcode
static inline void * __always_inline
task_list_memory_add(const task_list_memory_t *memory, task_entry_func_t func)
{
	void * const entry = task_list_memory_entry_take(memory);

	if (entry != NULL) {
		task_list_memory_link(memory, entry, func);
	}

	return entry;
}

/// An entry the caller holds added right after `after`, through after's own next (THE LINKS).
///
/// @param memory The memory holding the list and its layout.
/// @param after The entry to insert after.
/// @param entry The entry to link in after `after`.
/// @param func The function for the entry.
///
/// ### Example
/// @code{.c}
/// extern const task_list_memory_t actors;
/// extern void shadow_step(void);
/// extern void *player;	// an entry already in the list
/// void *entry = task_list_memory_entry_take(&actors);
/// if (entry != NULL) {
/// 	task_list_memory_link_after(&actors, player, entry, shadow_step);
/// }
/// @endcode
static inline void __always_inline
task_list_memory_link_after(const task_list_memory_t *memory, void *after, void *entry, task_entry_func_t func)
{
	void * const next = __task_link_get(after, memory->layout.next_at);

	__task_list_memory_fields(memory, entry, func);
	__task_link_put(__task_link_at(entry, memory->layout.prev_at), after);
	__task_link_put(__task_link_at(entry, memory->layout.next_at), next);

	if (next == NULL) {
		__task_link_put(memory->last, entry);
	} else {
		__task_link_neighbour(memory, next, memory->layout.prev_at, entry);
	}
	__task_link_put(__task_link_at(after, memory->layout.next_at), entry);
}

/// An entry taken and added right after `after`, through after's own next (THE LINKS); NULL, and nothing changes,
/// when the take refuses.
///
/// @param memory The memory holding the list and its layout.
/// @param after The entry to insert after.
/// @param func The function for the new entry.
/// @return The new entry, or NULL when the take refuses.
///
/// ### Example
/// @code{.c}
/// extern const task_list_memory_t actors;
/// extern void shadow_step(void);
/// extern void *player;	// an entry already in the list
/// void *shadow = task_list_memory_add_after(&actors, player, shadow_step);
/// @endcode
static inline void * __always_inline
task_list_memory_add_after(const task_list_memory_t *memory, void *after, task_entry_func_t func)
{
	void * const entry = task_list_memory_entry_take(memory);

	if (entry != NULL) {
		task_list_memory_link_after(memory, after, entry, func);
	}

	return entry;
}

/// The entry out of the list through its own links, which it keeps (THE LINKS); it isn't given back.
///
/// @param memory The memory holding the list and its layout.
/// @param entry The entry to remove from the list.
///
/// ### Example
/// @code{.c}
/// extern const task_list_memory_t actors;
/// extern void *player;
/// task_list_memory_unlink(&actors, player);	// out of the list; its entry isn't given back
/// task_list_memory_entry_give(&actors, player);
/// @endcode
static inline void __always_inline
task_list_memory_unlink(const task_list_memory_t *memory, void *entry)
{
	void * const prev = __task_link_get(entry, memory->layout.prev_at);
	void * const next = __task_link_get(entry, memory->layout.next_at);

	if (prev == NULL) {
		__task_link_put(memory->first, next);
	} else {
		__task_link_neighbour(memory, prev, memory->layout.next_at, next);
	}

	if (next == NULL) {
		__task_link_put(memory->last, prev);
	} else {
		__task_link_neighbour(memory, next, memory->layout.prev_at, prev);
	}
}

/// The entry after this one, its next link.
///
/// @param memory The memory holding the list and its layout.
/// @param entry The entry to read the next link from.
/// @return The next entry, or NULL when entry is the last.
///
/// ### Example
/// @code{.c}
/// extern const task_list_memory_t actors;
/// extern void *first_entry;	// the variable memory.first points at
/// for (void *e = first_entry; e != NULL; e = task_list_memory_next(&actors, e)) {
/// 	// each entry in the list's order
/// }
/// @endcode
static inline void * __always_inline
task_list_memory_next(const task_list_memory_t *memory, const void *entry)
{
	return __task_link_get(entry, memory->layout.next_at);
}

/// Every entry's function, as THE RUN says.
///
/// @param memory The memory holding the list and its layout.
///
/// ### Example
/// @code{.c}
/// extern const task_list_memory_t actors;
/// for (;;) {
/// 	task_list_memory_run(&actors);	// each entry's function once, in the list's order
/// }
/// @endcode
static inline void __always_inline
task_list_memory_run(const task_list_memory_t *memory)
{
	const uint32_t next_at = memory->layout.next_at;

	for (void *entry = *(__task_link_t *)memory->first; entry != NULL; entry = __task_link_get(entry, next_at)) {
		__task_link_put(memory->running, entry);

		const task_entry_func_t func = *(const __task_func_link_t *)((uintptr_t)entry + memory->layout.func_at);

		if ((memory->options & TASK_LIST_FUNC_NO_ARGUMENT) != 0) {
			func();
		} else {
			((void (*)(void *))func)(entry);
		}
	}
}

/// A block from the free stack with its chain link NULL, or NULL when none is free (THE BLOCKS).
///
/// @param memory The memory holding the block stack and its layout.
/// @return The block with its chain link NULL, or NULL when none is free.
///
/// ### Example
/// @code{.c}
/// extern const task_list_memory_t actors;
/// void *block = task_list_memory_block_take(&actors);
/// if (block != NULL) {
/// 	// block_size bytes for the program
/// }
/// @endcode
static inline void * __always_inline
task_list_memory_block_take(const task_list_memory_t *memory)
{
	void * const block = task_stack_take(&memory->block_stack);

	if (block != NULL) {
		__task_link_put(__task_link_at(block, memory->layout.block_next_at), NULL);
	}

	return block;
}

/// A block back to the free stack; nothing is written in it. False, with nothing written, when the stack is full.
///
/// @param memory The memory holding the block stack.
/// @param block The block to return to the free stack.
/// @return true when the block went back, false when the stack is full.
///
/// ### Example
/// @code{.c}
/// extern const task_list_memory_t actors;
/// void *block = task_list_memory_block_take(&actors);
/// if (block != NULL && !task_list_memory_block_give(&actors, block)) {
/// 	// the stack is full
/// }
/// @endcode
static inline bool __always_inline
task_list_memory_block_give(const task_list_memory_t *memory, void *block)
{
	return task_stack_give(&memory->block_stack, block);
}

/// A chain of blocks back, from `block` along each chain link, each link read after its block is given back (NULL
/// gives nothing). Returns the first block the stack refuses, not given back, or NULL when the whole chain went back.
///
/// @param memory The memory holding the block stack.
/// @param block The first block of the chain to return.
/// @return The first block the stack refused, or NULL when the whole chain went back.
///
/// ### Example
/// @code{.c}
/// extern const task_list_memory_t actors;
/// extern void *chain;	// blocks linked through block_next_at
/// void *refused = task_list_memory_block_chain_give(&actors, chain);
/// if (refused != NULL) {
/// 	// the stack filled: refused and the blocks after it are still the program's
/// }
/// @endcode
static inline void * __always_inline
task_list_memory_block_chain_give(const task_list_memory_t *memory, void *block)
{
	for (; block != NULL; block = __task_link_get(block, memory->layout.block_next_at)) {
		if (!task_stack_give(&memory->block_stack, block)) {
			break;
		}
	}

	return block;
}

__END_DECLS

#endif /* !_TASK_TASK_LIST_H_ */
