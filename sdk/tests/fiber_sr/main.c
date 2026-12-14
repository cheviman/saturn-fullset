/**
 *    Name:         main.c
 *    Description:  The SR a fiber starts with (#767): two fibers whose fiber_t held other things before
 *                  fiber_fiber_init, each run while the FRT's compare match interrupt ticks, print the SR their entry
 *                  read first and the ticks they saw, which fiber_sr.py checks against the program's own SR.
 *    Version:      0.1.0
 *    Created:      14-12-2026
 *    Modified:     14-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Case 0: the fiber_t is on main's stack, filled with 0xFF, and the fiber is made at the program's own level, which
 *    lets the FRT through: the fiber must see it tick. Case 1: the fiber_t is filled with zeros, and the program holds
 *    its mask at the FRT's priority while it makes the fiber and yields to it: the fiber must not see it tick. The
 *    lines, words of eight hex digits:
 *      "frt <ticks>"                               the ticks the program saw at its own level before any fiber: the
 *                                                  control that the interrupt reaches that level
 *      "fiber <case> <program sr> <fiber sr> <ticks> <nonzero regs>"
 *                                                  the program's SR when it made the fiber, the SR the entry read
 *                                                  first, the ticks the fiber saw, and how many of R0-R14 in the
 *                                                  register file fiber_fiber_init left were not 0
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <fiber.h>

/* The stack size asked for: a power of two inside fiber_fiber_init's clamp (16 to 4096). An interrupt that comes
 * while a fiber runs is taken on its stack, and the FRT's handler is small. */
#define STACK_SIZE		512
/* main.c's cases. */
#define CASE_STACK		0U
#define CASE_MASKED		1U
#define CASE_COUNT		2U
/* The fill of case 0's fiber_t before fiber_fiber_init: an SR of all ones masks every interrupt. */
#define FILL_STACK		0xFF
/* The FRT's compare match: a tick every FRT_INTERVAL counts, 8 cycles each (CPU_FRT_CLOCK_DIV_8), at FRT_PRIORITY,
 * above the program's level (Janus starts main at 0, sys_start.sr) and at the mask case 1 holds. */
#define FRT_INTERVAL		1000
#define FRT_PRIORITY		8
/* The ticks a waiter wants, and the polls it gives up after: two ticks take 16000 cycles, a poll a few, so a waiter
 * the interrupt reaches has them long before the limit, and one it doesn't reach stops there. */
#define TICKS_WANTED		2U
#define POLL_LIMIT		0x00100000UL
/* R0 to R14 in cpu_registers_t. */
#define REGS_GENERAL		15U

typedef struct {
	uint32_t program_sr;
	uint32_t fiber_sr;
	uint32_t ticks;
	uint32_t nonzero_regs;
} record_t;

static volatile uint32_t _ticks;
static record_t _records[CASE_COUNT];
/* The case whose fiber runs next. */
static uint32_t _case;
static fiber_t _fiber_masked;

static void
_frt_oca(void)
{
	/* The match doesn't clear the FRT: put it back to 0 for the next one, FRT_INTERVAL counts on. */
	cpu_frt_count_set(0);
	_ticks++;
}

/* The ticks seen while polling until TICKS_WANTED came or POLL_LIMIT polls passed. */
static uint32_t
_ticks_wait(void)
{
	const uint32_t start = _ticks;

	for (uint32_t poll = 0; (poll < POLL_LIMIT) && ((_ticks - start) < TICKS_WANTED); poll++) {
	}

	return (_ticks - start);
}

static void
_entry(void)
{
	/* The SR first, before anything here can set T. */
	const uint32_t sr = cpu_reg_sr_get();

	_records[_case].fiber_sr = sr;
	_records[_case].ticks = _ticks_wait();

	fiber_yield(NULL);

	while (true) {
	}
}

static uint32_t
_nonzero_regs(const fiber_t *fiber)
{
	uint32_t count = 0;

	for (uint32_t i = 0; i < REGS_GENERAL; i++) {
		if (fiber->reg_file.r[i] != 0) {
			count++;
		}
	}

	return count;
}

/* Makes the fiber and runs it once: its entry records what it saw and yields back. */
static void
_case_run(uint32_t which, fiber_t *fiber)
{
	_case = which;
	_records[which].program_sr = cpu_reg_sr_get();

	if (fiber_fiber_init(fiber, STACK_SIZE, _entry) < 0) {
		printf("init %08lX failed\n", (unsigned long)which);
		return;
	}

	_records[which].nonzero_regs = _nonzero_regs(fiber);

	fiber_yield(fiber);
}

int
main(void)
{
	/* On main's stack: main never returns, so it outlives the fiber's run. */
	fiber_t fiber_stack;

	fiber_init();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_frt_interrupt_priority_set(FRT_PRIORITY);
	cpu_frt_oca_set(FRT_INTERVAL, _frt_oca);
	cpu_frt_count_set(0);

	printf("frt %08lX\n", (unsigned long)_ticks_wait());

	(void)memset(&fiber_stack, FILL_STACK, sizeof(fiber_stack));
	_case_run(CASE_STACK, &fiber_stack);

	const uint8_t program_mask = cpu_intc_mask_get();

	(void)memset(&_fiber_masked, 0x00, sizeof(_fiber_masked));
	cpu_intc_mask_set(FRT_PRIORITY);
	_case_run(CASE_MASKED, &_fiber_masked);
	cpu_intc_mask_set(program_mask);

	cpu_frt_oca_clear();

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		printf("fiber %08lX %08lX %08lX %08lX %08lX\n", (unsigned long)i, (unsigned long)_records[i].program_sr,
		    (unsigned long)_records[i].fiber_sr, (unsigned long)_records[i].ticks,
		    (unsigned long)_records[i].nonzero_regs);
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
