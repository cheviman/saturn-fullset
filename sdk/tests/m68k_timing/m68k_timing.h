/**
 *    Name:         m68k_timing.h
 *    Description:  The 68000 timing probe (cheviman/saturn-chevoz#219): where its results are in sound RAM.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef M68K_TIMING_H
#define M68K_TIMING_H

#define MT_RESULTS		0x7E000
#define MT_W_MAGIC		0
#define MT_W_STATE		1
// Two words a figure, the high one first: the passes of kernel k in phase p (0: no slot keyed on; 1: all 32 on).
#define MT_W_PASSES(p, k)	(2 + 2 * ((p) * MT_KERNELS + (k)))
#define MT_MAGIC		0x6819
#define MT_STATE_DONE		0x00D0
#define MT_PHASES		2
#define MT_KERNELS		6
// The kernel's instructions, and the window: MT_TICKS ticks of timer A, each 256 samples of 256 68000 cycles.
#define MT_OPS			16
#define MT_TICKS		64
#define MT_WINDOW_CYCLES	(MT_TICKS * 256UL * 256UL)

#endif /* !M68K_TIMING_H */
