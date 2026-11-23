/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _MIC3D_PERF_H_
#define _MIC3D_PERF_H_

#include <stddef.h>
#include <stdint.h>

#include <cpu/perf.h>

// libmic3d's counters are Janus's (#114): its own counted FRC's wraps with an OVI of its own, reset FRC to 0
// whenever no counter ran, and turned ticks into time by NTSC 320 mode's clock whatever the mode.
// A counter holds the ticks of its last start-end interval.
typedef cpu_perf_t perf_counter_t;

#if MIC3D_PERF == 1
void __perf_init(void);

void __perf_counter_init(perf_counter_t *perf_counter);
void __perf_counter_start(perf_counter_t *perf_counter);
void __perf_counter_end(perf_counter_t *perf_counter);
size_t __perf_str(const perf_counter_t *perf_counter, char *buffer);
#else
#define __perf_init()

#define __perf_counter_init(x)
#define __perf_counter_start(x)
#define __perf_counter_end(x)
#define __perf_str(x, y)
#endif /* MIC3D_PERF */

#endif /* !_MIC3D_PERF_H_ */
