/**
 *    Name:         main.c
 *    Description:  The four gamemath fixes Janus took from libyaul (#496) on the SH-2: fix16_overflow_add and
 *                  fix16_overflow_sub (97403f46), fix16_lerp8 (7f7712a4), fix16_high_mul (6f49abf9) and
 *                  fix16_atan2 (a86fc8d7), each on its cases, printed over the master's SCI; fix16_upstream_fixes.py
 *                  reads them from --sci-out and checks each against the exact value.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A line is the function's short name, its arguments and what it gave, as raw words of eight hex digits:
 *    "add <a> <b> <overflow> <sum>", "sub <a> <b> <overflow> <diff>", "lerp8 <a> <b> <t> <result>",
 *    "hmul <a> <b> <result>", "atan2 <y> <x> <angle>" (the angle's 16 bits). A sum or difference that overflowed is
 *    not written by the function: the disc prints UNWRITTEN there.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16.h>

/* What the output word holds before the call: fix16_overflow_add/_sub don't write it when they overflow. */
#define UNWRITTEN		0xDEADBEEFUL

typedef struct {
	uint32_t a;
	uint32_t b;
} pair_t;

/* add and sub: no overflow, overflow at each end, and the results at the edges that still fit. */
static const pair_t _adds[] = {
	{ 0x00000001UL, 0x00000002UL },
	{ 0x00018000UL, 0xFFFDC000UL },	/* 1.5 + -2.25 */
	{ 0xFFFFFFFFUL, 0xFFFFFFFEUL },	/* -1 + -2: libyaul's test took it for an overflow */
	{ 0xC0000000UL, 0xC0000000UL },	/* fits: 0x80000000 */
	{ 0x7FFFFFFFUL, 0x00000001UL },	/* overflows: libyaul's test missed it */
	{ 0x40000000UL, 0x40000000UL },
	{ 0x7FFF0000UL, 0x00010000UL },
	{ 0x80000000UL, 0xFFFFFFFFUL },
};

static const pair_t _subs[] = {
	{ 0x00000001UL, 0x00000002UL },
	{ 0x00030000UL, 0x00050000UL },	/* 3 - 5 */
	{ 0xFFFFFFFFUL, 0x00000001UL },	/* -1 - 1: libyaul's test took it for an overflow */
	{ 0xFFFFFFFFUL, 0x7FFFFFFFUL },	/* fits: 0x80000000 */
	{ 0x7FFFFFFFUL, 0xFFFFFFFFUL },	/* overflows: libyaul's test missed it */
	{ 0x80000000UL, 0x00000001UL },
	{ 0x00000000UL, 0x80000000UL },
};

/* lerp8: a and b, at each of the weights. */
static const pair_t _lerps[] = {
	{ 0x00000000UL, 0x00010000UL },	/* 0 to 1.0 */
	{ 0xFFF60000UL, 0x000A0000UL },	/* -10.0 to 10.0 */
	{ 0x00648000UL, 0xFFFCC000UL },	/* 100.5 to -3.25 */
	{ 0x03E80000UL, 0x03E80000UL },	/* 1000.0 to itself */
};

static const uint8_t _weights[] = { 0, 1, 64, 127, 128, 129, 200, 254, 255 };

/* high_mul: the high word of the 64-bit product, past 16 bits each way. */
static const pair_t _hmuls[] = {
	{ 0x00010000UL, 0x00010000UL },
	{ 0x40000000UL, 0x00040000UL },
	{ 0x7FFFFFFFUL, 0x7FFFFFFFUL },
	{ 0x80000000UL, 0x7FFFFFFFUL },
	{ 0x80000000UL, 0x80000000UL },
	{ 0xFFFFFFFFUL, 0x00000001UL },
	{ 0x12345678UL, 0x9ABCDEF0UL },
	{ 0x00123456UL, 0x00ABCDEFUL },
};

/* atan2: y and x, r sin and r cos of each angle rounded to fix16: every octant, the axes, and a large, a small and
 * an odd radius. fix16_upstream_fixes.py checks the angle against the y and x printed, not against these comments. */
static const pair_t _atans[] = {
	{ 0x00000000UL, 0x000A0000UL },	/* r 10, 0 deg */
	{ 0x0001BC8AUL, 0x0009D91CUL },	/* r 10, 10 deg */
	{ 0x0003D3ABUL, 0x00093D22UL },	/* r 10, 22.5 deg */
	{ 0x00050000UL, 0x0008A906UL },	/* r 10, 30 deg */
	{ 0x00071232UL, 0x00071232UL },	/* r 10, 45 deg */
	{ 0x0008A906UL, 0x00050000UL },	/* r 10, 60 deg */
	{ 0x0009D91CUL, 0x0001BC8AUL },	/* r 10, 80 deg */
	{ 0x0009D91CUL, 0xFFFE4376UL },	/* r 10, 100 deg */
	{ 0x00071232UL, 0xFFF8EDCEUL },	/* r 10, 135 deg */
	{ 0x0001BC8AUL, 0xFFF626E4UL },	/* r 10, 170 deg */
	{ 0x00000000UL, 0xFFF60000UL },	/* r 10, 180 deg */
	{ 0xFFFE4376UL, 0xFFF626E4UL },	/* r 10, -170 deg */
	{ 0xFFF8EDCEUL, 0xFFF8EDCEUL },	/* r 10, -135 deg */
	{ 0xFFF60000UL, 0x00000000UL },	/* r 10, -90 deg */
	{ 0xFFF756FAUL, 0x00050000UL },	/* r 10, -60 deg */
	{ 0xFFFE4376UL, 0x0009D91CUL },	/* r 10, -10 deg */
	{ 0x0002F791UL, 0x03E7FEE0UL },	/* r 1000, 0.17 deg */
	{ 0x0000025DUL, 0x0000048BUL },	/* r 0.02, 27.5 deg */
	{ 0x02E31A87UL, 0xFECDDA6FUL },	/* r 800, 112.5 deg */
};

#define COUNT(x)		(sizeof(x) / sizeof((x)[0]))

/* Read through a volatile pointer: with -flto the compiler could work a call of constants out, and the result
 * would then not be the SH-2's. */
static uint32_t
_read(const uint32_t *p)
{
	return *(volatile const uint32_t *)p;
}

int
main(void)
{
	for (uint32_t i = 0; i < COUNT(_adds); i++) {
		fix16_t sum = (fix16_t)UNWRITTEN;
		const bool overflow = fix16_overflow_add((fix16_t)_read(&_adds[i].a), (fix16_t)_read(&_adds[i].b), &sum);

		printf("add %08lX %08lX %08lX %08lX\n", (unsigned long)_adds[i].a, (unsigned long)_adds[i].b,
		    (unsigned long)overflow, (unsigned long)(uint32_t)sum);
	}

	for (uint32_t i = 0; i < COUNT(_subs); i++) {
		fix16_t diff = (fix16_t)UNWRITTEN;
		const bool overflow = fix16_overflow_sub((fix16_t)_read(&_subs[i].a), (fix16_t)_read(&_subs[i].b), &diff);

		printf("sub %08lX %08lX %08lX %08lX\n", (unsigned long)_subs[i].a, (unsigned long)_subs[i].b,
		    (unsigned long)overflow, (unsigned long)(uint32_t)diff);
	}

	for (uint32_t i = 0; i < COUNT(_lerps); i++) {
		for (uint32_t w = 0; w < COUNT(_weights); w++) {
			const uint8_t t = *(volatile const uint8_t *)&_weights[w];
			const fix16_t r = fix16_lerp8((fix16_t)_read(&_lerps[i].a), (fix16_t)_read(&_lerps[i].b), t);

			printf("lerp8 %08lX %08lX %08lX %08lX\n", (unsigned long)_lerps[i].a, (unsigned long)_lerps[i].b,
			    (unsigned long)t, (unsigned long)(uint32_t)r);
		}
	}

	for (uint32_t i = 0; i < COUNT(_hmuls); i++) {
		const int32_t r = fix16_high_mul((fix16_t)_read(&_hmuls[i].a), (fix16_t)_read(&_hmuls[i].b));

		printf("hmul %08lX %08lX %08lX\n", (unsigned long)_hmuls[i].a, (unsigned long)_hmuls[i].b,
		    (unsigned long)(uint32_t)r);
	}

	for (uint32_t i = 0; i < COUNT(_atans); i++) {
		const angle_t r = fix16_atan2((fix16_t)_read(&_atans[i].a), (fix16_t)_read(&_atans[i].b));

		printf("atan2 %08lX %08lX %08lX\n", (unsigned long)_atans[i].a, (unsigned long)_atans[i].b,
		    (unsigned long)(uint16_t)r);
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
