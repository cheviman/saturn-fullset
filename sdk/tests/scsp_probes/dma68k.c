/**
 *    Name:         dma68k.c
 *    Description:  The sound probes' 68000 program for the SCSP's internal DMA (cheviman/saturn-chevoz#230): what a
 *                  transfer costs the 68000 that runs beside it, how long DEXE stays set, and from which sample after
 *                  the start the 68000 is slowed. Then the 68000 timing disc's kernels (#219) with no slot and with
 *                  32 slots and a DSP program on sound RAM, the case that disc doesn't have.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    ST-077-R2 p. 101-103: $412 DMEA[15:1]; $414 DMEA[19:16] in bits 15-12 and DRGA[11:1]; $416 DGATE, DDIR, DEXE (bit
 *    12, set to start, read 1 while it runs) and DTLG[11:1].
 *    //? The 68000 starts the transfers. Whether the SH-2's start costs the 68000 the same isn't measured here.
 */

// The harness, as that disc builds it: its kernels, its passes() loop, its slots. Its start() isn't this program's.
#define start mt_start
#include "../m68k_timing/probe.c"
#undef start

#include "scsp_probes.h"

void start(void) __attribute__((noreturn));

#undef RESULT
#define RESULT(w)		(*(volatile uint16_t *)(uintptr_t)(SP_RESULTS + 2 * (uint32_t)(w)))
#define DMA_MEA			0x412
#define DMA_RGA			0x414
#define DMA_CTRL		0x416
#define DMA_DDIR		0x2000
#define DMA_DEXE		0x1000
// Sound RAM: zeros the transfers into the registers come from, and where the registers' words go. Above the program,
// below the results.
#define DMA_SOURCE		0x50000UL
#define DMA_TARGET		0x58000UL
#define DMA_REGISTERS		0x700
#define DSP_MPRO		0x800
#define DSP_MADRS		0x780

struct dma_case {
	uint16_t words;
	uint16_t dir;
	// The loop passes of the block run beside the transfer: longer than the transfer takes.
	uint16_t block;
};

static const struct dma_case _cases[SP_DMA_CASES] = {
	{ 16, DMA_DDIR, 100 }, { 128, DMA_DDIR, 100 }, { 512, DMA_DDIR, 400 }, { 2047, DMA_DDIR, 1600 },
	{ 16, 0, 100 }, { 128, 0, 100 }, { 512, 0, 400 }, { 640, 0, 600 }
};

static void
put32(uint32_t w, uint32_t value)
{
	RESULT(w) = (uint16_t)(value >> 16);
	RESULT(w + 1) = (uint16_t)value;
}

// The transfer's address and length, and the control word that starts it (DEXE out: the control).
static uint16_t
dma_set(const struct dma_case *c)
{
	const uint32_t at = (c->dir != 0) ? DMA_TARGET : DMA_SOURCE;

	SCSP_REG(DMA_MEA) = (uint16_t)at;
	SCSP_REG(DMA_RGA) = (uint16_t)(((at >> 16) << 12) | DMA_REGISTERS);

	return (uint16_t)(c->dir | (c->words << 1));
}

static inline void
block_run(uint16_t passes)
{
	__asm__ volatile("1: dbra %0,1b" : "+d"(passes) : : "cc");
}

static void
dexe_wait(void)
{
	while (SCSP_REG(DMA_CTRL) & DMA_DEXE) {
	}
}

static void __attribute__((noinline))
rounds(const struct dma_case *c, uint16_t control, uint32_t at, uint16_t *stuck)
{
	uint32_t count = 0;
	uint32_t ticks = 0;

	SCSP_REG(SCSP_SCIRE) = SCSP_INT_TIMER_A;
	while (!tick()) {
	}
	while (ticks < SP_DMA_TICKS) {
		SCSP_REG(DMA_CTRL) = control;
		block_run(c->block);
		if (SCSP_REG(DMA_CTRL) & DMA_DEXE) {
			(*stuck)++;
			dexe_wait();
		}
		count++;
		ticks += tick();
	}
	put32(at, count);
}

static inline void
sample_wait(void)
{
	SCSP_REG(SCSP_SCIRE) = SCSP_INT_SAMPLE;
	while (!(SCSP_REG(SCSP_SCIPD) & SCSP_INT_SAMPLE)) {
	}
}

static uint16_t __attribute__((noinline))
polls(uint16_t control)
{
	uint16_t sum = 0;

	for (uint16_t trial = 0; trial < SP_DMA_TRIALS; trial++) {
		sample_wait();
		SCSP_REG(DMA_CTRL) = control;
		while (SCSP_REG(DMA_CTRL) & DMA_DEXE)
			sum++;
	}

	return sum;
}

static void __attribute__((noinline))
onset(uint16_t control, uint32_t *passes)
{
	for (uint16_t trial = 0; trial < SP_ONSET_TRIALS; trial++) {
		sample_wait();
		SCSP_REG(SCSP_SCIRE) = SCSP_INT_SAMPLE;
		SCSP_REG(DMA_CTRL) = control;
		for (uint16_t s = 0; s < 3; s++) {
			while (!(SCSP_REG(SCSP_SCIPD) & SCSP_INT_SAMPLE))
				passes[s]++;
			SCSP_REG(SCSP_SCIRE) = SCSP_INT_SAMPLE;
		}
		dexe_wait();
		sample_wait();
	}
}

// Every odd step reads sound RAM at MADRS 31 (TABLE: that address, not the ring's): 64 reads a sample, nothing
// written (ST-077-R2 p. 32-33, 107: MRD is bit 29 of a step, TABLE bit 31, MASA bits 2-6).
static void
dsp_busy(void)
{
	SCSP_REG(DSP_MADRS + 2 * 31) = 0x8000;
	for (uint16_t step = 1; step < 128; step += 2) {
		SCSP_REG(DSP_MPRO + 8 * step + 4) = 0xA000;
		SCSP_REG(DSP_MPRO + 8 * step + 6) = 31 << 2;
	}
}

void
start(void)
{
	static void (*const kernels[MT_KERNELS])(volatile uint16_t *) = { k_empty, k_register, k_read, k_write, k_read,
		k_write };
	volatile uint16_t * const source = (volatile uint16_t *)DMA_SOURCE;

	for (char *p = __bss_start; p < __bss_end; p++)
		*p = 0;
	for (uint16_t i = 0; i < (0xC00 - DMA_REGISTERS) / 2; i++)
		source[i] = 0;
	RESULT(SP_W_MAGIC) = SP_DMA_MAGIC;
	SCSP_REG(SCSP_TIMER_A) = 0;

	for (uint16_t i = 0; i < SP_DMA_CASES; i++) {
		const struct dma_case *c = &_cases[i];
		const uint16_t control = dma_set(c);
		uint16_t stuck = 0;

		rounds(c, control | DMA_DEXE, SP_W_CASE(i, SP_C_ROUNDS_DMA), &stuck);
		rounds(c, control, SP_W_CASE(i, SP_C_ROUNDS_NONE), &stuck);
		RESULT(SP_W_CASE(i, SP_C_STUCK)) = stuck;
		RESULT(SP_W_CASE(i, SP_C_POLLS)) = polls(control | DMA_DEXE);
	}

	// The longest transfer, DDIR 1's, and the same writes without its start.
	const uint16_t longest = dma_set(&_cases[SP_DMA_LENGTHS - 1]);

	for (uint16_t dma = 0; dma < 2; dma++) {
		uint32_t passes[3] = { 0, 0, 0 };

		onset(longest | (dma ? DMA_DEXE : 0), passes);
		for (uint16_t s = 0; s < 3; s++)
			put32(SP_W_ONSET(dma, s), passes[s]);
	}

	for (uint16_t phase = 0; phase < MT_PHASES; phase++) {
		if (phase != 0) {
			slots_on();
			dsp_busy();
		}
		for (uint16_t k = 0; k < MT_KERNELS; k++)
			put32(SP_W_KERNEL(phase, k), passes(kernels[k], (k < 4) ? RAM_AT : REGISTER_AT));
	}
	RESULT(SP_W_STATE) = SP_STATE_DONE;

	for (;;) {
	}
}
