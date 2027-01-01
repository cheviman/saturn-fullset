/**
 *    Name:         every.c
 *    Description:  fix16_div_const over every one of the 2^32 dividends, on the PC (#1269): the header's own macros,
 *                  built with sdk/host as a program's logic is, against (dividend x 65536) / divisor in 64 bits.
 *                  fix16_div_const.py builds and runs it; it also gives it random.h, divisors it made up, which are
 *                  checked around changes of the quotient and at the ends.
 *    Version:      0.1.0
 *    Created:      01-01-2027
 *    Modified:     01-01-2027
 *    Author:       Sebastian Toyos
 *
 *    A line a divisor: "<name> <dividends> <wrong> <first wrong dividend>". The divisor of the reference is read
 *    through a volatile, so that the PC's compiler makes no reciprocal of its own for it.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <gamemath/fix16.h>

#include "divisors.h"
#include "random.h"

#define SHAPE(name, value)								\
	static fix16_t c_##name(fix16_t a) { return fix16_div_const(a, FIX16(value)); }

DIVISORS(SHAPE)

#define RANDOM_SHAPE(name, raw)								\
	static fix16_t c_##name(fix16_t a) { return fix16_div_const(a, (fix16_t)(raw)); }

RANDOM_DIVISORS(RANDOM_SHAPE)

static uint32_t
_reference(int32_t a, int32_t d)
{
	return (uint32_t)(((int64_t)a * 65536) / d);
}

/* Each function's loop is its own, so that the quotient is inlined and the PC runs the 2^32 in seconds */
#define EVERY(name, value)								\
	{										\
		volatile int32_t held = FIX16(value);					\
		const int32_t d = held;							\
		uint64_t wrong = 0;							\
		int64_t first = INT64_MAX;						\
											\
		_Pragma("omp parallel for reduction(+ : wrong) reduction(min : first) schedule(static)") \
		for (int64_t i = INT32_MIN; i <= INT32_MAX; i++) {			\
			if ((uint32_t)c_##name((int32_t)i) != _reference((int32_t)i, d)) {	\
				wrong++;						\
				first = (i < first) ? i : first;			\
			}								\
		}									\
		printf("%s 4294967296 %llu %lld\n", #name, (unsigned long long)wrong,	\
		    (wrong != 0) ? (long long)first : 0LL);				\
		fflush(stdout);								\
		failed |= (wrong != 0);							\
	}

typedef fix16_t (*shape_t)(fix16_t);

/* A made-up divisor: the ends, and both sides of SAMPLED changes of the quotient */
#define SAMPLED		20000

static int
_sampled(const char *name, shape_t shape, int32_t d)
{
	volatile int32_t held = d;
	const uint32_t m = (d < 0) ? (0U - (uint32_t)d) : (uint32_t)d;
	const uint64_t reached = ((uint64_t)0x80000000U << 16) / m;
	uint64_t tested = 0, wrong = 0;
	int64_t first = 0;

	for (uint32_t j = 0; j < SAMPLED; j++) {
		/* The first quotients, the last, and spread between */
		const uint64_t q = ((j & 3U) == 0U) ? j : (((j & 3U) == 1U) ? (reached - j) : ((reached / SAMPLED) * j));
		const uint64_t n = ((q * m) + 0xFFFFU) >> 16;
		const uint32_t beside[8] = {
			(uint32_t)n, (uint32_t)n - 1U, 0U - (uint32_t)n, 1U - (uint32_t)n,
			0x80000000U + j, 0x7FFFFFFFU - j, j, 0U - j
		};

		for (uint32_t e = (n > 0x80000000ULL) ? 4U : 0U; e < 8U; e++) {
			tested++;
			if ((uint32_t)shape((int32_t)beside[e]) != _reference((int32_t)beside[e], held)) {
				first = (wrong == 0) ? (int32_t)beside[e] : first;
				wrong++;
			}
		}
	}
	if (wrong != 0) {
		printf("%s %llu %llu %lld\n", name, (unsigned long long)tested, (unsigned long long)wrong,
		    (long long)first);
	}

	return (wrong != 0);
}

int
main(int argc, char **argv)
{
	int failed = 0;

	(void)argv;
	/* Any argument leaves out the 2^32 loops: the made-up divisors alone */
	if (argc < 2) {
		DIVISORS(EVERY)
	}

	int random_failed = 0;
	uint32_t count = 0;

#define RANDOM_RUN(name, raw)								\
	random_failed += _sampled(#name, c_##name, (fix16_t)(raw));			\
	count++;

	RANDOM_DIVISORS(RANDOM_RUN)
	printf("random %u %d\n", count, random_failed);

	return (failed || (random_failed != 0)) ? EXIT_FAILURE : EXIT_SUCCESS;
}
