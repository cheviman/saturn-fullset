/**
 *    Name:         probe.c
 *    Description:  The CA probe's 68000 program (#403): plays a slot until its CA is 2, keys it off and on again, and
 *                  reads CA over and over right after the key on, beside a slot that never played, keeping every
 *                  change and the read it came at (sound_ca.h). The SH-2's program (main.c) shows them.
 *    Version:      0.2.0
 *    Created:      05-12-2026
 *    Modified:     23-12-2026 (0.2.0: CA after a write to MSLC, #990)
 *    Author:       Sebastian Toyos
 *
 *    Why on the 68000: the sound driver reads CA from the 68000 right after a key on (driver.c's feed_service() and
 *    stream_service()), so a stale CA is a question of what the 68000 reads there and then. Its loop reads the word at
 *    $408 every few microseconds, many times a sample; an SH-2 read crosses the B-bus and would see less.
 *
 *    ST-077-R2: KYONEX keys every slot on or off by its KYONB (p. 35, Figure 4.8); MSLC picks the slot CA reads, and CA
 *    gives how far from SA the slot's output is, in units of 4096 samples (p. 88-89). Neither page says when, after
 *    KYONEX, CA gives the new play's. The register's bit positions are slot.h's.
 *
 *    SCA_MODEL_STALE, for sound_ca.py's control only: after a key on, the first SCA_MODEL_STALE reads give the CA of the
 *    last read before it, as driver.c's SOUND_DRIVER_MODEL_CA_STALE does, so the check is seen to find a stale CA on an
 *    emulator whose key on puts CA at 0 at once.
 */

#include <stdbool.h>
#include <stdint.h>

#include "slot.h"
#include "sound_ca.h"

void start(void) __attribute__((noreturn));

/* The link script's: .bss, cleared by start(). */
extern char __bss_start[];
extern char __bss_end[];

#define RAM16(a)		(*(volatile uint16_t *)(uintptr_t)(a))
#define RESULT(w)		RAM16(SCA_RESULTS + 2 * (uint32_t)(w))
#define CASE(c, w)		RESULT(SCA_W_CASES + (uint32_t)(c) * SCA_CASE_WORDS + (w))

/* The play: the sample at its own rate (OCT 0, FNS 0: one sample of it a sample of output, ST-077-R2 p. 73), TL 0x30,
 * 18 dB down (p. 72, Table 4.18: bits 5 and 4), heard but not loud, in the centre at 0 dB (DISDL 7, DIPAN 0, p. 86).
 * The fastest attack and release, no decay (slot.h). */
#define PLAY_TL			0x30
#define PLAY_PITCH		0
/* The sample: a triangle of TRIANGLE_PERIOD samples from -TRIANGLE_PEAK to TRIANGLE_PEAK, TRIANGLE_STEP a sample. */
#define TRIANGLE_PERIOD		128
#define TRIANGLE_PEAK		0x2000
#define TRIANGLE_STEP		(4 * TRIANGLE_PEAK / TRIANGLE_PERIOD)

#if defined(SCA_MODEL_STALE)
static uint16_t model_last;
static uint16_t model_old;
static uint16_t model_stale;
#endif

static uint16_t shadow[SCSP_SLOT_COUNT];

/* Timer A's request since the last look, cleared once seen (ST-077-R2 p. 96-97). */
static inline bool
tick(void)
{
	if (!(SCSP_REG(SCSP_SCIPD) & SCSP_INT_TIMER_A))
		return false;
	SCSP_REG(SCSP_SCIRE) = SCSP_INT_TIMER_A;
	return true;
}

/* The word at $408 with slot picked by MSLC, as driver.c's ca_read() reads it. */
static inline uint16_t
monitor_read(uint16_t slot)
{
	SCSP_REG(SCSP_MONITOR) = slot << SCSP_MSLC_SHIFT;
	uint16_t word = SCSP_REG(SCSP_MONITOR);
#if defined(SCA_MODEL_STALE)
	const uint16_t ca = (word >> SCSP_CA_SHIFT) & SCSP_CA_MASK;
	if (model_stale != 0) {
		model_stale--;
		word = (word & ~(SCSP_CA_MASK << SCSP_CA_SHIFT)) | (model_old << SCSP_CA_SHIFT);
	} else {
		model_last = ca;
	}
#endif
	return word;
}

static inline uint16_t
ca_of(uint16_t word)
{
	return (word >> SCSP_CA_SHIFT) & SCSP_CA_MASK;
}

/* The slot's registers for the play, all but KYONEX (ST-077-R2 p. 35-41, 72-73, 86). */
static void
slot_set(uint16_t slot)
{
	SCSP_SLOT_REG(slot, SCSP_SLOT_SA_LO) = SCA_SAMPLE & 0xFFFF;
	SCSP_SLOT_REG(slot, SCSP_SLOT_LSA) = 0;
	SCSP_SLOT_REG(slot, SCSP_SLOT_LEA) = SCA_SAMPLE_SAMPLES - 1;
	SCSP_SLOT_REG(slot, SCSP_SLOT_EG_ATTACK) = SCSP_EG_FASTEST;
	SCSP_SLOT_REG(slot, SCSP_SLOT_EG_RELEASE) = SCSP_EG_FASTEST;
	SCSP_SLOT_REG(slot, SCSP_SLOT_LEVEL) = PLAY_TL;
	SCSP_SLOT_REG(slot, SCSP_SLOT_MOD) = 0;
	SCSP_SLOT_REG(slot, SCSP_SLOT_PITCH) = PLAY_PITCH;
	SCSP_SLOT_REG(slot, SCSP_SLOT_LFO) = 0;
	SCSP_SLOT_REG(slot, SCSP_SLOT_DSP_SEND) = 0;
	SCSP_SLOT_REG(slot, SCSP_SLOT_DIRECT) = SCSP_DISDL_FULL << SCSP_DISDL_SHIFT;
	shadow[slot] = (SCSP_LPCTL_NORMAL << SCSP_LPCTL_SHIFT) | ((SCA_SAMPLE >> 16) & SCSP_SA_HI_MASK);
	SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = shadow[slot];
}

/* KYONB as asked, then KYONEX (p. 35): the key on or off of every slot by its KYONB, this one's included. */
static void
key(uint16_t slot, bool on)
{
	if (on)
		shadow[slot] |= SCSP_KYONB;
	else
		shadow[slot] &= ~SCSP_KYONB;
	SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = shadow[slot];
#if defined(SCA_MODEL_STALE)
	if (on) {
		model_old = model_last;
		model_stale = SCA_MODEL_STALE;
	}
#endif
	SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = shadow[slot] | SCSP_KYONEX;
}

/* Read until CA is ca, and give the last read's CA. */
static uint16_t
play_to(uint16_t slot, uint16_t ca)
{
	uint16_t now;

	do {
		now = ca_of(monitor_read(slot));
	} while (now != ca);
	return now;
}

static void
ticks_wait(uint16_t ticks)
{
	tick();
	while (ticks != 0) {
		if (tick())
			ticks--;
	}
}

/* Right after the key on: read the slot's word for SCA_READ_TICKS ticks, keeping the first read and every change of
 * CA (sound_ca.h). Nothing but the read, the compare and the look at the timer in the loop, so the reads are as close
 * together as the 68000 makes them; a change costs its few writes. */
static void
reads(uint16_t c, uint16_t slot)
{
	uint32_t n = 0;
	uint16_t ticks = 0;
	uint16_t last = 0xFFFF;
	uint16_t changes = 0;
	uint16_t lost = 0;

	while (ticks < SCA_READ_TICKS) {
		const uint16_t word = monitor_read(slot);
		const uint16_t ca = ca_of(word);

		if (ca != last) {
			if (n == 0)
				CASE(c, SCA_C_FIRST) = word;
			if (changes < SCA_CHANGES_MAX) {
				const uint16_t at = SCA_C_CHANGE + changes * SCA_CHANGE_WORDS;
				CASE(c, at) = ca;
				CASE(c, at + 1) = (uint16_t)(n >> 16);
				CASE(c, at + 2) = (uint16_t)n;
				CASE(c, at + 3) = ticks;
				changes++;
			} else {
				lost++;
			}
			last = ca;
		}
		n++;
		if (tick()) {
			if (ticks == 0) {
				CASE(c, SCA_C_TICK_READ) = (uint16_t)(n >> 16);
				CASE(c, SCA_C_TICK_READ + 1) = (uint16_t)n;
			}
			ticks++;
		}
	}
	CASE(c, SCA_C_READS) = (uint16_t)(n >> 16);
	CASE(c, SCA_C_READS + 1) = (uint16_t)n;
	CASE(c, SCA_C_CHANGES) = changes;
	CASE(c, SCA_C_LOST) = lost;
}

static uint16_t mslc_words[SCA_MSLC_READS];

/* $408 read SCA_MSLC_READS times in a row, right after MSLC is written with slot. */
static __attribute__((noinline)) void
mslc_reads(uint16_t slot)
{
	volatile uint16_t * const monitor = &SCSP_REG(SCSP_MONITOR);
	uint16_t *d = mslc_words;
	const uint16_t word = slot << SCSP_MSLC_SHIFT;

	*monitor = word;
	for (uint16_t i = SCA_MSLC_READS; i != 0; i--)
		*d++ = *monitor;
}

/* CA after MSLC changes from one playing slot to another (sound_ca.h, #990). */
static void
mslc_cases(void)
{
	uint16_t min = SCA_MSLC_READS;
	uint16_t max = 0;
	uint16_t sum = 0;
	uint16_t never = 0;
	uint16_t back = 0;
	uint16_t passes = 0;

	slot_set(SCA_SLOT_FROM);
	slot_set(SCA_SLOT_TO);
	key(SCA_SLOT_FROM, true);
	(void)play_to(SCA_SLOT_FROM, SCA_CA_PLAYED);
	key(SCA_SLOT_TO, true);

	for (uint16_t trial = 0; trial < SCA_MSLC_TRIALS; trial++) {
		const bool forth = (trial & 1) == 0;
		const uint16_t want = forth ? 0 : SCA_CA_PLAYED;
		uint16_t first = SCA_MSLC_READS;
		bool went_back = false;

		SCSP_REG(SCSP_MONITOR) = (forth ? SCA_SLOT_FROM : SCA_SLOT_TO) << SCSP_MSLC_SHIFT;
		/* The first request may come at once: two whole samples after it. */
		for (uint16_t samples = 0; samples < 3; samples++) {
			SCSP_REG(SCSP_SCIRE) = SCSP_INT_SAMPLE;
			while (!(SCSP_REG(SCSP_SCIPD) & SCSP_INT_SAMPLE)) {
			}
		}
		mslc_reads(forth ? SCA_SLOT_TO : SCA_SLOT_FROM);
#if defined(SCA_MODEL_STALE)
		for (uint16_t i = 0; i < SCA_MODEL_STALE; i++)
			mslc_words[i] = (forth ? SCA_CA_PLAYED : 0) << SCSP_CA_SHIFT;
#endif
		for (uint16_t i = 0; i < SCA_MSLC_READS; i++) {
			if (ca_of(mslc_words[i]) == want) {
				if (first == SCA_MSLC_READS)
					first = i;
			} else if (first != SCA_MSLC_READS) {
				went_back = true;
			}
		}
		if (first < min)
			min = first;
		if (first > max)
			max = first;
		sum += first;
		if (first == SCA_MSLC_READS)
			never++;
		if (went_back)
			back++;
	}
	key(SCA_SLOT_FROM, false);
	key(SCA_SLOT_TO, false);

	ticks_wait(1);
	for (uint16_t ticks = 0; ticks < SCA_M_TICKS; passes++) {
		mslc_reads(SCA_SLOT_TO);
		if (tick())
			ticks++;
	}

	RESULT(SCA_W_MSLC + SCA_M_MIN) = min;
	RESULT(SCA_W_MSLC + SCA_M_MAX) = max;
	RESULT(SCA_W_MSLC + SCA_M_SUM) = sum;
	RESULT(SCA_W_MSLC + SCA_M_NEVER) = never;
	RESULT(SCA_W_MSLC + SCA_M_PASSES) = passes;
	RESULT(SCA_W_MSLC + SCA_M_BACK) = back;
}

/* The 68000 comes here from its reset vector (vectors.sx). */
void
start(void)
{
	for (char *p = __bss_start; p < __bss_end; p++)
		*p = 0;
	for (uint16_t w = 0; w < SCA_RESULTS_WORDS; w++)
		RESULT(w) = 0;
	RESULT(SCA_W_MAGIC) = SCA_MAGIC;
	RESULT(SCA_W_STATE) = SCA_STATE_RUNNING;
#if defined(SCA_MODEL_STALE)
	RESULT(SCA_W_MODEL) = SCA_MODEL_STALE;
#endif

	/* Every slot keyed off and cut from the outputs, as the driver starts (driver.c). */
	for (uint16_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = 0;
		SCSP_SLOT_REG(slot, SCSP_SLOT_DIRECT) = 0;
		SCSP_SLOT_REG(slot, SCSP_SLOT_DSP_SEND) = 0;
	}
	SCSP_SLOT_REG(0, SCSP_SLOT_CONTROL) = SCSP_KYONEX;

	/* The sample. */
	for (uint16_t i = 0; i < SCA_SAMPLE_SAMPLES; i++) {
		const uint16_t p = i % TRIANGLE_PERIOD;
		const int32_t up = (int32_t)p * TRIANGLE_STEP;
		const int32_t v = (p < TRIANGLE_PERIOD / 2) ? up - TRIANGLE_PEAK : 3 * TRIANGLE_PEAK - up;
		RAM16(SCA_SAMPLE + 2 * (uint32_t)i) = (uint16_t)(int16_t)v;
	}

	/* Timer A from 0, a request every 256 samples (slot.h), the old request cleared. */
	SCSP_REG(SCSP_TIMER_A) = 0 << SCSP_TACTL_SHIFT;
	SCSP_REG(SCSP_SCIRE) = SCSP_INT_TIMER_A;

	/* The control: slot 31, never played, keyed on. */
	slot_set(SCA_SLOT_CONTROL);
	CASE(SCA_CASE_CONTROL, SCA_C_SLOT) = SCA_SLOT_CONTROL;
	CASE(SCA_CASE_CONTROL, SCA_C_CA_BEFORE) = ca_of(monitor_read(SCA_SLOT_CONTROL));
	CASE(SCA_CASE_CONTROL, SCA_C_CA_KEY_ON) = CASE(SCA_CASE_CONTROL, SCA_C_CA_BEFORE);
	ticks_wait(1);
	key(SCA_SLOT_CONTROL, true);
	reads(SCA_CASE_CONTROL, SCA_SLOT_CONTROL);
	key(SCA_SLOT_CONTROL, false);

	/* A play stopped, its release over, and played again. */
	slot_set(SCA_SLOT_RELEASED);
	CASE(SCA_CASE_RELEASED, SCA_C_SLOT) = SCA_SLOT_RELEASED;
	key(SCA_SLOT_RELEASED, true);
	CASE(SCA_CASE_RELEASED, SCA_C_CA_BEFORE) = play_to(SCA_SLOT_RELEASED, SCA_CA_PLAYED);
	key(SCA_SLOT_RELEASED, false);
	ticks_wait(SCA_RELEASE_TICKS);
	CASE(SCA_CASE_RELEASED, SCA_C_CA_KEY_ON) = ca_of(monitor_read(SCA_SLOT_RELEASED));
	ticks_wait(1);
	key(SCA_SLOT_RELEASED, true);
	reads(SCA_CASE_RELEASED, SCA_SLOT_RELEASED);
	key(SCA_SLOT_RELEASED, false);

	/* A play replaced while it sounds: key off, the registers, key on, as slot_prepare() and slot_key_on() do. */
	slot_set(SCA_SLOT_AT_ONCE);
	CASE(SCA_CASE_AT_ONCE, SCA_C_SLOT) = SCA_SLOT_AT_ONCE;
	key(SCA_SLOT_AT_ONCE, true);
	CASE(SCA_CASE_AT_ONCE, SCA_C_CA_BEFORE) = play_to(SCA_SLOT_AT_ONCE, SCA_CA_PLAYED);
	CASE(SCA_CASE_AT_ONCE, SCA_C_CA_KEY_ON) = CASE(SCA_CASE_AT_ONCE, SCA_C_CA_BEFORE);
	key(SCA_SLOT_AT_ONCE, false);
	slot_set(SCA_SLOT_AT_ONCE);
	/* Timer A's request from play_to()'s blocks is still pending: reads() would count it as a tick at its first read,
	 * one tick too many (the native's run, 05-12-2026: CA to 1 at tick 17). Cleared here and not waited for, so the
	 * key on stays where the driver's is, right after the registers. */
	(void)tick();
	key(SCA_SLOT_AT_ONCE, true);
	reads(SCA_CASE_AT_ONCE, SCA_SLOT_AT_ONCE);
	key(SCA_SLOT_AT_ONCE, false);

	mslc_cases();

	RESULT(SCA_W_STATE) = SCA_STATE_DONE;
	for (;;) {
	}
}
