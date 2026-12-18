/**
 *    Name:         perf.h
 *    Description:  Time counters for either SH-2 on its own FRT: start, stop, ticks and microseconds by
 *                  the clock in force, readable by the other CPU (#114).
 *    Version:      0.1.1
 *    Created:      23-11-2026
 *    Modified:     18-12-2026 (0.1.1: an example for every function, #44);
 *                  02-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_CPU_PERF_H_
#define _JANUS_CPU_PERF_H_

/// @file
/// @brief Time counters for either SH-2 on its own FRT: start, stop, ticks and microseconds by the
/// clock in force.

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/// @defgroup CPU_PERF CPU time counters
/// @{

// Each SH-2 has its own FRT (SH7604 hardware manual, section 11, p.295): the master's counts the
// master's clock and the slave's the slave's, so a counter started and stopped on one CPU measures that
// CPU's time. FRC is 16 bits; cpu_perf_init has this CPU's overflow interrupt (OVI) count its wraps,
// and cpu_perf_count_get puts the two together in 32 bits. FRC is never written: the timing sample's
// 1 ms waits, and anything else reading FRC on this CPU, are left as they run.
//
// The counter itself is in memory, and every access to it goes through the cache-through partition
// (CPU_CACHE_THROUGH, A31-A29 = 001, p.216): the SH-2's cache is write-through (p.219), so a store
// always reaches memory, but the other CPU's cache can hold the line from before; reading through the
// cache-through address skips it. So a counter the slave stops is read by the master as it is in
// memory, wherever it is declared (work RAM high or low).

/// @brief The clock the CPUs run at: the SMPC's PLL, by the console's TV standard and the horizontal
/// resolution's mode (ST-169-R1 p.3, table 1.1, "DOT SEL OFF Status").
typedef enum cpu_perf_clock {
	/// @brief NTSC, 320-pixel horizontal resolution: the clock the SMPC's PLL runs at.
	CPU_PERF_CLOCK_NTSC_320,
	/// @brief NTSC, 352-pixel horizontal resolution: the clock the SMPC's PLL runs at.
	CPU_PERF_CLOCK_NTSC_352,
	/// @brief PAL, 320-pixel horizontal resolution: the clock the SMPC's PLL runs at.
	CPU_PERF_CLOCK_PAL_320,
	/// @brief PAL, 352-pixel horizontal resolution: the clock the SMPC's PLL runs at.
	CPU_PERF_CLOCK_PAL_352
} cpu_perf_clock_t;

/// @brief A counter. Its fields are read with cpu_perf_ticks_get and cpu_perf_us_get, which go
/// through the cache-through partition; reading them directly may read the cache's old copy.
typedef struct cpu_perf {
	/// FRT ticks the stops added up since cpu_perf_clear.
	uint32_t ticks;
	/// cpu_perf_count_get at the last cpu_perf_start.
	uint32_t start;
	/// TCR's CKS1-0 at the last cpu_perf_start: the divisor the ticks are counted with.
	uint8_t clock_div;
} cpu_perf_t;

/// @brief Has this CPU's FRT overflow interrupt count FRC's wraps.
///
/// @details Call it on each CPU that measures, after that CPU's cpu_frt_init (which clears the OVI
/// handler; Janus's slave start-up calls it before the slave's entry runs). It takes this CPU's OVI:
/// a later cpu_frt_ovi_set on this CPU stops the counting.
///
/// A wrap is counted when the OVI is taken, so this CPU must take it: an interval in which the CPU
/// stays at interrupt mask 15 (the FRT's level, as in an FRT interrupt handler, cpu_dual's ICI entries
/// included) across more than one wrap loses the wraps after the first. One FRC wrap is 65536 ticks:
/// 19.5 ms at phi/8 in NTSC 320 mode, 18.3 ms in NTSC 352 mode.
///
/// ### Example
/// @code{.c}
/// // Call after cpu_frt_init on each CPU that measures (slave start-up already calls it).
/// cpu_perf_init();
/// @endcode
void cpu_perf_init(void);

/// @brief Whether this CPU's FRT overflow interrupt counts FRC's wraps: cpu_perf_init has run on this CPU, and no
/// cpu_frt_init or cpu_frt_ovi_set has taken the interrupt since.
///
/// @details What calls cpu_perf_init only when this is false leaves this CPU's count as it runs: an interval
/// another cpu_perf_start began stays right (#390).
/// @return True if this CPU's FRT overflow interrupt is counting FRC wraps.
///
/// ### Example
/// @code{.c}
/// if (!cpu_perf_counting())
/// 	cpu_perf_init();
/// @endcode
bool cpu_perf_counting(void);

/// @brief This CPU's FRC extended to 32 bits by the wraps cpu_perf_init counts.
/// @return This CPU's FRC extended to 32 bits by the wraps cpu_perf_init counts.
///
/// ### Example
/// @code{.c}
/// uint32_t now = cpu_perf_count_get(); // this CPU's FRT count, since cpu_perf_init
/// @endcode
uint32_t cpu_perf_count_get(void);

/// @brief Sets the counter's ticks to 0.
/// @param perf The counter to clear, setting its ticks to 0.
///
/// ### Example
/// @code{.c}
/// static cpu_perf_t frame_counter;
///
/// cpu_perf_clear(&frame_counter);
/// @endcode
void cpu_perf_clear(cpu_perf_t *perf);

/// @brief Starts an interval on this CPU.
/// @param perf The counter whose interval starts; records the current count and clock divisor.
///
/// ### Example
/// @code{.c}
/// static cpu_perf_t frame_counter;
///
/// cpu_perf_start(&frame_counter);
/// @endcode
void cpu_perf_start(cpu_perf_t *perf);

/// @brief Ends the interval cpu_perf_start began on this CPU and adds its ticks to the counter.
/// @param perf The counter whose interval ends; adds the elapsed ticks to its total.
///
/// ### Example
/// @code{.c}
/// static cpu_perf_t frame;
/// cpu_perf_clear(&frame);
/// cpu_perf_start(&frame);
/// // the work measured
/// cpu_perf_stop(&frame);
/// uint32_t us = cpu_perf_us_get(&frame);
/// @endcode
void cpu_perf_stop(cpu_perf_t *perf);

/// @brief The ticks the counter has added up, read from memory (cache-through).
/// @param perf The counter to read, through the cache-through partition.
/// @return The accumulated FRT ticks since the last cpu_perf_clear.
///
/// ### Example
/// @code{.c}
/// static cpu_perf_t frame;
/// cpu_perf_clear(&frame);
/// cpu_perf_start(&frame);
/// // the work measured
/// cpu_perf_stop(&frame);
/// uint32_t ticks = cpu_perf_ticks_get(&frame);
/// @endcode
uint32_t cpu_perf_ticks_get(const cpu_perf_t *perf);

/// @brief The counter's time in microseconds, rounded, by the clock in force
/// (cpu_perf_clock_get) and the divisor the counter counted with.
/// @param perf The counter to convert, through the cache-through partition.
/// @return The accumulated time in microseconds, or UINT32_MAX if it exceeds 32 bits.
///
/// ### Example
/// @code{.c}
/// static cpu_perf_t frame;
/// cpu_perf_clear(&frame);
/// cpu_perf_start(&frame);
/// // the work measured
/// cpu_perf_stop(&frame);
/// uint32_t us = cpu_perf_us_get(&frame);
/// @endcode
uint32_t cpu_perf_us_get(const cpu_perf_t *perf);

/// @brief The clock in force: the TV standard VDP2 reports and the clock the BIOS set.
/// @return The clock in force: the TV standard VDP2 reports and the clock the BIOS set.
///
/// ### Example
/// @code{.c}
/// cpu_perf_clock_t clock = cpu_perf_clock_get();
/// @endcode
cpu_perf_clock_t cpu_perf_clock_get(void);

/// @brief Ticks of an FRT counting at phi/(8, 32 or 128) (TCR's CKS1-0 0 to 2) to microseconds,
/// rounded to the nearest, at the given clock. CKS1-0 3 (the external clock FTCI) has no time: 0. A time past
/// 32 bits of microseconds (over 71 minutes) gives UINT32_MAX.
/// @param ticks The number of FRT ticks to convert.
/// @param clock_div TCR's CKS1-0 at the time of counting; CKS1-0 3 (external clock) gives 0.
/// @param clock The clock in force when the ticks were counted.
/// @return Microseconds rounded to the nearest, or UINT32_MAX if the time exceeds 32 bits.
///
/// ### Example
/// @code{.c}
/// cpu_perf_clock_t clock = cpu_perf_clock_get();
/// uint32_t us = cpu_perf_ticks_us(1000, 0, clock);
/// @endcode
uint32_t cpu_perf_ticks_us(uint32_t ticks, uint8_t clock_div, cpu_perf_clock_t clock);

/// @}

__END_DECLS

#endif /* !_JANUS_CPU_PERF_H_ */
