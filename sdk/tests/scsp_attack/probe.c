/**
 *    Name:         probe.c
 *    Description:  The attack probe's 68000 program (cheviman/saturn-chevoz#220): a slot keyed on at each attack rate,
 *                  and $408's envelope bits read over and over from the key on, every change kept with the number of the
 *                  read it came at, until the envelope leaves the attack or reaches 0.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    $408's low bits are SGC (6-5, 0 while attacking) and the envelope's top 5 bits (4-0), as sound_ca's console run
 *    read them (cheviman/saturn-fullset#403: 0014 right after a key on, the envelope at 280H).
 */

#include <stdint.h>

#include "slot.h"
#include "scsp_attack.h"

void start(void) __attribute__((noreturn));

extern char __bss_start[];
extern char __bss_end[];

#define RESULT(w)		(*(volatile uint16_t *)(uintptr_t)(SA_RESULTS + 2 * (uint32_t)(w)))
#define SAMPLE			0x10000
#define SAMPLE_SAMPLES		4096
#define SLOT			2
#define TL			0x40
// The release ends long before this (RR 1FH), and AR 10H's attack long before the limit.
#define RELEASE_TICKS		8
#define ATTACK_TICKS		512

static inline int
tick(void)
{
	if (!(SCSP_REG(SCSP_SCIPD) & SCSP_INT_TIMER_A))
		return 0;
	SCSP_REG(SCSP_SCIRE) = SCSP_INT_TIMER_A;
	return 1;
}

static void
wait_ticks(uint32_t ticks)
{
	SCSP_REG(SCSP_SCIRE) = SCSP_INT_TIMER_A;
	while (ticks != 0)
		ticks -= tick();
}

/* The loop of every run, so that a read's time is one figure for them all. */
static uint32_t __attribute__((noinline))
watch(uint32_t run, uint32_t ticks, int stop_at_end)
{
	uint16_t last = 0xFFFF;
	uint16_t count = 0;
	uint16_t lost = 0;
	uint32_t reads = 0;

	SCSP_REG(SCSP_SCIRE) = SCSP_INT_TIMER_A;
	while (ticks != 0) {
		const uint16_t word = SCSP_REG(SCSP_MONITOR) & 0x7F;

		if (word != last) {
			last = word;
			if (count < SA_CHANGES_MAX) {
				RESULT(SA_WORD(run, SA_R_CHANGE + 2 * count)) = (reads > 0xFFFF) ? 0xFFFF : (uint16_t)reads;
				RESULT(SA_WORD(run, SA_R_CHANGE + 2 * count) + 1) = word;
				count++;
			} else {
				lost++;
			}
			if (stop_at_end && (((word & 0x60) != 0) || ((word & 0x1F) == 0)))
				break;
		}
		reads++;
		ticks -= tick();
	}
	RESULT(SA_WORD(run, SA_R_COUNT)) = count;
	RESULT(SA_WORD(run, SA_R_LOST)) = lost;

	return reads;
}

void
start(void)
{
	static const uint8_t rates[SA_RUNS] = { 0x10, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F };
	volatile uint16_t *const sample = (volatile uint16_t *)(uintptr_t)SAMPLE;

	for (char *p = __bss_start; p < __bss_end; p++)
		*p = 0;
	RESULT(SA_W_MAGIC) = SA_MAGIC;
	for (uint32_t i = 0; i < SAMPLE_SAMPLES; i++)
		sample[i] = (i & 64) ? 0x2000 : 0xE000;
	SCSP_REG(SCSP_TIMER_A) = 0;
	SCSP_SLOT_REG(SLOT, SCSP_SLOT_SA_LO) = SAMPLE & 0xFFFF;
	SCSP_SLOT_REG(SLOT, SCSP_SLOT_LSA) = 0;
	SCSP_SLOT_REG(SLOT, SCSP_SLOT_LEA) = SAMPLE_SAMPLES - 1;
	SCSP_SLOT_REG(SLOT, SCSP_SLOT_EG_RELEASE) = SCSP_EG_FASTEST;
	SCSP_SLOT_REG(SLOT, SCSP_SLOT_LEVEL) = TL;
	SCSP_SLOT_REG(SLOT, SCSP_SLOT_MOD) = 0;
	SCSP_SLOT_REG(SLOT, SCSP_SLOT_PITCH) = 0;
	SCSP_SLOT_REG(SLOT, SCSP_SLOT_LFO) = 0;
	SCSP_SLOT_REG(SLOT, SCSP_SLOT_DSP_SEND) = 0;
	SCSP_SLOT_REG(SLOT, SCSP_SLOT_DIRECT) = SCSP_DISDL_FULL << SCSP_DISDL_SHIFT;

	const uint16_t control = (SCSP_LPCTL_NORMAL << SCSP_LPCTL_SHIFT) | ((SAMPLE >> 16) & SCSP_SA_HI_MASK);

	SCSP_REG(SCSP_MONITOR) = SLOT << SCSP_MSLC_SHIFT;
	for (uint32_t run = 0; run < SA_RUNS; run++) {
		SCSP_SLOT_REG(SLOT, SCSP_SLOT_CONTROL) = control;
		SCSP_SLOT_REG(SLOT, SCSP_SLOT_CONTROL) = control | SCSP_KYONEX;
		wait_ticks(RELEASE_TICKS);
		SCSP_SLOT_REG(SLOT, SCSP_SLOT_EG_ATTACK) = rates[run];
		SCSP_SLOT_REG(SLOT, SCSP_SLOT_CONTROL) = control | SCSP_KYONB;
		SCSP_SLOT_REG(SLOT, SCSP_SLOT_CONTROL) = control | SCSP_KYONB | SCSP_KYONEX;
		watch(run, ATTACK_TICKS, 1);
	}
	/* A read's time, in the same loop: the slot holds at 0, so nothing is stored but the first read. */
	{
		const uint32_t reads = watch(SA_RUNS, SA_RATE_TICKS, 0);

		RESULT(SA_W_RATE) = (uint16_t)reads;
	}
	RESULT(SA_W_STATE) = SA_STATE_DONE;

	for (;;) {
	}
}
