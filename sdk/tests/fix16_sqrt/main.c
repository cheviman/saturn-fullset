/**
 *    Name:         main.c
 *    Description:  gamemath's fix16_sqrt on the SH-2 (#301): the root of each named value and of a sweep over
 *                  every non-negative fix16, printed over the master's SCI with the value, and the FRT ticks a
 *                  pass of all of them takes; fix16_sqrt.py reads them from --sci-out and checks each root
 *                  against the exact integer root of the value.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    A root's line is "<case> <value> <root>", the raw fix16 words, eight hex digits each. The named cases go from
 *    0 and one step through 2^30 raw (16384.0), where libyaul's loop started to lose the remainder's top bit, and
 *    #136's 30000.0 to 0x7FFFFFFF, fix16's largest, and three negative values, whose 32 bits fix16_sqrt reads as
 *    unsigned. The sweep's values are SWEEP_COUNT, one in each 2^25 from 0 to 2^31, at a low part that changes from
 *    one to the next. The cost's line is "cost <calls> <CKS1-0> <ticks of each pass>": TIMING_PASSES passes over
 *    every value, each timed alone with the FRT (cpu_perf) at interrupt mask 15.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16.h>

/* The sweep: SWEEP_COUNT values, value k at k * SWEEP_STRIDE plus (k * SWEEP_SCATTER) modulo SWEEP_STRIDE. The
 * stride splits 0 to 2^31 into SWEEP_COUNT parts; SWEEP_SCATTER is any odd number, there only so that the values'
 * low bits are not all 0. */
#define SWEEP_COUNT		64UL
#define SWEEP_STRIDE		0x02000000UL
#define SWEEP_SCATTER		0x01234567UL

/* Passes over every value for the cost: the first may find the code and the values out of the cache; the
 * script reports the last. cpu_perf counts one FRC wrap in an interval at mask 15 and loses the ones after it
 * (cpu/perf.h), so a pass must take under one wrap's 65536 ticks: the script checks that it does. */
#define TIMING_PASSES		4UL
/* The SH-2's interrupt mask that holds off every interrupt during a pass (SR's I3-I0 at 15). */
#define TIMING_MASK		15U

typedef struct {
	const char *name;
	uint32_t value;
} test_case_t;

static const test_case_t _cases[] = {
	/* Zero, one to three steps, a quarter, one, two, 2.25 and 100.0: square roots well under 2^30. */
	{ "zero",		0x00000000UL },
	{ "step1",		0x00000001UL },
	{ "step2",		0x00000002UL },
	{ "step3",		0x00000003UL },
	{ "quarter",		0x00004000UL },
	{ "one",		0x00010000UL },
	{ "two",		0x00020000UL },
	{ "nine_quarters",	0x00024000UL },
	{ "hundred",		0x00640000UL },
	/* Around 2^30 raw (16384.0, a root of 128.0): the old loop's first wrong value is 0x40000200 (modelled). */
	{ "below_2_30",		0x3FFFFFFFUL },
	{ "at_2_30",		0x40000000UL },
	{ "past_2_30",		0x40000001UL },
	{ "past_2_30_511",	0x400001FFUL },
	{ "past_2_30_512",	0x40000200UL },
	/* 30000.0: #136's length of 173.2 squared, which the old loop took for 160.15. */
	{ "len173_sqr",		0x75300000UL },
	/* 181.0 squared, 32761.0, and the step under it, whose root is the step under 181.0. */
	{ "root181",		0x7FF90000UL },
	{ "below_root181",	0x7FF8FFFFUL },
	/* fix16's largest, 32767.99998, and the step under it. */
	{ "max_less",		0x7FFFFFFEUL },
	{ "max",		0x7FFFFFFFUL },
	/* Negative: -1.0 read as 65535.0, -32768.0 as 32768.0, one step under 0 as 65535.99998. */
	{ "neg_one",		0xFFFF0000UL },
	{ "min",		0x80000000UL },
	{ "neg_step",		0xFFFFFFFFUL },
};

#define CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))
#define VALUE_COUNT		(CASE_COUNT + SWEEP_COUNT)

/* Not const and read through a volatile pointer: with -flto, fix16_sqrt of a constant could be worked out by the
 * compiler, and neither the check nor the cost would then be the SH-2's. */
static uint32_t _values[VALUE_COUNT];
static uint32_t _roots[VALUE_COUNT];
static cpu_perf_t _perf[TIMING_PASSES];

static void
_pass(void)
{
	volatile const uint32_t * const values = _values;

	for (uint32_t i = 0; i < VALUE_COUNT; i++) {
		_roots[i] = (uint32_t)fix16_sqrt((fix16_t)values[i]);
	}
}

int
main(void)
{
	cpu_perf_init();

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		_values[i] = _cases[i].value;
	}
	for (uint32_t k = 0; k < SWEEP_COUNT; k++) {
		_values[CASE_COUNT + k] = (k * SWEEP_STRIDE) + ((k * SWEEP_SCATTER) % SWEEP_STRIDE);
	}

	for (uint32_t p = 0; p < TIMING_PASSES; p++) {
		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(TIMING_MASK);
		cpu_perf_clear(&_perf[p]);
		cpu_perf_start(&_perf[p]);
		_pass();
		cpu_perf_stop(&_perf[p]);
		cpu_intc_mask_set(mask);
	}

	for (uint32_t i = 0; i < VALUE_COUNT; i++) {
		if (i < CASE_COUNT) {
			printf("%s ", _cases[i].name);
		} else {
			printf("sweep%02lu ", (unsigned long)(i - CASE_COUNT));
		}
		printf("%08lX %08lX\n", (unsigned long)_values[i], (unsigned long)_roots[i]);
	}

	printf("cost %lu %u", (unsigned long)VALUE_COUNT, (unsigned int)_perf[0].clock_div);
	for (uint32_t p = 0; p < TIMING_PASSES; p++) {
		printf(" %lu", (unsigned long)cpu_perf_ticks_get(&_perf[p]));
	}
	printf("\n");

	printf("done\n");

	while (true) {
	}

	return 0;
}
