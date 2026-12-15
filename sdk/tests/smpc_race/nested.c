/**
 *    Name:         nested.c
 *    Description:  A handler that sends an SMPC command, swept across a program's own command (#779): the master's
 *                  FRT output compare A fires at a moving offset while main sends SNDOFF, and its handler sends SNDON.
 *                  SMPC_RACE_NESTED_CONTROL sends main's command as smpc_smc_call did before #779. The slave watches
 *                  and reports a master that hangs. tests/smpc_race.py reads both CPUs' SCI.
 *    Version:      0.1.1
 *    Created:      14-12-2026
 *    Modified:     14-12-2026
 *                  15-12-2026 (0.1.1: the control takes SF through raw.h, smpc_smc_wait(true) is gone, #792)
 *    Author:       Sebastian Toyos
 *
 *    Once SF is taken (read at 0 and set to 1), nothing but a command clears it (ST-169-R1, 2.2, p. 13). Before #779
 *    smpc_smc_call's take gave this CPU's interrupts back before its COMREG write, and a handler that came in between
 *    and sent a command waited for SF to read 0 for good. Since #779 the take, the parameters and COMREG go out with
 *    the interrupts masked, so the handler comes either before the take, and its command goes out first, or after
 *    COMREG, and it waits for main's command to end and goes on under main's hold (smpc_smc.c). The control sends as
 *    before #779: raw.h's take, which is Janus's smpc_smc_wait(true) of then, takes SF and gives the interrupts back,
 *    then COMREG.
 *
 *    The window is a few instructions, narrower than an FRT tick (phi/8, 8 of the CPU's cycles), so each shot arms the
 *    compare a tick further, from NESTED_FIRST_TICKS on, and runs 0 to SHOT_SUBSTEPS - 1 turns of a short loop before
 *    main's call, so the shots fall between two ticks too. An interrupt whose compare matched while the interrupts were
 *    masked is taken as soon as they are given back: with the take masked that is right after COMREG, and before #779
 *    it was right before it, in the window, whichever instruction of the take the match fell on.
 *
 *    The program judges each command by its answer: OREG31 holds the code of the last command to begin (ST-169-R1,
 *    the result parameters, p. 21). The handler records where main was when it came: before its call ("early"), in
 *    it, or after it ("late"). In the call, main reads its own code when the handler came before the take ("before"),
 *    and the handler's when the handler went on under main's hold ("nested": a handler of the same CPU has no right
 *    result for the code it interrupted, smpc_smc.c's //?). Both "before" and "nested" above 0 say the shots crossed
 *    main's take and COMREG.
 *
 *    A control that hangs leaves the master inside the handler at the FRT's level 15, every interrupt masked: it
 *    can't say so. The slave watches the master's shot count on its own FRT and, when it stops for WATCH_TICKS,
 *    prints the shot, where main was, whether the handler is still in, and SF's busy bit, on its own SCI.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include "raw.h"

// The compare's first offset from the master's FRT count, in ticks of 8 cycles, 0.28 to 0.30 us a tick (phi
// 26.8741/28.6364 MHz, ST-169-R1 p. 3, table 1.1): past cpu_frt_oca_set's own writes, which a smaller offset can
// outrun (its match then comes a whole count of 65536 ticks later).
#define NESTED_FIRST_TICKS	8
// The offsets swept, a tick apart: 64 ticks, 18 to 19 us, from before main's take to well inside its command, which
// lasts 30 us (ST-169-R1 table 2.1, p. 12).
#define NESTED_TICKS		64
// The short loop's turns after the arming, so the shots fall between two ticks too.
#define SHOT_SUBSTEPS		4
#define SHOT_COUNT		(NESTED_TICKS * SHOT_SUBSTEPS)

// The FRT's count is 16 bits: a compare whose match the arming outran comes 65536 ticks later, 18 to 19.5 ms.
#define FRT_PERIOD_TICKS	65536
// The slave's watchdog: two of the FRT's periods, 37 to 39 ms. A missed compare keeps main waiting for its handler one
// period (the first shot's, its code not in the cache yet, measured on the native: 16384 ticks reported it as a hang),
// and a hold waits a 30 us command (ST-169-R1 table 2.1, p. 12), so the count still stopped then means the master is
// hung.
#define WATCH_TICKS		(2 * FRT_PERIOD_TICKS)

// SF's bit 0: 1 while a command runs (ST-169-R1, section 2.2's flows).
#define SF_BUSY			0x01

// The commands, both 30 us (ST-169-R1 table 2.1, p. 12): main's is SNDOFF and the handler's is SNDON, as smpc_race's
// pair, so neither's answer is the other's.
#define NESTED_MAIN_COMMAND	SMPC_SMC_SNDOFF
#define NESTED_HANDLER_COMMAND	SMPC_SMC_SNDON

// Where main was when the handler took it: before the call, in it, or after it.
#define PHASE_BEFORE		0
#define PHASE_IN_CALL		1
#define PHASE_AFTER		2

// The FRT's 16-bit count, followed past its wrap: read often enough, no gap of 65536 ticks is lost.
typedef struct {
	uint16_t last;
	uint32_t ticks;
} span_t;

static void
_span_start(span_t *span)
{
	span->last = cpu_frt_count_get();
	span->ticks = 0;
}

static uint32_t
_span_now(span_t *span)
{
	const uint16_t now = cpu_frt_count_get();

	span->ticks += (uint16_t)(now - span->last);
	span->last = now;

	return span->ticks;
}

// The sweep's progress, written by the master, read by the slave: cache-through, as both CPUs use them.
static volatile uint32_t _shot __uncached;
static volatile uint32_t _sweep_done __uncached;
static volatile uint32_t _main_phase __uncached;
static volatile uint32_t _handler_in __uncached;

// The handler's own record of its shot, read by main between shots.
static volatile uint32_t _handler_phase __uncached;
static volatile uint8_t _handler_answer __uncached;
static volatile uint32_t _handled __uncached;

#ifdef SMPC_RACE_NESTED_CONTROL
// The control: smpc_smc_call as it was before #779, SF taken and the interrupts given back before the COMREG write,
// so a handler that comes between the two waits for an SF no command will clear.
static uint8_t
_call(uint8_t command)
{
	raw_take();
	MEMORY_WRITE(8, SMPC(COMREG), command);
	smpc_smc_wait();

	return MEMORY_READ(8, OREG(31));
}
#else
static uint8_t
_call(uint8_t command)
{
	return smpc_smc_call(command);
}
#endif /* SMPC_RACE_NESTED_CONTROL */

// The compare's handler, which Janus's FRT handler calls at the FRT's level: it records where main was and sends its
// own command through Janus's smpc_smc_call, in the control too.
static void
_handler(void)
{
	_handler_in = 1;

	_handler_phase = _main_phase;
	_handler_answer = smpc_smc_call(NESTED_HANDLER_COMMAND);

	_handler_in = 0;
	_handled = 1;
}

// The slave's watchdog: the master's shot counter, and the span of its own FRT since it last moved.
static void
_watch(void)
{
	span_t span;

	_span_start(&span);
	uint32_t seen = _shot;

	while (_sweep_done == 0) {
		const uint32_t now = _shot;

		if (now != seen) {
			seen = now;
			_span_start(&span);
		}

		if (_span_now(&span) > WATCH_TICKS) {
			printf("smpc_race: nested hung at shot %lu phase %lu handler %lu sf %u\n", (unsigned long)now,
			    (unsigned long)_main_phase, (unsigned long)_handler_in,
			    (unsigned int)(MEMORY_READ(8, SMPC(SF)) & SF_BUSY));

			return;
		}
	}
}

static void
_sweep(void)
{
	uint32_t early = 0;
	uint32_t before = 0;
	uint32_t nested = 0;
	uint32_t late = 0;
	uint32_t wrong = 0;
	uint32_t handler_wrong = 0;

	for (uint32_t shot = 0; shot < SHOT_COUNT; shot++) {
		const uint16_t offset = NESTED_FIRST_TICKS + (shot / SHOT_SUBSTEPS);

		_handled = 0;
		_main_phase = PHASE_BEFORE;

		cpu_frt_oca_set((uint16_t)(cpu_frt_count_get() + offset), _handler);

		for (uint32_t turn = shot % SHOT_SUBSTEPS; turn != 0; turn--) {
			__asm__ volatile ("");
		}

		_main_phase = PHASE_IN_CALL;
		const uint8_t answer = _call(NESTED_MAIN_COMMAND);
		_main_phase = PHASE_AFTER;

		// The compare comes back after the 16-bit count wraps, 65536 ticks, if it was missed.
		while (_handled == 0) {
		}

		cpu_frt_oca_clear();

		if (_handler_phase == PHASE_BEFORE) {
			early++;
		} else if (_handler_phase == PHASE_AFTER) {
			late++;
		} else if (answer == NESTED_HANDLER_COMMAND) {
			// The handler came after main's COMREG, went on under main's hold, and main read the
			// handler's code: the documented case, #757's //?.
			nested++;
		} else {
			// The handler came before main's take: main read its own code.
			before++;
		}

		if ((answer != NESTED_MAIN_COMMAND) && (answer != NESTED_HANDLER_COMMAND)) {
			wrong++;
		}
		if (_handler_answer != NESTED_HANDLER_COMMAND) {
			handler_wrong++;
		}

		_shot = shot + 1;
	}

	_sweep_done = 1;

	printf("smpc_race: nested shots %lu early %lu before %lu nested %lu late %lu wrong %lu handler_wrong %lu\n",
	    (unsigned long)SHOT_COUNT, (unsigned long)early, (unsigned long)before, (unsigned long)nested,
	    (unsigned long)late, (unsigned long)wrong, (unsigned long)handler_wrong);
}

int
main(void)
{
	printf("smpc_race: nested start\n");

	// The slave watches the master's progress: a control hangs with the master inside the handler, so the master
	// can't report.
	cpu_dual_slave_set(_watch);
	cpu_dual_slave_notify();

	_sweep();

	printf("smpc_race: done\n");

	for (;;) {
	}

	return 0;
}
