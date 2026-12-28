/**
 *    Name:         ring_test.c
 *    Description:  The sound driver's copy (sdk/sound/ring.h, #1136) on the 68000, compared byte by byte with a
 *                  copy that says what it should be: ring_copy() and ring_zero() at every alignment and at lengths
 *                  around their turns, and stream_copy() in steps over 8 and 16 bit samples, with the loop and
 *                  one pass, odd counts, odd places and loop starts in the middle of a step. Nothing around what
 *                  is written may change. results.h says what it leaves.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdbool.h>

#include "ring.h"
#include "results.h"

void start(void) __attribute__((noreturn));

/* The sample, and the ring with room around it: longs, so an offset is the address's alignment. */
#define SOURCE_BYTES		4096
#define RING_BYTES		2048
#define GUARD			8
#define CANARY			0xA5

static uint32_t source_longs[SOURCE_BYTES / 4];
static uint32_t ring_longs[RING_BYTES / 4];
static uint8_t expected[RING_BYTES];

static volatile uint16_t *const results = (volatile uint16_t *)RESULTS_AT;

static void
expect_reset(void)
{
	uint8_t *ring = (uint8_t *)ring_longs;

	for (uint16_t i = 0; i < RING_BYTES; i++) {
		ring[i] = CANARY;
		expected[i] = CANARY;
	}
}

/* The ring against what it should hold, over the bytes up to end and GUARD past them. */
static bool
ring_as_expected(uint16_t end)
{
	const volatile uint8_t *ring = (const volatile uint8_t *)ring_longs;

	for (uint16_t i = 0; i < end + GUARD; i++) {
		if (ring[i] != expected[i])
			return false;
	}
	return true;
}

static void
count(bool right)
{
	results[RESULT_CASES]++;
	if (right)
		return;
	if (results[RESULT_WRONG]++ == 0)
		results[RESULT_FIRST] = results[RESULT_CASES];
}

/* ring_copy() and ring_zero(), bytes bytes to offset d from offset f. */
static void
one_copy(uint16_t d, uint16_t f, uint16_t bytes)
{
	const uint8_t *source = (const uint8_t *)source_longs;

	expect_reset();
	for (uint16_t i = 0; i < bytes; i++)
		expected[GUARD + d + i] = source[f + i];
	ring_copy((uint32_t)(uintptr_t)ring_longs + GUARD + d, (uint32_t)(uintptr_t)source_longs + f, bytes);
	count(ring_as_expected(GUARD + d + bytes));

	expect_reset();
	for (uint16_t i = 0; i < bytes; i++)
		expected[GUARD + d + i] = 0;
	ring_zero((uint32_t)(uintptr_t)ring_longs + GUARD + d, bytes);
	count(ring_as_expected(GUARD + d + bytes));
}

/* The sample's samples from next, count of them from the ring's sample first, as stream_copy() is to leave them,
 * a sample at a time. loop_back: the samples before the end at which the loop goes back (1 is right). */
static uint32_t
expect_stream(const stream_t *s, uint32_t next, uint16_t first, uint16_t n, uint16_t loop_back)
{
	const uint8_t *source = (const uint8_t *)source_longs;
	const uint16_t size = s->pcm8b ? 1 : 2;

	for (uint16_t i = 0; i < n; i++) {
		bool silent = false;

		if (s->loop) {
			if (next == s->length - loop_back)
				next = s->loop_start;
		} else if (next == s->length) {
			silent = true;
		}
		for (uint16_t b = 0; b < size; b++)
			expected[GUARD + (first + i) * size + b] = silent ? 0 : source[next * size + b];
		if (!silent)
			next++;
	}
	return next;
}

/* A stream from its first sample, three steps of n samples at the ring's sample first. */
static bool
one_stream(uint16_t pcm8b, uint16_t loop, uint32_t length, uint32_t loop_start, uint16_t first, uint16_t n,
	uint16_t loop_back)
{
	stream_t s = {
		.source = (uint32_t)(uintptr_t)source_longs,
		.length = length,
		.loop_start = loop_start,
		.next = 0,
		.ring = (uint32_t)(uintptr_t)ring_longs + GUARD,
		.pcm8b = pcm8b,
		.loop = loop,
	};
	bool right = true;
	uint32_t next = 0;

	for (uint16_t step = 0; step < 3; step++) {
		const bool over = !loop && s.next == length;

		expect_reset();
		next = expect_stream(&s, next, first, n, loop_back);
		if (stream_copy(&s, first, n) != over || s.next != next)
			right = false;
		if (!ring_as_expected(GUARD + (first + n) * (pcm8b ? 1 : 2)))
			right = false;
	}
	return right;
}

void
start(void)
{
	static const uint16_t lengths[] = { 126, 127, 128, 129, 130, 255, 256, 257, 511, 512, 513 };
	static const struct {
		uint32_t length;
		uint32_t loop_start;
	} samples[] = {
		{ 1001, 0 }, { 1000, 1 }, { 700, 333 }, { 601, 500 }, { 300, 297 }, { 259, 2 },
	};
	static const uint16_t firsts[] = { 0, 1, 2, 3, 100, 255 };
	static const uint16_t counts[] = { 1, 7, 63, 255, 256, 257 };
	uint8_t *source = (uint8_t *)source_longs;
	uint16_t x = 1;

	for (uint16_t i = 0; i < SOURCE_BYTES; i++) {
		/* A 16-bit linear congruential generator (a 25173, c 13849): bytes that don't repeat soon. */
		x = x * 25173 + 13849;
		source[i] = x >> 8;
	}
	for (uint16_t i = RESULT_DONE; i <= RESULT_CONTROL; i++)
		results[i] = 0;

	for (uint16_t d = 0; d < 4; d++) {
		for (uint16_t f = 0; f < 4; f++) {
			for (uint16_t bytes = 0; bytes <= 72; bytes++)
				one_copy(d, f, bytes);
			for (uint16_t i = 0; i < sizeof(lengths) / sizeof(lengths[0]); i++)
				one_copy(d, f, lengths[i]);
		}
	}

	for (uint16_t pcm8b = 0; pcm8b < 2; pcm8b++) {
		for (uint16_t loop = 0; loop < 2; loop++) {
			for (uint16_t s = 0; s < sizeof(samples) / sizeof(samples[0]); s++) {
				for (uint16_t i = 0; i < sizeof(firsts) / sizeof(firsts[0]); i++) {
					for (uint16_t n = 0; n < sizeof(counts) / sizeof(counts[0]); n++)
						count(one_stream(pcm8b, loop, samples[s].length, samples[s].loop_start,
							firsts[i], counts[n], 1));
				}
			}
		}
	}

	/* The control: the loop going back one sample late is not what stream_copy() does, and the comparison has to
	 * see it. */
	for (uint16_t pcm8b = 0; pcm8b < 2; pcm8b++) {
		if (!one_stream(pcm8b, 1, 259, 2, 1, 256, 0))
			results[RESULT_CONTROL]++;
	}

	results[RESULT_DONE] = RESULTS_DONE;
	while (true) {
	}
}
