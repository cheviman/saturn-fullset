/**
 *    Name:         main.c
 *    Description:  Who may divide with the DIVU in an interrupt (#765): the program divides with fix16_div and
 *                  fix16_atan2, which use the master's DIVU, while the FRT's compare match handler divides too, and
 *                  counts the quotients that came out wrong, printed through stdout (the master's SCI), which
 *                  divu_handler.py checks against the rule cpu/divu.h states.
 *    Version:      0.1.0
 *    Created:      14-12-2026
 *    Modified:     14-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The references, worked out before any handler is on: each fix16_div quotient exactly, with 64-bit integer
 *    division, which GCC compiles to libgcc's routines and not to the DIVU (positive operands, so the quotient is
 *    the floor of a * 65536 / b); each fix16_atan2 by the function itself with no handler dividing. The modes:
 *      none   no handler
 *      soft   the handler divides with C's / and checks its own answers: the rule's way
 *      divu   the handler divides with fix16_div: the rule broken, the control that the test sees a division a
 *             handler broke
 *      mask   the handler divides with fix16_div, and the program holds the interrupt mask over each of its own
 *             divisions: the rule's other way
 *    On the native emulator a read of the quotient doesn't wait yet for the division's 39 cycles (#591), so the window
 *    a handler can land in is shorter there than on the console, and the divu mode breaks fewer quotients than the
 *    console would: divu_handler.py asks only that some break.
 *    The lines, decimal:
 *      "time <pairs> <ticks unmasked> <ticks masked>"  FRT ticks (8 cycles each) for <pairs> fix16_div calls with no
 *                                                      handler, without and with the mask over each call, the least
 *                                                      of TIME_RUNS runs
 *      "mode <name> <handler calls> <div wrong> <atan2 wrong> <handler wrong>"
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

/* The operand pairs, and the rounds over them in each mode. */
#define PAIRS			1024U
#define ROUNDS			4U
/* fix16_div's operands: positive, a from 1.0 to about 73.8 and b from 0.5 to about 14.3, so a / b stays far under
 * fix16's 32768 and the DIVU never overflows. */
#define DIVIDEND_BASE		0x00010000UL
#define DIVIDEND_STEP		0x00001234UL
#define DIVISOR_BASE		0x00008000UL
#define DIVISOR_STEP		0x00000377UL
/* fix16_atan2's point: the operands moved so the point goes round all four quadrants. */
#define ATAN2_Y_OFFSET		FIX16(37.0)
#define ATAN2_X_OFFSET		FIX16(7.0)
/* The handler's own divisions: 7.0 / 2.0 is 3.5 in fix16, and 1000 / 7 is 142 in integers. */
#define HANDLER_DIVIDEND	FIX16(7.0)
#define HANDLER_DIVISOR		FIX16(2.0)
#define HANDLER_QUOTIENT	FIX16(3.5)
#define HANDLER_INT_DIVIDEND	1000
#define HANDLER_INT_DIVISOR	7
#define HANDLER_INT_QUOTIENT	142
/* The FRT's compare match: a handler call every FRT_INTERVAL counts of 8 cycles (CPU_FRT_CLOCK_DIV_8), 1600
 * cycles, more than the soft handler's 64-bit division takes, so the program still runs between two calls. */
#define FRT_INTERVAL		200
/* The runs of the timing loop: an interrupt of the program's own (V-BLANK) can land in one; the least is kept. */
#define TIME_RUNS		4U

#define MODE_NONE		0U
#define MODE_SOFT		1U
#define MODE_DIVU		2U
#define MODE_MASK		3U
#define MODE_COUNT		4U

static const char * const _mode_names[MODE_COUNT] = {
	"none",
	"soft",
	"divu",
	"mask"
};

static fix16_t _dividends[PAIRS];
static fix16_t _divisors[PAIRS];
static fix16_t _ys[PAIRS];
static fix16_t _xs[PAIRS];
static fix16_t _div_refs[PAIRS];
static angle_t _atan2_refs[PAIRS];

static volatile uint32_t _mode;
static volatile uint32_t _handler_calls;
static volatile uint32_t _handler_wrong;
/* The handler's operands, volatile so GCC divides at run time and doesn't fold the constants. */
static volatile fix16_t _handler_dividend = HANDLER_DIVIDEND;
static volatile fix16_t _handler_divisor = HANDLER_DIVISOR;
static volatile int32_t _handler_int_dividend = HANDLER_INT_DIVIDEND;
static volatile int32_t _handler_int_divisor = HANDLER_INT_DIVISOR;
/* Where the timing loop's quotients go, so the loop isn't dropped. */
static volatile fix16_t _sink;

static void
_frt_oca(void)
{
	/* The match doesn't clear the FRT: put it back to 0 for the next one, FRT_INTERVAL counts on. */
	cpu_frt_count_set(0);
	_handler_calls++;

	if (_mode == MODE_SOFT) {
		const fix16_t quotient = (fix16_t)(((int64_t)_handler_dividend << 16) / _handler_divisor);
		const int32_t int_quotient = _handler_int_dividend / _handler_int_divisor;

		if ((quotient != HANDLER_QUOTIENT) || (int_quotient != HANDLER_INT_QUOTIENT)) {
			_handler_wrong++;
		}
	} else {
		if (fix16_div(_handler_dividend, _handler_divisor) != HANDLER_QUOTIENT) {
			_handler_wrong++;
		}
	}
}

static void
_pairs_make(void)
{
	for (uint32_t i = 0; i < PAIRS; i++) {
		const uint32_t dividend = DIVIDEND_BASE + (i * DIVIDEND_STEP);
		const uint32_t divisor = DIVISOR_BASE + (i * DIVISOR_STEP);

		_dividends[i] = (fix16_t)dividend;
		_divisors[i] = (fix16_t)divisor;
		_div_refs[i] = (fix16_t)(((uint64_t)dividend << 16) / divisor);

		_ys[i] = (fix16_t)dividend - ATAN2_Y_OFFSET;
		_xs[i] = (fix16_t)divisor - ATAN2_X_OFFSET;
		_atan2_refs[i] = fix16_atan2(_ys[i], _xs[i]);
	}
}

/* fix16_div with the interrupt mask at 15 from before the division starts until its quotient is read. */
static fix16_t
_div_masked(fix16_t dividend, fix16_t divisor)
{
	const uint32_t sr = cpu_reg_sr_get();

	cpu_reg_sr_set(sr | CPU_SR_I_BITS_MASK);
	const fix16_t quotient = fix16_div(dividend, divisor);
	cpu_reg_sr_set(sr);

	return quotient;
}

static angle_t
_atan2_masked(fix16_t y, fix16_t x)
{
	const uint32_t sr = cpu_reg_sr_get();

	cpu_reg_sr_set(sr | CPU_SR_I_BITS_MASK);
	const angle_t angle = fix16_atan2(y, x);
	cpu_reg_sr_set(sr);

	return angle;
}

/* The FRT ticks PAIRS fix16_div calls take, the least of TIME_RUNS runs, with no handler on. */
static uint32_t
_time_divs(bool masked)
{
	uint32_t least = UINT32_MAX;

	for (uint32_t run = 0; run < TIME_RUNS; run++) {
		cpu_frt_count_set(0);

		for (uint32_t i = 0; i < PAIRS; i++) {
			_sink = masked ? _div_masked(_dividends[i], _divisors[i]) : fix16_div(_dividends[i], _divisors[i]);
		}

		const uint32_t ticks = cpu_frt_count_get();

		if (ticks < least) {
			least = ticks;
		}
	}

	return least;
}

static void
_mode_run(uint32_t mode)
{
	uint32_t div_wrong = 0;
	uint32_t atan2_wrong = 0;
	const bool masked = (mode == MODE_MASK);

	_mode = mode;
	_handler_calls = 0;
	_handler_wrong = 0;

	if (mode != MODE_NONE) {
		cpu_frt_oca_set(FRT_INTERVAL, _frt_oca);
		cpu_frt_count_set(0);
	}

	for (uint32_t round = 0; round < ROUNDS; round++) {
		for (uint32_t i = 0; i < PAIRS; i++) {
			const fix16_t quotient = masked ? _div_masked(_dividends[i], _divisors[i])
			    : fix16_div(_dividends[i], _divisors[i]);
			const angle_t angle = masked ? _atan2_masked(_ys[i], _xs[i]) : fix16_atan2(_ys[i], _xs[i]);

			if (quotient != _div_refs[i]) {
				div_wrong++;
			}

			if (angle != _atan2_refs[i]) {
				atan2_wrong++;
			}
		}
	}

	cpu_frt_oca_clear();

	printf("mode %s %lu %lu %lu %lu\n", _mode_names[mode], (unsigned long)_handler_calls,
	    (unsigned long)div_wrong, (unsigned long)atan2_wrong, (unsigned long)_handler_wrong);
}

int
main(void)
{
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);

	_pairs_make();

	const uint32_t ticks_unmasked = _time_divs(false);
	const uint32_t ticks_masked = _time_divs(true);

	printf("time %lu %lu %lu\n", (unsigned long)PAIRS, (unsigned long)ticks_unmasked, (unsigned long)ticks_masked);

	for (uint32_t mode = 0; mode < MODE_COUNT; mode++) {
		_mode_run(mode);
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
