/**
 *    Name:         task_list.c
 *    Description:  A frame's task list and its work blocks (#570), over two of Janus's memb pools: task_list.h
 *                  says what each call does and in which order.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>

#include "task_list.h"

// A block's link: the block taken before it by the same task, kept past the block's own bytes.
static inline void ** __always_inline
_block_link(const task_list_t *list, void *block)
{
	return (void **)((uintptr_t)block + list->block_link);
}

// A memb over the storage's memory, as the MEMB macro sets one: static, so memb_memb_free frees nothing of the
// program's.
static void
_pool_set(memb_t *memb, void *pool, memb_ref_t *refs, uint32_t count, uint32_t size)
{
	memb->type = MEMB_TYPE_STATIC;
	memb->size = size;
	memb->count = count;
	memb->refs = refs;
	memb->pool = pool;
	memb->free = NULL;

	// Zeroes the references and the pool, and puts the mark (next_index) at the first.
	memb_init(memb);
}

void
task_list_init(task_list_t *list, const task_list_storage_t *storage)
{
	assert(list != NULL);
	assert(storage != NULL);
	assert(storage->task_count > 0);

	list->first = NULL;
	list->last = NULL;
	list->running = NULL;
	list->run_next = NULL;
	list->in_run = false;
	list->count = 0;
	list->block_link = TASK_LIST_ROUND(storage->block_size);

	_pool_set(&list->tasks, storage->tasks, storage->task_refs, storage->task_count,
	    TASK_LIST_TASK_SIZE(storage->memory_size));
	_pool_set(&list->blocks, storage->blocks, storage->block_refs, storage->block_count,
	    TASK_LIST_BLOCK_SIZE(storage->block_size));
}

// An entry for a task with func, not yet linked; NULL when none is free.
static task_t *
_task_take(task_list_t *list, task_func_t func)
{
	assert(func != NULL);

	task_t * const task = memb_alloc(&list->tasks);
	if (task == NULL) {
		return NULL;
	}

	task->func = func;
	task->list = list;
	task->blocks = NULL;
	task->block_count = 0;
	list->count++;

	return task;
}

task_t *
task_list_add(task_list_t *list, task_func_t func)
{
	assert(list != NULL);

	task_t * const task = _task_take(list, func);
	if (task == NULL) {
		return NULL;
	}

	task->next = NULL;
	task->prev = list->last;
	if (list->last != NULL) {
		list->last->next = task;
	} else {
		list->first = task;
	}
	list->last = task;

	// Nothing was left for the run after the running task: the new last is what it goes on with.
	if (list->in_run && (list->run_next == NULL)) {
		list->run_next = task;
	}

	return task;
}

task_t *
task_list_add_after(task_list_t *list, task_t *after, task_func_t func)
{
	assert(list != NULL);
	assert(after != NULL);
	assert(after->list == list);

	task_t * const task = _task_take(list, func);
	if (task == NULL) {
		return NULL;
	}

	task->prev = after;
	task->next = after->next;
	if (after->next != NULL) {
		after->next->prev = task;
	} else {
		list->last = task;
	}
	after->next = task;

	// Right after the running task: it runs next. After any other task the walk reaches it or has passed it.
	if (list->in_run && (after == list->running)) {
		list->run_next = task;
	}

	return task;
}

void
task_close(task_t *task)
{
	assert(task != NULL);
	assert(task->list != NULL);

	task_list_t * const list = task->list;

	if (list->in_run) {
		// The run goes on past it, as task_list.h says: closed before its turn, it doesn't run.
		if (task == list->run_next) {
			list->run_next = task->next;
		}
		if (task == list->running) {
			list->running = NULL;
		}
	}

	if (task->prev != NULL) {
		task->prev->next = task->next;
	} else {
		list->first = task->next;
	}
	if (task->next != NULL) {
		task->next->prev = task->prev;
	} else {
		list->last = task->prev;
	}
	list->count--;

	// Its blocks, the last one taken first: the chain's order.
	void *block = task->blocks;
	while (block != NULL) {
		void * const before = *_block_link(list, block);
		const int freed = memb_free(&list->blocks, block);
		assert(freed == 0);
		(void)freed;
		block = before;
	}

	// A closed entry leads nowhere: what reads it after this finds no task.
	task->next = NULL;
	task->prev = NULL;
	task->list = NULL;
	task->blocks = NULL;
	task->block_count = 0;

	const int freed = memb_free(&list->tasks, task);
	assert(freed == 0);
	(void)freed;
}

void
task_list_run(task_list_t *list)
{
	assert(list != NULL);
	assert(!list->in_run);

	list->in_run = true;

	task_t *task = list->first;
	while (task != NULL) {
		list->running = task;
		list->run_next = task->next;
		task->func(task);
		// What follows the running task now: task_list_add, task_list_add_after and task_close kept it.
		task = list->run_next;
	}

	list->running = NULL;
	list->run_next = NULL;
	list->in_run = false;
}

void *
task_block_take(task_t *task)
{
	assert(task != NULL);
	assert(task->list != NULL);

	task_list_t * const list = task->list;

	void * const block = memb_alloc(&list->blocks);
	if (block == NULL) {
		return NULL;
	}

	*_block_link(list, block) = task->blocks;
	task->blocks = block;
	task->block_count++;

	return block;
}

bool
task_block_give(task_t *task, void *block)
{
	assert(task != NULL);
	assert(task->list != NULL);

	task_list_t * const list = task->list;

	void **link = &task->blocks;
	while ((*link != NULL) && (*link != block)) {
		link = _block_link(list, *link);
	}
	if (*link == NULL) {
		return false;
	}

	*link = *_block_link(list, block);
	task->block_count--;

	const int freed = memb_free(&list->blocks, block);
	assert(freed == 0);
	(void)freed;

	return true;
}

uint32_t
task_list_count(const task_list_t *list)
{
	return list->count;
}

uint32_t
task_list_free_count(const task_list_t *list)
{
	return memb_capacity_count_get(&list->tasks) - memb_allocated_count_get(&list->tasks);
}

uint32_t
task_list_block_free_count(const task_list_t *list)
{
	return memb_capacity_count_get(&list->blocks) - memb_allocated_count_get(&list->blocks);
}
