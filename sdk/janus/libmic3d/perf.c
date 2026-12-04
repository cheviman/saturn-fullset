/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <stdio.h>

#include <cpu/perf.h>

#include <gamemath/defs.h>

#include "internal.h"

#if MIC3D_PERF == 1
// Microseconds in a millisecond, for __perf_str's milliseconds.
#define US_PER_MS	1000
// fix16_t's fraction bits (gamemath/fix16.h: 16.16).
#define FIX16_FRAC_BITS	16

// libmic3d runs on the master, whose FRT Janus's start-up sets to phi/8 (cpu_init.c); cpu_perf_init counts its
// wraps there, called only where they aren't counted yet: it puts the count back to 0, under a cpu_perf interval
// the program began (#415). It no longer calls cpu_frt_init itself, which set FRC to 0 under any other reader of it.
void
__perf_init(void)
{
    if (!cpu_perf_counting()) {
        cpu_perf_init();
    }
}

void
__perf_counter_init(perf_counter_t *perf_counter)
{
    cpu_perf_clear(perf_counter);
}

void
__perf_counter_start(perf_counter_t *perf_counter)
{
    // The counter holds the last interval, as libmic3d's own did, not a sum.
    cpu_perf_clear(perf_counter);
    cpu_perf_start(perf_counter);
}

void
__perf_counter_end(perf_counter_t *perf_counter)
{
    cpu_perf_stop(perf_counter);
}

size_t
__perf_str(const perf_counter_t *perf_counter, char *buffer)
{
    // Milliseconds by the clock in force (cpu_perf_us_get), with one decimal: fix16's 16 fraction bits hold
    // the microseconds' part of a millisecond, and its integer part up to 32767 ms.
    const uint64_t us = cpu_perf_us_get(perf_counter);
    const fix16_t time = (fix16_t)((us << FIX16_FRAC_BITS) / US_PER_MS);

    return fix16_str(time, buffer, 1);
}
#endif /* MIC3D_PERF */
