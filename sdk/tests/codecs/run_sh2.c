/**
 *    Name:         run_sh2.c
 *    Description:  The codecs disc's decoder on the master SH-2 (#50): the whole clip, a piece at a time, each piece
 *                  timed with the master's FRT (cpu_perf) with nothing else running, and the heap and the stack it
 *                  took.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>

#include "alloc.h"
#include "codecs_test.h"
#include "decoder.h"
#include "run.h"

// The FRT's interrupt only (tests/compress's _quiet_begin): the CPU at 14 lets the OVI (15) count the wraps, and the
// SCU masked keeps its interrupts out of the time.
#define MASK_FRT_ONLY	14

// What the stack is filled with under this function's frame, to see how far the decoder reaches, and the bytes left
// alone: the stack guard's and some more at its end (cpu/ubc.h), and what is under the frame that fills it.
#define STACK_FILL	0x5AC0DEC5UL
#define STACK_KEEP_END	256
#define STACK_KEEP_TOP	128

static int16_t _out[DECODER_CHANNELS_MAX][CODECS_PIECE];
static cpu_perf_t _perf;

static void
_time_begin(void)
{
	cpu_perf_clear(&_perf);
	cpu_perf_start(&_perf);
}

// The ticks since _time_begin.
static uint32_t
_time_end(void)
{
	cpu_perf_stop(&_perf);
	return cpu_perf_ticks_get(&_perf);
}

static inline uintptr_t
_stack_pointer_get(void)
{
	uintptr_t sp;

	__asm__ volatile ("mov r15, %0" : "=r" (sp));
	return sp;
}

static uint32_t *
_stack_fill_begin(void)
{
	uint8_t * const end = cpu_dual_master_stack_end_get();

	return (uint32_t *)(void *)(end + STACK_KEEP_END);
}

static void __attribute__((noinline))
_stack_fill(void)
{
	volatile uint32_t * const end = (uint32_t *)((_stack_pointer_get() - STACK_KEEP_TOP) & ~(uintptr_t)3);

	for (volatile uint32_t *p = _stack_fill_begin(); p < end; p++) {
		*p = STACK_FILL;
	}
}

// The bytes from the lowest word that changed up to the caller's stack pointer.
static uint32_t __attribute__((noinline))
_stack_reach(uintptr_t from)
{
	const volatile uint32_t *p = _stack_fill_begin();

	while ((uintptr_t)p < from && *p == STACK_FILL) {
		p++;
	}
	return from - (uintptr_t)p;
}

static uint32_t
_hash(uint32_t hash, uint32_t channels, uint32_t samples)
{
	for (uint32_t i = 0; i < samples; i++) {
		for (uint32_t c = 0; c < channels; c++) {
			const uint16_t s = (uint16_t)_out[c][i];

			hash = (hash ^ (s >> 8)) * CODECS_FNV_PRIME;
			hash = (hash ^ (s & 0xFF)) * CODECS_FNV_PRIME;
		}
	}
	return hash;
}

void
codecs_run_init(void)
{
}

void
codecs_run(const uint8_t *data, uint32_t size, volatile uint32_t *words)
{
	int16_t * const out[DECODER_CHANNELS_MAX] = { _out[0], _out[1] };
	decoder_info_t info = { 0, 0 };
	uint32_t samples = 0;
	uint32_t hash = CODECS_FNV_OFFSET;
	uint32_t decode = 0;
	uint32_t longest = 0;

	codecs_alloc_peak_clear();
	const uintptr_t sp = _stack_pointer_get();
	_stack_fill();

	const uint32_t scu_mask = scu_ic_mask_get();
	scu_ic_mask_set(SCU_IC_MASK_ALL);
	const uint8_t cpu_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(MASK_FRT_ONLY);

	_time_begin();
	const int failed = decoder_open(data, size, &info);
	uint32_t start = _time_end();

	while (failed == 0) {
		_time_begin();
		const uint32_t got = decoder_read(out, CODECS_PIECE);
		const uint32_t ticks = _time_end();

		if (got == 0) {
			break;
		}
		if (samples == 0) {
			start += ticks;
		} else {
			decode += ticks;
			if (ticks > longest) {
				longest = ticks;
			}
		}
		samples += got;
		hash = _hash(hash, info.channels, got);
	}

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);

	words[CODECS_C_STACK] = _stack_reach(sp);
	words[CODECS_C_HEAP] = codecs_alloc_peak_get();
	if (failed != 0) {
		return;
	}
	decoder_close();

	words[CODECS_C_RATE] = info.rate;
	words[CODECS_C_CHANNELS] = info.channels;
	words[CODECS_C_SAMPLES] = samples;
	words[CODECS_C_HASH] = hash;
	words[CODECS_C_START] = start;
	words[CODECS_C_DECODE] = decode;
	words[CODECS_C_PIECE] = longest;
	words[CODECS_C_OK] = 1;
}
