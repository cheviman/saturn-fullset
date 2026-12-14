/**
 *    Name:         main.c
 *    Description:  libfiber's fiber_fiber_deinit on the SH-2 (#732): the fibers' stacks come from this file's
 *                  allocator, whose free callback records each pointer it is handed, so fiber_deinit.py can check
 *                  that deinit hands back the block fiber_fiber_init got, once, and no other address.
 *    Version:      0.1.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Two fibers: "ran" is switched to once and yields back before it is deinitialized, so its saved stack pointer
 *    has moved off the top of its block; "idle" is deinitialized without having run. Each is deinitialized twice:
 *    the second call must free nothing. The lines, words of eight hex digits:
 *      "alloc <fiber> <align> <amount> <block>"   what the allocator was asked for and gave
 *      "ran <fiber> <flag>"                        the fiber's entry ran (flag 1) before deinit
 *      "deinit <fiber> <frees> <last freed> <sp field address> <saved sp> <stack field>"
 *                                                  after each deinit: how many frees the allocator has seen for the
 *                                                  fiber, the last pointer handed to it, the address of the fiber's
 *                                                  saved stack pointer (the pointer the old code freed), the saved
 *                                                  stack pointer and the stack field as deinit left them
 *    The free callback gives a block back to the heap only when it is the block the allocator gave: a wrong pointer
 *    is recorded, not freed, so the program still reaches its end on the old code and the check can say what it
 *    was handed.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>

#include <janus.h>

#include <fiber.h>

/* The stack size asked for: a power of two inside fiber_fiber_init's clamp (16 to 4096), so the block is this
 * size. */
#define STACK_SIZE		512
/* The fibers: index 0 runs before its deinit, index 1 never runs. */
#define FIBER_RAN		0U
#define FIBER_IDLE		1U
#define FIBER_COUNT		2U
/* Deinit calls on each fiber: the second must free nothing. */
#define DEINIT_CALLS		2U

typedef struct {
	uintptr_t block;
	uint32_t align;
	uint32_t amount;
	uint32_t frees;
	uintptr_t last_freed;
} record_t;

static fiber_t _fibers[FIBER_COUNT];
static record_t _records[FIBER_COUNT];
/* The fiber whose stack the next allocation is for. */
static uint32_t _allocating;
static volatile uint32_t _ran_flag;

static void *
_stack_alloc(size_t align, size_t amount)
{
	record_t * const record = &_records[_allocating];
	void * const block = memalign(align, amount);

	record->block = (uintptr_t)block;
	record->align = align;
	record->amount = amount;

	return block;
}

/* Which fiber's block p is, or FIBER_COUNT for an address no allocation gave. */
static uint32_t
_owner(uintptr_t p)
{
	for (uint32_t i = 0; i < FIBER_COUNT; i++) {
		if ((_records[i].block != 0) && (_records[i].block == p)) {
			return i;
		}
	}

	return FIBER_COUNT;
}

/* deinit's free: records the pointer against the fiber whose deinit is running (_allocating), and frees only a
 * block the allocator gave. */
static void
_stack_free(void *p)
{
	record_t * const record = &_records[_allocating];

	record->frees++;
	record->last_freed = (uintptr_t)p;

	if (_owner((uintptr_t)p) != FIBER_COUNT) {
		free(p);
	}
}

static void
_entry(void)
{
	_ran_flag = 1;

	fiber_yield(NULL);

	while (true) {
	}
}

int
main(void)
{
	fiber_init();
	fiber_stack_allocator_set(_stack_alloc, _stack_free);

	for (uint32_t i = 0; i < FIBER_COUNT; i++) {
		_allocating = i;

		if (fiber_fiber_init(&_fibers[i], STACK_SIZE, _entry) < 0) {
			printf("init %08lX failed\n", (unsigned long)i);
		}

		printf("alloc %08lX %08lX %08lX %08lX\n", (unsigned long)i, (unsigned long)_records[i].align,
		    (unsigned long)_records[i].amount, (unsigned long)_records[i].block);
	}

	fiber_yield(&_fibers[FIBER_RAN]);
	printf("ran %08lX %08lX\n", (unsigned long)FIBER_RAN, (unsigned long)_ran_flag);

	for (uint32_t i = 0; i < FIBER_COUNT; i++) {
		for (uint32_t call = 0; call < DEINIT_CALLS; call++) {
			_allocating = i;

			fiber_fiber_deinit(&_fibers[i]);

			printf("deinit %08lX %08lX %08lX %08lX %08lX %08lX\n", (unsigned long)i,
			    (unsigned long)_records[i].frees, (unsigned long)_records[i].last_freed,
			    (unsigned long)(uintptr_t)&_fibers[i].reg_file.sp, (unsigned long)_fibers[i].reg_file.sp,
			    (unsigned long)(uintptr_t)_fibers[i].stack);
		}
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
