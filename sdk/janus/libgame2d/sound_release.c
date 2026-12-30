/**
 *    Name:         sound_release.c
 *    Description:  How long ago a sound's slot was keyed off for another sound (#1243), on the master's free-running
 *                  timer. Apart from sound.c, which is built on the PC too (sdk/host), where there is no timer.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 */

#include <cpu/frt.h>
#include <cpu/perf.h>

#include "sound-internal.h"

// How long a slot goes on sounding once keyed off. The driver gives its slots the fastest release, RR 1FH
// (sound/driver.c's slot_start(); ST-077-R2 p. 41): on the console the attenuation moves a step each quarter of a
// sample at that rate (docs/decisions.md, #202), so its 1,024 steps are 256 of the SCSP's samples, 5.8 ms, at any
// pitch with the driver's KRS 0. The rest up to 6 ms is the sample that takes the KYONEX. codec_qoa_pool_replace()
// waits the same (libcodec/qoa_pool.c's RELEASE_US).
//? No console run has heard a slot taken: the figure is the envelope's.
#define RELEASE_US		6000

uint16_t
__game2d_sound_release_start(void)
{
	return cpu_frt_count_get();
}

bool
__game2d_sound_release_over(uint16_t since)
{
	// FRC is 16 bits and goes round every 19.5 ms at phi/8 (cpu/perf.h): a time of a lap or more reads shorter than it
	// was, and the sound then waits for the next frame's end. No interrupt is taken and nothing is written.
	// A program that sets the timer's count between the two can make it read longer, and the slot's cut be heard.
	const uint16_t ticks = (uint16_t)(cpu_frt_count_get() - since);

	return cpu_perf_ticks_us(ticks, cpu_frt_clock_div_get(), cpu_perf_clock_get()) >= RELEASE_US;
}
