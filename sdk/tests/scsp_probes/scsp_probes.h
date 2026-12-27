/**
 *    Name:         scsp_probes.h
 *    Description:  The sound probes' disc (cheviman/saturn-chevoz#113, #230, #336, #340): where its two 68000 programs
 *                  leave their results in sound RAM, and the figures both sides use.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SCSP_PROBES_H
#define SCSP_PROBES_H

// Every word of the results is 16 bits; a value past 65535 is two, the high one first.
#define SP_RESULTS		0x7C000
#define SP_W_MAGIC		0
#define SP_W_STATE		1
#define SP_STATE_DONE		0x00D0

// --- The DMA program (dma68k.c, #230) ---
#define SP_DMA_MAGIC		0x2300
// Lengths in words, one list a direction: DDIR 1 reads the registers into sound RAM; DDIR 0 writes the DSP's COEF,
// MADRS and program from zeros in sound RAM (0x700-0xBFF, 640 words: the only registers a transfer can fill without
// touching a slot or the common registers).
#define SP_DMA_LENGTHS		4
#define SP_DMA_CASES		(2 * SP_DMA_LENGTHS)	// DDIR 1 then DDIR 0
// The window the rounds are counted in: ticks of timer A, each 256 samples of 256 68000 cycles.
#define SP_DMA_TICKS		64
#define SP_DMA_WINDOW_CYCLES	(SP_DMA_TICKS * 256UL * 256UL)
// A case: the rounds with the transfer and without (two words each), the rounds whose transfer had not ended when the
// block did, and the passes of a DEXE poll until it reads 0, summed over SP_DMA_TRIALS.
#define SP_C_ROUNDS_DMA		0
#define SP_C_ROUNDS_NONE	2
#define SP_C_STUCK		4
#define SP_C_POLLS		5
#define SP_C_WORDS		6
#define SP_W_CASE(c, w)		(8 + (c) * SP_C_WORDS + (w))
#define SP_DMA_TRIALS		64
// Passes of a sample-flag loop in the 1st, 2nd and 3rd sample after a transfer's start, summed over SP_ONSET_TRIALS,
// with the longest transfer and without (two words each).
#define SP_ONSET_TRIALS		256
#define SP_W_ONSET(dma, s)	(SP_W_CASE(SP_DMA_CASES, 0) + 2 * (3 * (dma) + (s)))
// Passes of each of m68k_timing.h's kernels in its window: phase 0 with no slot and no DSP program, phase 1 with 32
// slots on and the DSP reading sound RAM on every odd step.
#define SP_W_KERNEL(p, k)	(SP_W_ONSET(2, 0) + 2 * ((p) * 6 + (k)))

// --- The EXTS program (exts68k.c, #340) ---
#define SP_EXTS_MAGIC		0x3400
#define SP_EXTS_READS		40000
// The control's register and value: slot 31's LSA.
#define SP_EXTS_CONTROL		0x5AA5
#define SP_EXTS_CONTROL_REG	(0x20 * 31 + 0x04)
// Least and most of EXTS0, EXTS1 and the control word.
#define SP_W_EXTS(i)		(2 + (i))
#define SP_EXTS_WORDS		6

#endif /* !SCSP_PROBES_H */
