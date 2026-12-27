/**
 *    Name:         probe.c
 *    Description:  The 68000 timing probe's 68000 program (cheviman/saturn-chevoz#219): how many times each kernel
 *                  runs in 64 ticks of timer A, first with no slot keyed on, then with all 32 playing (silent, TL FFH).
 *                  The kernels: nothing, register moves, sound RAM reads and writes, and SCSP register reads and writes.
 *                  //? The DSP runs no program in either phase.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include "slot.h"
#include "m68k_timing.h"

void start(void) __attribute__((noreturn));
void k_empty(volatile uint16_t *at);
void k_register(volatile uint16_t *at);
void k_read(volatile uint16_t *at);
void k_write(volatile uint16_t *at);

extern char __bss_start[];
extern char __bss_end[];

#define RESULT(w)		(*(volatile uint16_t *)(uintptr_t)(MT_RESULTS + 2 * (uint32_t)(w)))
// The sound RAM word read and written, and the slots' sample: past the program, below the results.
#define RAM_AT			((volatile uint16_t *)(uintptr_t)0x20000)
#define SAMPLE			0x10000
#define SAMPLE_SAMPLES		4096
// The register read and written: slot 31's LSA, which changes nothing that sounds.
#define REGISTER_AT		(&SCSP_SLOT_REG(31, SCSP_SLOT_LSA))

static inline int
tick(void)
{
	if (!(SCSP_REG(SCSP_SCIPD) & SCSP_INT_TIMER_A))
		return 0;
	SCSP_REG(SCSP_SCIRE) = SCSP_INT_TIMER_A;
	return 1;
}

static uint32_t __attribute__((noinline))
passes(void (*kernel)(volatile uint16_t *), volatile uint16_t *at)
{
	uint32_t count = 0;
	uint32_t ticks = 0;

	SCSP_REG(SCSP_SCIRE) = SCSP_INT_TIMER_A;
	while (!tick()) {
	}
	while (ticks < MT_TICKS) {
		kernel(at);
		count++;
		ticks += tick();
	}

	return count;
}

static void
slots_on(void)
{
	for (uint32_t n = 0; n < SCSP_SLOT_COUNT; n++) {
		SCSP_SLOT_REG(n, SCSP_SLOT_SA_LO) = SAMPLE & 0xFFFF;
		SCSP_SLOT_REG(n, SCSP_SLOT_LSA) = 0;
		SCSP_SLOT_REG(n, SCSP_SLOT_LEA) = SAMPLE_SAMPLES - 1;
		SCSP_SLOT_REG(n, SCSP_SLOT_EG_ATTACK) = SCSP_EG_FASTEST;
		SCSP_SLOT_REG(n, SCSP_SLOT_EG_RELEASE) = SCSP_EG_FASTEST;
		SCSP_SLOT_REG(n, SCSP_SLOT_LEVEL) = SCSP_TL_MASK;
		SCSP_SLOT_REG(n, SCSP_SLOT_MOD) = 0;
		SCSP_SLOT_REG(n, SCSP_SLOT_PITCH) = 0;
		SCSP_SLOT_REG(n, SCSP_SLOT_LFO) = 0;
		SCSP_SLOT_REG(n, SCSP_SLOT_DSP_SEND) = 0;
		SCSP_SLOT_REG(n, SCSP_SLOT_DIRECT) = 0;
		SCSP_SLOT_REG(n, SCSP_SLOT_CONTROL) = SCSP_KYONB | (SCSP_LPCTL_NORMAL << SCSP_LPCTL_SHIFT) |
		    ((SAMPLE >> 16) & SCSP_SA_HI_MASK);
	}
	SCSP_SLOT_REG(0, SCSP_SLOT_CONTROL) |= SCSP_KYONEX;
}

void
start(void)
{
	static void (*const kernels[MT_KERNELS])(volatile uint16_t *) = { k_empty, k_register, k_read, k_write, k_read,
		k_write };

	for (char *p = __bss_start; p < __bss_end; p++)
		*p = 0;
	RESULT(MT_W_MAGIC) = MT_MAGIC;
	SCSP_REG(SCSP_TIMER_A) = 0;

	for (uint32_t phase = 0; phase < MT_PHASES; phase++) {
		if (phase != 0)
			slots_on();
		for (uint32_t k = 0; k < MT_KERNELS; k++) {
			const uint32_t count = passes(kernels[k], (k < 4) ? RAM_AT : REGISTER_AT);

			RESULT(MT_W_PASSES(phase, k)) = (uint16_t)(count >> 16);
			RESULT(MT_W_PASSES(phase, k) + 1) = (uint16_t)count;
		}
	}
	RESULT(MT_W_STATE) = MT_STATE_DONE;

	for (;;) {
	}
}
