/**
 *    Name:         main.c
 *    Description:  gamemath's vector lengths on the SH-2 (#1270): fix16_vec2_length, fix16_vec3_length and
 *                  fix16_vec4_length against a copy of them as before #1270 (before.h), over vectors of each range of
 *                  length, written to VDP2 VRAM for fix16_vec_length.py to check against the integer root; and the
 *                  cycles of each, before against after, in interleaved passes over the master's FRT.
 *    Version:      0.1.0
 *    Created:      01-01-2027
 *    Modified:     01-01-2027
 *    Author:       Sebastian Toyos
 *
 *    The vectors, for each of the three sizes, VEC_COUNT in each of RANGES ranges (fix16_vec_length.py checks the
 *    record holds them): the largest component from the range's span of magnitudes, the others the LCG's words under
 *    it in magnitude, so that the length is in the range the name says. The first two ranges are under 32.0 in every
 *    component, which the library's path leaves as before; the rest are past it.
 *
 *    The record, 32-bit words in VDP2 VRAM from RECORD_OFFSET (nothing else writes VDP2 VRAM in this program): for
 *    each size, range and vector, the four components (the ones the size has none of are 0), then the library's
 *    length, then the copy's; and last, at RECORD_OFFSET itself, RECORD_MAGIC and the words after it.
 *
 *    The cost's line, "cost <CKS1-0>" and then each pass as "<size><range><version>:<calls>:<FRT ticks>", the version
 *    b (before, the copy) or a (after, the library), with the baseline e, a call that does nothing, first and last.
 *    Each size and range runs four pairs, b a, a b, a b, b a: each version takes each place as often. Each call goes
 *    through a volatile pointer.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include "before.h"

#define SIZES                   3U
#define RANGES                  6U
#define VEC_COUNT               48U
#define TOTAL                   (SIZES * RANGES * VEC_COUNT)

/* Numerical Recipes' LCG; SEED is #1270. */
#define LCG_MUL                 1664525UL
#define LCG_ADD                 1013904223UL
#define SEED                    1270UL

#define RECORD_OFFSET           0x00000UL
#define RECORD_MAGIC            0x31323730UL    /* "1270" */
#define RECORD_HEADER_WORDS     2U

#define TIMING_ORDER            "baababba"
#define TIMING_ORDER_COUNT      (sizeof(TIMING_ORDER) - 1)
#define TIMING_PASSES           (2U + (SIZES * RANGES * TIMING_ORDER_COUNT))
/* The SH-2's interrupt mask that holds off every interrupt during a pass (SR's I3-I0 at 15). */
#define TIMING_MASK             15U

/* The ranges' spans of the largest component's magnitude, raw: its length is from the span's start to its end times the
 * square root of the size, and stays in the range fix16_vec_length.py names. The last is past fix16's largest. */
static const uint32_t _span_from[RANGES] = {
	0x00000010UL, 0x00010000UL, 0x00200000UL, 0x00B50000UL, 0x03E80000UL, 0x6E000000UL
};
static const uint32_t _span_to[RANGES] = {
	0x00008000UL, 0x000F0000UL, 0x005A0000UL, 0x01F40000UL, 0x3FFF0000UL, 0x7FFF0000UL
};

typedef union {
	fix16_vec2_t two;
	fix16_vec3_t three;
	fix16_vec4_t four;
	fix16_t words[4];
} vector_t;

typedef fix16_t (*length_t)(const vector_t *);

static uint32_t _lcg = SEED;

static uint32_t
_next(void)
{
	_lcg = (_lcg * LCG_MUL) + LCG_ADD;

	return _lcg;
}

static fix16_t
_signed_of(uint32_t magnitude, uint32_t sign)
{
	return ((sign & 0x80000000UL) != 0) ? -(fix16_t)magnitude : (fix16_t)magnitude;
}

static fix16_t __noinline
_empty(const vector_t *v)
{
	(void)v;

	return 0;
}

static fix16_t __noinline
_after2(const vector_t *v)
{
	return fix16_vec2_length(&v->two);
}

static fix16_t __noinline
_after3(const vector_t *v)
{
	return fix16_vec3_length(&v->three);
}

static fix16_t __noinline
_after4(const vector_t *v)
{
	return fix16_vec4_length(&v->four);
}

static fix16_t __noinline
_before2(const vector_t *v)
{
	return _before_vec2_length(&v->two);
}

static fix16_t __noinline
_before3(const vector_t *v)
{
	return _before_vec3_length(&v->three);
}

static fix16_t __noinline
_before4(const vector_t *v)
{
	return _before_vec4_length(&v->four);
}

/* Through volatile pointers: with -flto a call could be inlined into the loop or worked out from constants, and neither
 * the check nor the cost would then be the call a program makes. The wrappers are the same for both versions, so they
 * cancel between them. */
static length_t volatile _functions[SIZES][2] = {
	{ _before2, _after2 },
	{ _before3, _after3 },
	{ _before4, _after4 }
};
static length_t volatile _baseline = _empty;

static vector_t _vectors[SIZES][RANGES][VEC_COUNT];
static fix16_t _out[VEC_COUNT];
static cpu_perf_t _perf[TIMING_PASSES];
static char _pass_name[TIMING_PASSES][4];

static void
_vectors_build(void)
{
	for (uint32_t s = 0; s < SIZES; s++) {
		for (uint32_t r = 0; r < RANGES; r++) {
			for (uint32_t i = 0; i < VEC_COUNT; i++) {
				const uint32_t from = _span_from[r];
				const uint32_t largest = from + (_next() % (_span_to[r] - from));
				fix16_t *words = _vectors[s][r][i].words;

				words[0] = _signed_of(largest, _next());

				for (uint32_t k = 1; k < 4; k++) {
					const uint32_t magnitude = _next() % largest;
					const uint32_t sign = _next();

					words[k] = (k < (s + 2U)) ? _signed_of(magnitude, sign) : 0;
				}

				/* Past fix16's largest, every component of the size is near the end. */
				if (r == (RANGES - 1U)) {
					for (uint32_t k = 1; k < (s + 2U); k++) {
						words[k] = _signed_of(from + (_next() % (_span_to[r] - from)), _next());
					}
				}
			}
		}
	}
}

static void
_timed_pass(uint32_t pass, uint32_t s, uint32_t r, length_t length, char version)
{
	_pass_name[pass][0] = (char)('2' + s);
	_pass_name[pass][1] = (char)('0' + r);
	_pass_name[pass][2] = version;
	_pass_name[pass][3] = '\0';

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(TIMING_MASK);
	cpu_perf_clear(&_perf[pass]);
	cpu_perf_start(&_perf[pass]);
	for (uint32_t i = 0; i < VEC_COUNT; i++) {
		_out[i] = length(&_vectors[s][r][i]);
	}
	cpu_perf_stop(&_perf[pass]);
	cpu_intc_mask_set(mask);
}

int
main(void)
{
	cpu_perf_init();

	_vectors_build();

	volatile uint32_t *record = (volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + RECORD_OFFSET);
	uint32_t at = RECORD_HEADER_WORDS;

	for (uint32_t s = 0; s < SIZES; s++) {
		for (uint32_t r = 0; r < RANGES; r++) {
			for (uint32_t i = 0; i < VEC_COUNT; i++) {
				const vector_t *v = &_vectors[s][r][i];

				for (uint32_t k = 0; k < 4; k++) {
					record[at++] = (uint32_t)v->words[k];
				}
				record[at++] = (uint32_t)_functions[s][1](v);
				record[at++] = (uint32_t)_functions[s][0](v);
			}
		}
	}
	record[1] = at;
	record[0] = RECORD_MAGIC;

	uint32_t pass = 0;

	_timed_pass(pass++, 0, 0, _baseline, 'e');
	for (uint32_t s = 0; s < SIZES; s++) {
		for (uint32_t r = 0; r < RANGES; r++) {
			for (uint32_t o = 0; o < TIMING_ORDER_COUNT; o++) {
				_timed_pass(pass++, s, r, _functions[s][(TIMING_ORDER[o] == 'b') ? 0 : 1], TIMING_ORDER[o]);
			}
		}
	}
	_timed_pass(pass++, 0, 0, _baseline, 'e');

	printf("cost %u", (unsigned int)_perf[0].clock_div);
	for (uint32_t p = 0; p < pass; p++) {
		printf(" %s:%u:%lu", _pass_name[p], (unsigned int)VEC_COUNT, (unsigned long)cpu_perf_ticks_get(&_perf[p]));
	}
	printf("\n");

	printf("done\n");

	while (true) {
	}

	return 0;
}
