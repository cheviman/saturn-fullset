/**
 *    Name:         scsp_cdda_meter.c
 *    Description:  The level of the CD's sound, whole and in three bands, measured by a program of ours in the SCSP's
 *                  DSP (scsp.h, scsp_cdda_meter_start(), #1005)
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The CD's samples reach the SCSP by its external input and never pass by memory, so neither CPU can measure them:
 *    the DSP can, which has them as EXTS at every sample (ST-077-R2 p. 15 and 107). Its program uses no sound RAM.
 *
 *    What a step holds isn't in ST-077-R2, which gives the program as 128 words of 64 bits and no fields. The fields
 *    here are the native emulator's (chevoz, scsp.cpp, _decodeDsp and _executeDsp), Mednafen's before it, which play
 *    the BIOS's program and the games'. //? Not run on the console yet: sdk/tests/cdda_meter is its disc.
 *
 *    In a step: SUM = X * Y + B, in 26 bits, X being an input or a word of TEMP, Y a coefficient or the input latched
 *    before, B the last SUM, a word of TEMP or nothing. And the SUM of the step before, held to 24 bits, can go to TEMP
 *    or to EFREG, whose 16 high bits the CPU reads. TEMP's 128 words go round one place a sample: what a sample wrote at
 *    n is at n + 1 in the next.
 *
 *    One channel, x its sample (38 steps; both, 76 of 128):
 *
 *      lp(K, v)   the low-pass of one pole: y = (1 - K) y + K v
 *      whole      x
 *      low        lp(K1, lp(K1, x))
 *      high       h = x - lp(K2, x), h - lp(K2, h)
 *      mid        d = lp(K2, lp(K2, x)), h = d - lp(K1, d), h - lp(K1, h)
 *
 *    and of each, the mean of max(s, 0) by lp(KD): half the mean of |s| for a sound, whose mean is 0. max(s, 0) comes
 *    from the 24 bits' limit: s - 1 held at -1, plus 1. The 1 isn't a constant the DSP has: ONE = 2 (ONE + x * x) held at
 *    the limit, 0 until the first sample that isn't 0 (whose level is 0 too), and at the limit 24 samples later.
 */

#include <stddef.h>
#include <stdint.h>

#include <scsp.h>
#include <scu/map.h>

/* The DSP's registers (ST-077-R2 p. 32-33): COEF, 64 words with the 13 bits at the top; MPRO, 128 steps of 4 words, the
 * highest first; EFREG, 16 words. */
#define DSP_COEF		0x700
#define DSP_COEF_SHIFT		3
#define DSP_MPRO		0x800
#define DSP_STEPS		128
#define DSP_STEP_WORDS		4
#define DSP_EFREG		0xEC0

/* A step's fields. The first word: TRA, the word of TEMP read, and TWT with TWA, the one written. */
#define READ(address)		((address) << 8)
#define WRITE(address)		(0x0080 | (address))
/* The second: XSEL (the input for X, not TEMP), YSEL (01 the coefficient, 10 the latched input), IRA (30H and 31H, the
 * external input's two channels). */
#define X_TEMP			0x0000
#define X_INPUT(channel)	(0x8000 | EXTS(channel))
#define EXTS(channel)		((0x30 | (channel)) << 6)
#define Y_COEF			0x2000
#define Y_LATCHED		0x4000
/* The third: EWT with EWA (the SUM to EFREG), SHFT0 (the SUM doubled on its way out), YRL (the input latched), ZERO (no
 * B) and BSEL (B is the last SUM; without either, TEMP's word). */
#define OUT(number)		(0x1000 | ((number) << 8))
#define TWICE			0x0010
#define LATCH			0x0008
#define B_NONE			0x0002
#define B_SUM			0x0001
#define B_TEMP			0x0000
/* The fourth: CRA, the coefficient. */
#define STEP(temp, x_and_y, sum, coefficient) \
	{ (temp), (x_and_y), (sum), (coefficient) << 9 }

/* The coefficients, 4096 for 1. K1 and K2 are 1 - exp(-2 pi f / 44100) for 300 and 3000 Hz. KD's is 2^-11, 46 ms: the
 * mean of a 100 Hz sound moves by 5% within its period, and a smaller one would lose more of a low level (below). */
enum {
	C_NONE,		/* 0: the step that clears */
	C_MINUS_ONE,
	C_K1,
	C_1_K1,
	C_K2,
	C_1_K2,
	C_KD,
	C_1_KD,
	C_COUNT
};

#define DSP_ONE			4096
#define K1			171
#define K2			1425
#define KD			2

static const int16_t _coefficients[C_COUNT] = {
	[C_NONE] = 0, [C_MINUS_ONE] = -DSP_ONE, [C_K1] = K1, [C_1_K1] = DSP_ONE - K1, [C_K2] = K2,
	[C_1_K2] = DSP_ONE - K2, [C_KD] = KD, [C_1_KD] = DSP_ONE - KD
};

/* A channel's words of TEMP, each with the place it has in the sample after. */
enum {
	T_ONE,		/* ONE */
	T_BELOW,	/* max(s - 1, -1) */
	T_H,		/* a high-pass's first half */
	T_L1, T_L2,	/* the low band's poles */
	T_G1, T_G2,	/* the high band's; G1 is the mid band's first too */
	T_D2, T_E1, T_E2,	/* the mid band's */
	T_MEAN,		/* the four means */
	T_COUNT = T_MEAN + 4
};

#define TEMP(channel, v)	(2 * (((channel) * T_COUNT) + (v)))
#define NOW(channel, v)		READ(TEMP(channel, v))
#define LAST(channel, v)	READ(TEMP(channel, v) + 1)
#define KEEP(channel, v)	WRITE(TEMP(channel, v))

_Static_assert(TEMP(1, T_COUNT) <= DSP_STEPS, "TEMP has 128 words");

/* The mean of max(SUM, 0), number n of the channel: the step before leaves s in SUM, which keep may store, and the one
 * after stores the mean. */
#define KEEP_NONE		0
#define MEAN_STEPS(ch, n, keep) \
	STEP(NOW(ch, T_ONE) | (keep), X_TEMP | Y_COEF, B_SUM, C_MINUS_ONE), \
	STEP(LAST(ch, T_MEAN + (n)) | KEEP(ch, T_BELOW), X_TEMP | Y_COEF, B_NONE, C_1_KD), \
	STEP(NOW(ch, T_BELOW), X_TEMP | Y_COEF, B_SUM, C_KD), \
	STEP(NOW(ch, T_ONE), X_TEMP | Y_COEF, B_SUM, C_KD)
#define MEAN_KEEP(ch, n)	KEEP(ch, T_MEAN + (n))
#define MEAN_OUT(ch, n)		OUT(((ch) * METER_BANDS) + (n))

/* EFREG's order in a channel. */
enum {
	METER_WHOLE,
	METER_LOW,
	METER_MID,
	METER_HIGH,
	METER_BANDS
};

#define CHANNEL_STEPS(ch) \
	/* ONE = 2 (ONE + x * x) */ \
	STEP(0, X_INPUT(ch), LATCH | B_NONE, C_NONE), \
	STEP(LAST(ch, T_ONE), X_INPUT(ch) | Y_LATCHED, B_TEMP, C_NONE), \
	/* whole: -x, whose |s| is x's */ \
	STEP(KEEP(ch, T_ONE), X_INPUT(ch) | Y_COEF, TWICE | B_NONE, C_MINUS_ONE), \
	MEAN_STEPS(ch, METER_WHOLE, KEEP_NONE), \
	/* low */ \
	STEP(LAST(ch, T_L1) | MEAN_KEEP(ch, METER_WHOLE), X_TEMP | Y_COEF, B_NONE | MEAN_OUT(ch, METER_WHOLE), C_1_K1), \
	STEP(0, X_INPUT(ch) | Y_COEF, B_SUM, C_K1), \
	STEP(LAST(ch, T_L2) | KEEP(ch, T_L1), X_TEMP | Y_COEF, B_NONE, C_1_K1), \
	STEP(NOW(ch, T_L1), X_TEMP | Y_COEF, B_SUM, C_K1), \
	MEAN_STEPS(ch, METER_LOW, KEEP(ch, T_L2)), \
	/* high: h = lp(K2, x) - x, then lp(K2, h) - h */ \
	STEP(LAST(ch, T_G1) | MEAN_KEEP(ch, METER_LOW), X_TEMP | Y_COEF, B_NONE | MEAN_OUT(ch, METER_LOW), C_1_K2), \
	STEP(0, X_INPUT(ch) | Y_COEF, B_SUM, C_K2), \
	STEP(KEEP(ch, T_G1), X_INPUT(ch) | Y_COEF, B_SUM, C_MINUS_ONE), \
	STEP(LAST(ch, T_G2) | KEEP(ch, T_H), X_TEMP | Y_COEF, B_NONE, C_1_K2), \
	STEP(NOW(ch, T_H), X_TEMP | Y_COEF, B_SUM, C_K2), \
	STEP(NOW(ch, T_H) | KEEP(ch, T_G2), X_TEMP | Y_COEF, B_SUM, C_MINUS_ONE), \
	MEAN_STEPS(ch, METER_HIGH, KEEP_NONE), \
	/* mid: d = lp(K2, G1), then the high-pass twice with K1 */ \
	STEP(LAST(ch, T_D2) | MEAN_KEEP(ch, METER_HIGH), X_TEMP | Y_COEF, B_NONE | MEAN_OUT(ch, METER_HIGH), C_1_K2), \
	STEP(NOW(ch, T_G1), X_TEMP | Y_COEF, B_SUM, C_K2), \
	STEP(LAST(ch, T_E1) | KEEP(ch, T_D2), X_TEMP | Y_COEF, B_NONE, C_1_K1), \
	STEP(NOW(ch, T_D2), X_TEMP | Y_COEF, B_SUM, C_K1), \
	STEP(NOW(ch, T_D2) | KEEP(ch, T_E1), X_TEMP | Y_COEF, B_SUM, C_MINUS_ONE), \
	STEP(LAST(ch, T_E2) | KEEP(ch, T_H), X_TEMP | Y_COEF, B_NONE, C_1_K1), \
	STEP(NOW(ch, T_H), X_TEMP | Y_COEF, B_SUM, C_K1), \
	STEP(NOW(ch, T_H) | KEEP(ch, T_E2), X_TEMP | Y_COEF, B_SUM, C_MINUS_ONE), \
	MEAN_STEPS(ch, METER_MID, KEEP_NONE), \
	STEP(MEAN_KEEP(ch, METER_MID), 0, B_NONE | MEAN_OUT(ch, METER_MID), C_NONE)

static const uint16_t _program[][DSP_STEP_WORDS] = {
	CHANNEL_STEPS(0),
	CHANNEL_STEPS(1)
};

#define PROGRAM_STEPS		(sizeof(_program) / sizeof(_program[0]))

_Static_assert(PROGRAM_STEPS <= DSP_STEPS, "the DSP has 128 steps");

#define METER_CHANNELS		2

/* The program that clears TEMP ends each pass writing 0 to this EFREG, where the CPU left the mark. It passes once a
 * sample, 22.7 us, and the native takes a new program at its next block of samples, up to a field: the reads that give up
 * on it are more than a field's. */
#define CLEAR_EFREG		15
#define CLEAR_MARK		0x5A5A
#define CLEAR_PASSES		2
#define CLEAR_READS		0x10000

static volatile uint16_t *
_reg(uint32_t offset)
{
	return (volatile uint16_t *)SCSP(offset);
}

/* TEMP keeps the last program's words, the BIOS's among them, and a negative ONE would stay so: every word at 0 first,
 * by a program that writes them, since the CPU's own way to TEMP (ST-077-R2 p. 107) isn't in the native. */
static void
_temp_clear(void)
{
	volatile uint16_t * const mpro = _reg(DSP_MPRO);
	volatile uint16_t * const mark = &_reg(DSP_EFREG)[CLEAR_EFREG];

	for (uint32_t i = 0; i < DSP_STEPS; i++) {
		volatile uint16_t * const step = &mpro[i * DSP_STEP_WORDS];

		step[3] = C_NONE << 9;
		step[2] = B_NONE | ((i == (DSP_STEPS - 1)) ? OUT(CLEAR_EFREG) : 0);
		step[1] = X_TEMP | Y_COEF;
		step[0] = WRITE(i);
	}
	for (uint32_t pass = 0; pass < CLEAR_PASSES; pass++) {
		*mark = CLEAR_MARK;
		for (uint32_t k = 0; (k < CLEAR_READS) && (*mark != 0); k++) {
		}
	}
	scsp_dsp_stop();
}

void
scsp_cdda_meter_start(void)
{
	volatile uint16_t * const coef = _reg(DSP_COEF);
	volatile uint16_t * const mpro = _reg(DSP_MPRO);

	scsp_dsp_stop();
	for (uint32_t i = 0; i < C_COUNT; i++) {
		coef[i] = (uint16_t)(_coefficients[i] * (1 << DSP_COEF_SHIFT));
	}
	_temp_clear();

	/* In order, and each step's first word, which writes TEMP, last: the DSP runs what is there meanwhile, and ONE's
	 * step then finds the one that adds x * x whole. */
	for (uint32_t i = 0; i < PROGRAM_STEPS; i++) {
		for (uint32_t w = DSP_STEP_WORDS; w-- > 0;) {
			mpro[(i * DSP_STEP_WORDS) + w] = _program[i][w];
		}
	}
}

void
scsp_cdda_meter_stop(void)
{
	volatile uint16_t * const efreg = _reg(DSP_EFREG);

	scsp_dsp_stop();
	/* EFREG keeps the last mean, which a slot's EFSDL would play and a later read would take for a sound */
	for (uint32_t i = 0; i < (METER_CHANNELS * METER_BANDS); i++) {
		efreg[i] = 0;
	}
}

/* Every product of the DSP loses its fraction downwards, so a mean of nothing ends a little below 0. */
static uint16_t
_mean(const volatile uint16_t *efreg)
{
	const int16_t half = (int16_t)*efreg;

	return (half > 0) ? (uint16_t)(2 * half) : 0;
}

void
scsp_cdda_meter_get(scsp_cdda_meter_t *left, scsp_cdda_meter_t *right)
{
	scsp_cdda_meter_t * const channels[METER_CHANNELS] = { left, right };

	for (uint32_t ch = 0; ch < METER_CHANNELS; ch++) {
		const volatile uint16_t * const efreg = &_reg(DSP_EFREG)[ch * METER_BANDS];

		if (channels[ch] != NULL) {
			channels[ch]->whole = _mean(&efreg[METER_WHOLE]);
			channels[ch]->low = _mean(&efreg[METER_LOW]);
			channels[ch]->mid = _mean(&efreg[METER_MID]);
			channels[ch]->high = _mean(&efreg[METER_HIGH]);
		}
	}
}
