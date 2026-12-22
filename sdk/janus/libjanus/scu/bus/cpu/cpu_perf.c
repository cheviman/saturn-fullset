/**
 *    Name:         cpu_perf.c
 *    Description:  Time counters for either SH-2 on its own FRT (#114): see cpu/perf.h.
 *    Version:      0.2.1
 *    Created:      23-11-2026
 *    Modified:     21-12-2026 (0.2.1: one interrupt mask a count, #931),
 *                  08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>

#include <bios.h>

#include <cpu/cache.h>
#include <cpu/dual.h>
#include <cpu/frt.h>
#include <cpu/map.h>
#include <cpu/perf.h>

#include <vdp2/tvmd.h>

// FTCSR's OVF (bit 1): set when FRC goes from H'FFFF to H'0000 (SH7604 hardware manual, 11.2.5, p.301).
#define FTCSR_OVF		0x02
// TCR's CKS1-0 (bits 1-0, p.302): 0 to 2 count phi/8, phi/32 and phi/128; 3 counts the external FTCI.
#define TCR_CKS_MASK		0x03
#define TCR_CKS_EXTERNAL	0x03
// phi/8 << (2 * CKS): the divisors of CKS1-0 0, 1 and 2 (p.302).
#define FRT_DIV_BASE		8UL
// FRC is 16 bits (11.2.1, p.298): a wrap is 65536 ticks.
#define FRC_BITS		16
#define US_PER_SECOND		1000000ULL

// The clocks, ST-169-R1 p.3 (table 1.1, "DOT SEL OFF Status"): the PLL runs the SH-2s at 26.8741 MHz
// (NTSC) or 26.6875 MHz (PAL) in 320 mode, and at 28.6364 MHz or 28.4375 MHz in 352 mode. The manual
// gives four decimals: these are its values in Hz, no more exact than that.
static const uint32_t _clock_hz[] = {
	[CPU_PERF_CLOCK_NTSC_320] = CPU_CLOCK_NTSC_320_HZ,
	[CPU_PERF_CLOCK_NTSC_352] = CPU_CLOCK_NTSC_352_HZ,
	[CPU_PERF_CLOCK_PAL_320]  = CPU_CLOCK_PAL_320_HZ,
	[CPU_PERF_CLOCK_PAL_352]  = CPU_CLOCK_PAL_352_HZ
};

// FRC's wraps, one count per CPU, each written by its own CPU's OVI. Uncached so that neither CPU's
// cache keeps a copy of the line the other CPU writes.
static volatile uint32_t _wraps[2] __uncached;

static void _master_wrap(void);
static void _slave_wrap(void);

static inline volatile cpu_perf_t *
_through(const cpu_perf_t *perf)
{
	return (volatile cpu_perf_t *)((uintptr_t)perf | CPU_CACHE_THROUGH);
}

void
cpu_perf_init(void)
{
	const cpu_which_t which = cpu_dual_executor_get();

	_wraps[which] = 0;

	cpu_frt_ovi_set((which == CPU_MASTER) ? _master_wrap : _slave_wrap);
}

bool
cpu_perf_counting(void)
{
	const cpu_frt_ihr_t wrap = (cpu_dual_executor_get() == CPU_MASTER) ? _master_wrap : _slave_wrap;

	return (cpu_frt_ovi_get() == wrap);
}

// FRC's two bytes, through TEMP (cpu/frt.h): only for a caller that already has the interrupts masked.
static inline uint16_t __always_inline
_frc_read(volatile cpu_ioregs_t *cpu_ioregs)
{
	const uint16_t high = cpu_ioregs->frch;
	const uint16_t low = cpu_ioregs->frcl;

	return (uint16_t)((high << 8) | low);
}

// The wraps and FRC as one read gives them, which cpu_perf_count_get puts together in 32 bits and
// __cpu_perf_count_wide_get in 48.
// One mask over both: cpu_frt_count_get would take its own inside this one, and what the counter costs is in every
// interval it times (#931).
//ok, 21-12-2026
static inline void __always_inline
_count_read(uint32_t *wraps_out, uint16_t *count_out)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
	const cpu_which_t which = cpu_dual_executor_get();

	// At mask 15 the OVI can't run between reading the wraps and reading FRC, nor a handler that reads FRC between
	// its two bytes.
	const uint32_t i_bits = __cpu_frt_temp_lock();

	uint32_t wraps = _wraps[which];
	uint16_t count = _frc_read(cpu_ioregs);

	// A wrap whose OVI has not run yet (this CPU was at mask 15, here or before) is in FRC but not in
	// the wraps: OVF says so. FRC is read again after seeing the flag, since the first read may have
	// been the H'FFFF before it. The flag is left set: the OVI handler clears it when it counts the wrap, and until
	// then every read adds the same one.
	if ((cpu_ioregs->ftcsr & FTCSR_OVF) != 0) {
		count = _frc_read(cpu_ioregs);
		wraps++;
	}

	__cpu_frt_temp_unlock(i_bits);

	*wraps_out = wraps;
	*count_out = count;
}

uint32_t
cpu_perf_count_get(void)
{
	uint32_t wraps;
	uint16_t count;

	_count_read(&wraps, &count);

	return (wraps << FRC_BITS) | count;
}

// This CPU's FRC with its wraps above it, 48 bits: libc/sys/time.c's CLOCK_MONOTONIC takes them (#498), so that
// two of its reads can be years apart (2^48 ticks at phi/8 is 2.6 years in NTSC 320 mode) and not the 21 minutes
// that cpu_perf_count_get's 32 bits hold.
uint64_t
__cpu_perf_count_wide_get(void)
{
	uint32_t wraps;
	uint16_t count;

	_count_read(&wraps, &count);

	return ((uint64_t)wraps << FRC_BITS) | count;
}

void
cpu_perf_clear(cpu_perf_t *perf)
{
	_through(perf)->ticks = 0;
}

void
cpu_perf_start(cpu_perf_t *perf)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
	volatile cpu_perf_t * const p = _through(perf);

	p->clock_div = cpu_ioregs->tcr & TCR_CKS_MASK;
	// Last, so the interval starts as late as it can.
	p->start = cpu_perf_count_get();
}

void
cpu_perf_stop(cpu_perf_t *perf)
{
	// First, so the interval ends as early as it can.
	const uint32_t now = cpu_perf_count_get();

	volatile cpu_perf_t * const p = _through(perf);

	p->ticks += now - p->start;
}

uint32_t
cpu_perf_ticks_get(const cpu_perf_t *perf)
{
	return _through(perf)->ticks;
}

uint32_t
cpu_perf_us_get(const cpu_perf_t *perf)
{
	volatile cpu_perf_t * const p = _through(perf);

	return cpu_perf_ticks_us(p->ticks, p->clock_div, cpu_perf_clock_get());
}

cpu_perf_clock_t
cpu_perf_clock_get(void)
{
	const bool pal = (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL);
	const bool clock_352 = (bios_clock_speed_get() == CPU_CLOCK_SPEED_28MHZ);

	if (pal) {
		return clock_352 ? CPU_PERF_CLOCK_PAL_352 : CPU_PERF_CLOCK_PAL_320;
	}

	return clock_352 ? CPU_PERF_CLOCK_NTSC_352 : CPU_PERF_CLOCK_NTSC_320;
}

// The clock in force in hertz (cpu_perf_clock_get's): libc/sys/time.c's CLOCK_MONOTONIC turns ticks into
// nanoseconds with it (#498).
uint32_t
__cpu_perf_clock_hz_get(void)
{
	return _clock_hz[cpu_perf_clock_get()];
}

uint32_t
cpu_perf_ticks_us(uint32_t ticks, uint8_t clock_div, cpu_perf_clock_t clock)
{
	if ((clock_div & TCR_CKS_MASK) == TCR_CKS_EXTERNAL) {
		return 0;
	}

	const uint64_t divisor = FRT_DIV_BASE << (2 * (clock_div & TCR_CKS_MASK));
	const uint64_t hz = _clock_hz[clock];

	// ticks * divisor is the CPU's cycles: below 2^39, times 10^6 below 2^59.
	const uint64_t us = ((uint64_t)ticks * divisor * US_PER_SECOND + (hz / 2)) / hz;

	// 2^32 ticks at phi/32 or phi/128 are more microseconds than 32 bits hold (over 71 minutes).
	return (us > UINT32_MAX) ? UINT32_MAX : (uint32_t)us;
}

static void
_master_wrap(void)
{
	_wraps[CPU_MASTER]++;
}

static void
_slave_wrap(void)
{
	_wraps[CPU_SLAVE]++;
}
