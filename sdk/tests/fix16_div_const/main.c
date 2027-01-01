/**
 *    Name:         main.c
 *    Description:  fix16_div_const on the SH-2 (#1269): the C and the C++ function of each divisor beside fix16_div,
 *                  over dividends at the ends, around changes of the quotient and spread between, the constants the
 *                  header's macros made of each divisor, the cycles of a call and what a read of the division unit
 *                  waits; printed over the master's SCI, which fix16_div_const.py checks.
 *    Version:      0.1.0
 *    Created:      01-01-2027
 *    Modified:     01-01-2027
 *    Author:       Sebastian Toyos
 *
 *    The lines:
 *      k <name> <divisor> <k> <odd> <p> <L> <M3> <I> <F high> <F low>   the constants of a divisor
 *      r <name> <dividends> <fit> <C wrong> <C++ wrong>                  against the reference
 *      x <name> <dividend> <C> <C++> <reference>                        the first wrong ones
 *      w <name> <dividend> <C>                                          some quotients that don't fit
 *      t <name> <CKS1-0> <ticks>                                        TIMING_CALLS calls
 *    The reference of a quotient that fits is fix16_div's, with a divisor it can't know when built; of one that
 *    doesn't, the low 32 bits of (dividend << 16) / divisor by libgcc's 64-bit division.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16.h>

#include "divisors.h"

/* The ends: this many dividends from each of INT32_MIN, INT32_MAX and, both ways, 0 */
#define ENDS			256L
/* Changes of the quotient: this many at the first quotients, at the last, and spread between */
#define CHANGES			600UL
/* Spread dividends, by a linear congruential generator (Numerical Recipes' constants) */
#define SPREAD			4096UL
#define SPREAD_MULTIPLIER	1664525UL
#define SPREAD_INCREMENT	1013904223UL
/* How many wrong ones, and how many that don't fit, are printed of a divisor */
#define SHOWN			4UL

/* The calls a timing makes: under one wrap of the FRC at phi/8 (65536 ticks, 524288 cycles) at 500 cycles a call */
#define TIMING_CALLS		1000UL
#define TIMING_VALUES		64UL
#define TIMING_MASK		15U

typedef fix16_t (*shape_t)(fix16_t);

#define DECLARE(name, value)								\
	fix16_t c_##name(fix16_t dividend);						\
	fix16_t cxx_##name(fix16_t dividend);

DIVISORS(DECLARE)

typedef struct {
	const char *name;
	int32_t divisor;
	shape_t c;
	shape_t cxx;
	uint32_t k, odd, p, l, m3, i;
	uint64_t f;
} divisor_t;

#define ENTRY(name, value)								\
	{										\
		#name, FIX16(value), c_##name, cxx_##name,				\
		__FIX16_DC_K(FIX16(value)), __FIX16_DC_ODD(FIX16(value)),		\
		__FIX16_DC_P(FIX16(value)), __FIX16_DC_L(FIX16(value)),			\
		__FIX16_DC_M3(FIX16(value)), __FIX16_DC_I(FIX16(value)),		\
		__FIX16_DC_F(FIX16(value))						\
	},

static const divisor_t _divisors[] = {
	DIVISORS(ENTRY)
};

#define DIVISOR_COUNT		(sizeof(_divisors) / sizeof(_divisors[0]))

static uint32_t _tested, _fit, _wrong_c, _wrong_cxx, _shown_wrong, _shown_nofit;

static void
_dividend(const divisor_t *divisor, uint32_t bits)
{
	/* Read back through volatiles, so that fix16_div's divisor is no constant and the dividend isn't folded */
	volatile int32_t held_divisor = divisor->divisor;
	volatile int32_t held = (int32_t)bits;

	const int32_t a = held;
	const int32_t d = held_divisor;
	const uint32_t n = (a < 0) ? (0U - (uint32_t)a) : (uint32_t)a;
	const uint32_t m = (d < 0) ? (0U - (uint32_t)d) : (uint32_t)d;
	const bool negative = (a < 0) != (d < 0);
	const bool fits = ((uint64_t)n << 16) < (((uint64_t)m << 31) + (negative ? m : 0U));

	const uint32_t reference = fits
	    ? (uint32_t)fix16_div(a, d)
	    : (uint32_t)(((int64_t)a * 65536) / d);
	const uint32_t got_c = (uint32_t)divisor->c(a);
	const uint32_t got_cxx = (uint32_t)divisor->cxx(a);

	_tested++;
	_fit += fits ? 1U : 0U;
	_wrong_c += (got_c != reference) ? 1U : 0U;
	_wrong_cxx += (got_cxx != reference) ? 1U : 0U;

	if (((got_c != reference) || (got_cxx != reference)) && (_shown_wrong < SHOWN)) {
		_shown_wrong++;
		printf("x %s %08lX %08lX %08lX %08lX\n", divisor->name, (unsigned long)a, (unsigned long)got_c,
		    (unsigned long)got_cxx, (unsigned long)reference);
	}
	/* Every 97th that doesn't fit, so that the ones shown aren't four neighbours */
	if (!fits && (_shown_nofit < SHOWN) && ((_tested % 97U) == 0U)) {
		_shown_nofit++;
		printf("w %s %08lX %08lX\n", divisor->name, (unsigned long)a, (unsigned long)got_c);
	}
}

/* The two dividends beside the change to quotient q, of either sign: the least magnitude whose quotient is q or
 * more is ceil(q x m / 65536) */
static void
_change(const divisor_t *divisor, uint32_t m, uint64_t q)
{
	const uint64_t n = ((q * m) + 0xFFFFU) >> 16;

	if (n > 0x80000000ULL) {
		return;
	}
	_dividend(divisor, (uint32_t)n);
	_dividend(divisor, (uint32_t)n - 1U);
	_dividend(divisor, 0U - (uint32_t)n);
	_dividend(divisor, 1U - (uint32_t)n);
}

static void
_check(const divisor_t *divisor)
{
	const int32_t d = divisor->divisor;
	const uint32_t m = (d < 0) ? (0U - (uint32_t)d) : (uint32_t)d;
	/* The largest quotient a fix16 holds, or the largest the dividends reach */
	const uint64_t reached = ((uint64_t)0x80000000U << 16) / m;
	const uint64_t q_max = (reached < 0x7FFFFFFFULL) ? reached : 0x7FFFFFFFULL;

	_tested = _fit = _wrong_c = _wrong_cxx = _shown_wrong = _shown_nofit = 0;

	for (int32_t i = 0; i < ENDS; i++) {
		_dividend(divisor, 0x80000000U + (uint32_t)i);
		_dividend(divisor, 0x7FFFFFFFU - (uint32_t)i);
		_dividend(divisor, (uint32_t)i);
		_dividend(divisor, 0U - (uint32_t)i);
	}
	for (uint32_t j = 1; j <= CHANGES; j++) {
		_change(divisor, m, j);
		_change(divisor, m, (q_max > j) ? (q_max - j + 1U) : j);
		_change(divisor, m, (q_max / CHANGES) * j);
	}
	uint32_t value = (uint32_t)d;
	for (uint32_t i = 0; i < SPREAD; i++) {
		value = (value * SPREAD_MULTIPLIER) + SPREAD_INCREMENT;
		_dividend(divisor, value);
	}

	printf("r %s %lu %lu %lu %lu\n", divisor->name, (unsigned long)_tested, (unsigned long)_fit,
	    (unsigned long)_wrong_c, (unsigned long)_wrong_cxx);
}

static fix16_t __noinline
_identity(fix16_t dividend)
{
	return dividend;
}

/* fix16_div by 3.0, with the call a program's own code would make: the divisor in a register */
static fix16_t __noinline
_by_unit(fix16_t dividend)
{
	return fix16_div(dividend, FIX16(3.0));
}

/* A read of the division unit right after its start, and one after TIMING_NOPS nops: what the first waits is the
 * second's nops less the difference. The unit takes 39 cycles (SH7604 Hardware Manual 10.3, p.292) */
#define TIMING_NOPS		48

static fix16_t __noinline
_read_at_once(fix16_t dividend)
{
	cpu_divu_fix16_set(dividend, FIX16(3.0));

	return (fix16_t)cpu_divu_quotient_get();
}

static fix16_t __noinline
_read_after_nops(fix16_t dividend)
{
	cpu_divu_fix16_set(dividend, FIX16(3.0));
	__asm__ volatile (".rept " __XSTRING(TIMING_NOPS) "\n\tnop\n\t.endr");

	return (fix16_t)cpu_divu_quotient_get();
}

static volatile fix16_t _values[TIMING_VALUES];
static volatile fix16_t _sink;

static void
_time(const char *name, shape_t shape)
{
	volatile shape_t held = shape;
	const shape_t call = held;
	/* Static, and its divisor read cache-through, as cpu/perf.h says its fields must be */
	static cpu_perf_t perf;
	fix16_t sum = 0;

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(TIMING_MASK);
	/* The first pass fills the cache, the second is timed */
	for (uint32_t pass = 0; pass < 2; pass++) {
		cpu_perf_clear(&perf);
		cpu_perf_start(&perf);
		for (uint32_t i = 0; i < TIMING_CALLS; i++) {
			sum ^= call(_values[i % TIMING_VALUES]);
		}
		cpu_perf_stop(&perf);
	}
	cpu_intc_mask_set(mask);
	_sink = sum;

	const volatile uint8_t * const clock_div =
	    (const volatile uint8_t *)(CPU_CACHE_THROUGH | (uintptr_t)&perf.clock_div);

	printf("t %s %u %lu\n", name, (unsigned int)*clock_div, (unsigned long)cpu_perf_ticks_get(&perf));
}

int
main(void)
{
	cpu_perf_init();

	for (uint32_t i = 0; i < DIVISOR_COUNT; i++) {
		const divisor_t * const divisor = &_divisors[i];

		printf("k %s %08lX %lu %lu %lu %lu %08lX %08lX %08lX %08lX\n", divisor->name,
		    (unsigned long)divisor->divisor, (unsigned long)divisor->k, (unsigned long)divisor->odd,
		    (unsigned long)divisor->p, (unsigned long)divisor->l, (unsigned long)divisor->m3,
		    (unsigned long)divisor->i, (unsigned long)(divisor->f >> 32), (unsigned long)divisor->f);
		_check(divisor);
	}

	for (uint32_t i = 0; i < TIMING_VALUES; i++) {
		_values[i] = (fix16_t)((i * SPREAD_INCREMENT) + SPREAD_MULTIPLIER);
	}
	_time("empty", _identity);
	_time("fix16_div", _by_unit);
	_time("read_at_once", _read_at_once);
	_time("read_after_nops", _read_after_nops);
	for (uint32_t i = 0; i < DIVISOR_COUNT; i++) {
		_time(_divisors[i].name, _divisors[i].c);
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
