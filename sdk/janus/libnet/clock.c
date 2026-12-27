/**
 *    Name:         clock.c
 *    Description:  libnet's milliseconds on the Saturn (#47), from the FRT of the CPU that asks, as cpu/perf.h extends it
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    clock_gettime(CLOCK_MONOTONIC) is the same clock in nanoseconds, with 64-bit divisions and the RTC's code behind it;
 *    this is asked several times a turn.
 */

#include <stdbool.h>
#include <stdint.h>

#include <cpu/frt.h>
#include <cpu/map.h>
#include <cpu/perf.h>

#include <cpu-internal.h>

#include "net-internal.h"

#define TCR_CKS_MASK	0x03
#define MS_PER_SECOND	1000

static bool _asked;
static uint32_t _count;
static uint32_t _ms;
// Ticks past the last whole millisecond.
static uint32_t _left;

uint32_t
__net_ms_get(void)
{
	// The program may have taken the FRT's overflow since (cpu/perf.h): the time goes on from here.
	if (!_asked || !cpu_perf_counting()) {
		if (!cpu_perf_counting()) {
			cpu_perf_init();
		}
		_asked = true;
		_count = cpu_perf_count_get();
		_left = 0;
		return _ms;
	}

	const volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	// phi/8, /32 or /128 (SH7604 hardware manual, 11.2.6, p. 302).
	const uint32_t ticks_per_ms = (__cpu_perf_clock_hz_get() >> (3 + (2 * (cpu_ioregs->tcr & TCR_CKS_MASK)))) / MS_PER_SECOND;
	const uint32_t now = cpu_perf_count_get();
	const uint32_t ticks = (now - _count) + _left;

	_count = now;

	if (ticks >= ticks_per_ms) {
		_ms += ticks / ticks_per_ms;
		_left = ticks % ticks_per_ms;
	} else {
		_left = ticks;
	}

	return _ms;
}

uint32_t
__net_ticks_get(void)
{
	(void)__net_ms_get();

	return cpu_perf_count_get();
}
