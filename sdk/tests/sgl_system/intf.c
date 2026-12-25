/**
 *    Name:         intf.c
 *    Description:  libsgl's slIntFunction against spec/sgl/records/intf.txt (#547): the record's program, one run a
 *                  disc, which sgl_system.py runs on the native and judges by what it prints
 *    Version:      0.2.0
 *    Created:      08-12-2026
 *    Modified:     25-12-2026 (0.2.0: a function given before slInitSystem, and a step longer than the FRT's 16 bits,
 *                              #1045)
 *    Author:       Sebastian Toyos
 *
 *    As the record's program: slInitSystem with the run's third argument, then slIntFunction with a short function
 *    for 6 slSynch ("quick"), a longer one for 6 ("mid"), another for 6 ("long"), then NULL for 3, printing after
 *    each step the calls its function counted. The function reads the SCU's version register at its start and at
 *    its end, and the program the SCU's PPAF between steps, the record's marks, so the native's --events shows them.
 *
 *    Before slInitSystem it gives slIntFunction another function, which SGL loses (system.md, slIntFunction, #562):
 *    "start" is printed only if it was never called, in slInitSystem or in the 8 slSynch after it.
 *
 *    The record's functions loop LOOPS_MID and LOOPS_LONG turns of Sega's compiled code; a turn of ours isn't one of
 *    theirs, so here a function lasts what the record measured from its start mark to its end mark (INTF_MID_CYCLES
 *    and INTF_LONG_CYCLES, master cycles), on the master's FRT. intf_runs.h, which sgl_system.py writes from the
 *    record when it builds the discs (never in the repository: the clean room), gives each run's values; INTF_RUN is
 *    the disc's run (CMakeLists.txt). The lines it prints go to VDP2 VRAM (_print), where the dump shows them, a run
 *    that stops included.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <sgl.h>

#include "intf_runs.h"

#ifndef INTF_RUN
#error "INTF_RUN is set by CMakeLists.txt: the run of intf_runs.h this disc makes"
#endif

#define TEST_TV_320X224		0x0000
/* The steps' slSynch (records/intf.txt's head). */
#define TEST_STEP_SYNCHS	6
#define TEST_NULL_SYNCHS	3
/* The slSynch after slInitSystem in which the function given before it isn't called (system.md). */
#define TEST_EARLY_SYNCHS	8

/* The marks (records/intf.txt's head): the SCU's version register, VER at 25FE00C8H, in the function, and PPAF at
 * 25FE0080H between steps (SCU User's Manual, the register map; Janus's scu/map.h). */
#define TEST_MARK()		((void)MEMORY_READ(32, SCU(VER)))
#define TEST_STEP()		((void)MEMORY_READ(32, SCU(PPAF)))

/* The FRT counts phi / 8, which main asks for: libsgl leaves SGL's phi / 128 (#1055), 16 times coarser (SH7604 hardware
 * manual, the FRT's TCR, CKS1-0 00: internal clock phi/8), phi being the master's clock, whose cycles the record counts. */
#define TEST_FRT_DIVISOR	8

/* Where the lines go: VDP2 VRAM's 0x25E7FE00 on, which slInitSystem leaves zero and no frame changes (system.md,
 * "VDP2 VRAM"); sgl_system.py reads them in the dump. Not the SCI: a line sent there takes V-blank-ins, which move
 * SynchCount and so the next step's slSynch (with the third argument at 2 they went below 0, and two slSynch of a
 * step returned at once), where the record's program printed between steps without changing its counts. */
#define TEST_LINES_ADDRESS	0x25E7FE00
#define TEST_LINES_BYTES	256
#define TEST_LINE_BYTES		48

/* The most the FRT's 16 bits are waited for at once: half of them. */
#define TEST_TICKS_MAX		0x8000

static volatile uint32_t _calls;
static volatile uint32_t _early_calls;
static char _lines[TEST_LINES_BYTES] __aligned(2);
static uint32_t _lines_used;

/* The line after the others, '\n' ended, then the buffer to VRAM a word at a time. */
static void
_print(const char *line)
{
	for (const char *c = line; (*c != '\0') && (_lines_used < (TEST_LINES_BYTES - 2)); c++) {
		_lines[_lines_used++] = *c;
	}
	_lines[_lines_used++] = '\n';

	volatile uint16_t * const vram = (volatile uint16_t *)TEST_LINES_ADDRESS;

	for (uint32_t k = 0; k < (TEST_LINES_BYTES / 2); k++) {
		vram[k] = (uint16_t)(((uint8_t)_lines[2 * k] << 8) | (uint8_t)_lines[2 * k + 1]);
	}
}

/* Until the FRT has counted ticks from start: its 16 bits wrap, and the record's longest, 807222 cycles, is 100902. */
static void
_wait_from(uint16_t start, uint32_t ticks)
{
	while (ticks > TEST_TICKS_MAX) {
		while ((uint16_t)(cpu_frt_count_get() - start) < TEST_TICKS_MAX) {
		}
		start = (uint16_t)(start + TEST_TICKS_MAX);
		ticks -= TEST_TICKS_MAX;
	}
	while ((uint16_t)(cpu_frt_count_get() - start) < ticks) {
	}
}

static void
_early(void)
{
	_early_calls++;
}

static void
_quick(void)
{
	TEST_MARK();
	_calls++;
	TEST_MARK();
}

/* mid and long: each the run's length, the record's from mark to mark. */
static void
_mid(void)
{
	const uint16_t start = cpu_frt_count_get();

	TEST_MARK();
	_calls++;
	_wait_from(start, intf_runs[INTF_RUN].mid_cycles / TEST_FRT_DIVISOR);
	TEST_MARK();
}

static void
_long(void)
{
	const uint16_t start = cpu_frt_count_get();

	TEST_MARK();
	_calls++;
	_wait_from(start, intf_runs[INTF_RUN].long_cycles / TEST_FRT_DIVISOR);
	TEST_MARK();
}

static void
_step(const char *name, void (*function)(void), uint32_t synchs)
{
	TEST_STEP();
	slIntFunction(function);
	_calls = 0;
	for (uint32_t k = 0; k < synchs; k++) {
		slSynch();
	}

	const uint32_t calls = _calls;

	char line[TEST_LINE_BYTES];

	(void)snprintf(line, sizeof(line), "%s: calls in %u slSynch=%08X", name, (unsigned)synchs, (unsigned)calls);
	_print(line);
}

int
main(void)
{
	const intf_run_t * const run = &intf_runs[INTF_RUN];

	slIntFunction(_early);
	slInitSystem(TEST_TV_320X224, NULL, run->frames);
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	for (uint32_t k = 0; k < TEST_EARLY_SYNCHS; k++) {
		slSynch();
	}
	_print((_early_calls == 0) ? "start" : "the function given before slInitSystem was called");
	_step("quick", _quick, TEST_STEP_SYNCHS);
	_step("mid", _mid, TEST_STEP_SYNCHS);
	_step("long", _long, TEST_STEP_SYNCHS);
	_step("NULL", NULL, TEST_NULL_SYNCHS);
	_print("end");

	while (true) {
		slSynch();
	}

	return 0;
}
