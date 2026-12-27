/**
 *    Name:         scsp_cd_level.c
 *    Description:  The level of the CD's sound, whole and by bands, measured by the SCSP's DSP (scsp/cd_level.h, #1005):
 *                  the DSP program, made here for the bands asked for, and the read of what it leaves in EFREG
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: a band of one side's sound, #935)
 *    Author:       Sebastian Toyos
 *
 *    The DSP runs its 128 steps at every sample. A step adds one product to one number: SFT = X * Y + B, X a TEMP word or
 *    INPUTS, Y a coefficient, B that same TEMP word or the SFT before it. What a step writes, in TEMP or in EFREG, is the
 *    SFT the step before it left, held to 24 bits. TEMP moves one word a sample (ST-077-R2 p. 107: "the pointer
 *    decreases at every sample"), so what one sample wrote at an address the next one reads at that address + 1.
 *
 *    The absolute value: there is no such step, and no jump. A number held to 24 bits after adding 1.0 to it, the most
 *    they hold, keeps its negative half and loses the other: c = 1 + min(x, 0). Then |x| = x - 2 (c - 1), in products
 *    that go straight into the mean, m += a (|x| - m).
 *
 *    A band: a state-variable filter, three products and two states, its input scaled by its damping q so that a tone at
 *    the centre comes out whole:
 *        low += f band;  high = q in - low - q band;  band += f high
 *    with f = 2 sin(pi centre / 44100) and q = width / centre. "high" is up to 2.4 times a loud tone far from the band, and
 *    TEMP holds 1: the filters take a half of the sound, and their means twice what comes out.
 *
 *    The 1.0 the absolute value needs has to come from somewhere, and COEF only multiplies: it is a word the DSP reads
 *    from sound memory into MEMS once, with a first program of its own, and keeps. The manual gives MEMS as written by the
 *    CPU too (p. 107), which would do without that program. The native takes that write since cheviman/saturn-chevoz#337
 *    (MEMS 64 words from E00H: the lower address of a MEMS's two holds its bits 7-0, the higher bits 23-8). //? The
 *    console hasn't been asked, so the program stays.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <scsp.h>
#include <scsp/cd_level.h>
#include <scu/map.h>

#include "scsp-internal.h"

/* The DSP's registers by offset from the SCSP's first (ST-077-R2 p. 31-33, Figures 4.5 to 4.7, by the words each one
 * takes: COEF 64, MADRS 32, MPRO 512 from 800H, TEMP 256 from C00H, MEMS 64 from E00H, MIXS 32, then EFREG's 16). */
#define DSP_COEF		0x700
#define DSP_MADRS		0x780
#define DSP_MPRO		0x800
#define DSP_EFREG		0xEC0
#define DSP_REG(off, index)	(*(volatile uint16_t *)(SCSP(off) + (2 * (index))))
#define DSP_STEPS		128
#define DSP_STEP_WORDS		4

/* COEF is 13 bits, signed, at the word's top (Figure 4.5): -4096 is -1 and 4095 a little under 1. */
#define COEF_ONE		4096
#define COEF_MAX		4095
#define COEF_SHIFT		3

/* A step's 64 bits, as the four words of MPRO. //? The manual has no table of them: these are the ones the native
 * emulator reads (ScspEngine::_decodeDsp in emu/src/scsp/scsp.cpp), which runs the commercial games' DSP programs. */
#define STEP_TRA(temp)		((uint16_t)(temp) << 8)		/* word 0: the TEMP word read */
#define STEP_TWT(temp)		((uint16_t)(0x0080 | (temp)))	/* word 0: SFT written in this one */
#define STEP_X_INPUTS		(1 << 15)			/* word 1: X is INPUTS; the TEMP word without it */
#define STEP_Y_COEF		(1 << 13)			/* word 1: Y is COEF's */
#define STEP_IRA(input)		((input) << 6)			/* word 1: what INPUTS is */
#define STEP_IWT(mems)		(0x0020 | (mems))		/* word 1: the word read goes in this MEMS */
#define STEP_TABLE		(1 << 15)			/* word 2: the address doesn't move with the ring */
#define STEP_MRT		(1 << 13)			/* word 2: read sound memory */
#define STEP_EWT(efreg)		(0x1000 | ((efreg) << 8))	/* word 2: SFT written in this EFREG */
#define STEP_NEGB		(1 << 2)			/* word 2: B is taken away */
#define STEP_ZERO		(1 << 1)			/* word 2: B is 0 */
#define STEP_BSEL		(1 << 0)			/* word 2: B is SFT; the TEMP word without it */
#define STEP_CRA(coef)		((coef) << 9)			/* word 3: the COEF */
#define STEP_NOFL		(1 << 8)			/* word 3: the word as it is, not a float */
#define STEP_MASA(madrs)	((madrs) << 2)			/* word 3: the MADRS */

/* What INPUTS can be, by IRA: MEMS from 0, and the external input's two channels. */
#define INPUT_MEMS(mems)	(mems)
#define INPUT_EXTS(channel)	(0x30 + (channel))

/* The first program: the word is read at an odd step and there two steps later. The manual gives the DSP 64 accesses for
 * its 128 steps (p. 21). //? Which of each two isn't said: an odd one works on the native, where any does. */
#define LOAD_STEP_READ		1
#define LOAD_STEP_TAKE		3
#define LOAD_STEP_SHOW		4
#define LOAD_EFREG		15
/* -1.0 in 24 bits' high word, and where it is put for the DSP to read: the last vector of the 68000's 256, a user one, and
 * the SCSP asks with the autovectors. */
#define MINUS_ONE		0x8000
#define BORROWED		0x0003FE
#define BORROWED_MADRS		0
/* The two answers, -1 times each coefficient, so that one is never what was there. */
#define ANSWER_A		0x4000
#define ANSWER_B		0x2000
#define ANSWER_COEF(answer)	(-((answer) >> COEF_SHIFT))
/* How long it is waited for: this many reads through the B bus are over 50 samples, and it takes two. */
#define ANSWER_READS		4096

/* The coefficients every level uses, and then each band's two. */
enum {
	COEF_ZERO,
	COEF_MINUS_ONE,
	COEF_QUARTER,		/* a half of the two channels' mean */
	COEF_HALF,		/* a half of one */
	COEF_REST,		/* 1 - a */
	COEF_MEAN,		/* a, and -2 a after it: a channel's */
	COEF_MEAN_CUT,
	COEF_MEAN_BAND,		/* 2 a and -4 a: a band's */
	COEF_MEAN_BAND_CUT,
	COEF_BANDS
};
#define COEF_F(band)		((uint16_t)(COEF_BANDS + (2 * (band))))
#define COEF_Q(band)		((uint16_t)(COEF_F(band) + 1))

/* TEMP: a word is written at an even address and is at the odd one after it the next sample. */
#define TEMP_MONO		0
#define TEMP_WAVE		2
#define TEMP_CUT		4
#define TEMP_HIGH		6
#define TEMP_LEVELS		8				/* the means, in EFREG's order */
#define TEMP_BANDS		(TEMP_LEVELS + (2 * LEVELS_MAX))
#define TEMP_LEVEL(level)	((uint16_t)(TEMP_LEVELS + (2 * (level))))
#define TEMP_LOW(band)		((uint16_t)(TEMP_BANDS + (4 * (band))))
#define TEMP_BAND(band)		((uint16_t)(TEMP_LOW(band) + 2))
#define TEMP_SIDES		(TEMP_BANDS + (4 * SCSP_CD_LEVEL_BANDS_MAX))
#define TEMP_SIDE(channel)	((uint16_t)(TEMP_SIDES + (2 * (channel))))	/* a half of a channel, for its bands */
#define TEMP_BEFORE(temp)	((uint16_t)((temp) + 1))	/* the sample before's */

#define CHANNELS		2
#define LEVELS_MAX		(CHANNELS + SCSP_CD_LEVEL_BANDS_MAX)

_Static_assert((SCSP_CD_LEVEL_STEPS(SCSP_CD_LEVEL_BANDS_MAX) + CHANNELS) <= DSP_STEPS,
    "the program doesn't fit the DSP's steps");
_Static_assert(TEMP_SIDE(CHANNELS) <= 128, "TEMP has 128 words");
_Static_assert(SCSP_CD_LEVEL_STEPS(SCSP_CD_LEVEL_BANDS_MAX + 1) > DSP_STEPS, "one more band would fit");

#define SAMPLES_PER_SECOND	44100
#define MS_PER_SECOND		1000
#define TWO_PI			411775				/* in 65536ths */

/* The bands in use, for scsp_cd_level_get(). */
static uint32_t _bands_count;

/* A step being made: a write of the last SFT and a product may share it. */
typedef struct {
	uint32_t index;
	uint16_t words[DSP_STEP_WORDS];
} step_t;

static void
_step_end(step_t *step)
{
	for (uint32_t i = 0; i < DSP_STEP_WORDS; i++) {
		DSP_REG(DSP_MPRO, (step->index * DSP_STEP_WORDS) + i) = step->words[i];
		step->words[i] = 0;
	}
	step->index++;
}

/* SFT = TEMP[temp] * coef + B, B the bits given: STEP_BSEL, STEP_ZERO, or 0 for TEMP[temp] itself. */
static void
_temp_mul(step_t *step, uint16_t temp, uint16_t coef, uint16_t b)
{
	step->words[0] |= STEP_TRA(temp);
	step->words[1] |= STEP_Y_COEF;
	step->words[2] |= b;
	step->words[3] |= STEP_CRA(coef);
	_step_end(step);
}

/* SFT = INPUTS * coef + B. */
static void
_input_mul(step_t *step, uint16_t input, uint16_t coef, uint16_t b)
{
	step->words[1] |= STEP_X_INPUTS | STEP_Y_COEF | STEP_IRA(input);
	step->words[2] |= b;
	step->words[3] |= STEP_CRA(coef);
	_step_end(step);
}

/* TEMP[temp] = the last SFT, in the step that comes next. */
static void
_temp_write(step_t *step, uint16_t temp)
{
	step->words[0] |= STEP_TWT(temp);
}

/* The mean of the last SFT's absolute value, SFT itself written in wave; coef is what multiplies it, COEF_MEAN or
 * COEF_MEAN_BAND. Five steps, and the mean's write in the one after them. */
static void
_mean_add(step_t *step, uint16_t wave, uint32_t level, uint16_t coef)
{
	const uint16_t cut = coef + (COEF_MEAN_CUT - COEF_MEAN);

	_temp_write(step, wave);
	_input_mul(step, INPUT_MEMS(0), COEF_MINUS_ONE, STEP_BSEL);		/* x + 1 */
	_temp_write(step, TEMP_CUT);						/* c, held to 1 */
	_temp_mul(step, wave, coef, STEP_ZERO);					/* a x */
	_temp_mul(step, TEMP_BEFORE(TEMP_LEVEL(level)), COEF_REST, STEP_BSEL);	/* + (1 - a) m */
	_temp_mul(step, TEMP_CUT, cut, STEP_BSEL);				/* - 2 a c */
	_input_mul(step, INPUT_MEMS(0), cut, STEP_BSEL);			/* + 2 a */
	_temp_write(step, TEMP_LEVEL(level));
	step->words[2] |= STEP_EWT(level);
}

static void
_band_add(step_t *step, uint32_t band, uint16_t sound)
{
	const uint16_t f = COEF_F(band);
	const uint16_t q = COEF_Q(band);
	const uint16_t before = TEMP_BEFORE(TEMP_BAND(band));

	_temp_mul(step, TEMP_BEFORE(TEMP_LOW(band)), COEF_ZERO, 0);
	_temp_mul(step, before, f, STEP_BSEL);				/* low */
	_temp_write(step, TEMP_LOW(band));
	_temp_mul(step, before, q, STEP_BSEL);
	_temp_mul(step, sound, q, STEP_BSEL | STEP_NEGB);		/* high */
	_temp_write(step, TEMP_HIGH);
	_temp_mul(step, before, COEF_ZERO, 0);
	_temp_mul(step, TEMP_HIGH, f, STEP_BSEL);			/* band */
	_mean_add(step, TEMP_BAND(band), CHANNELS + band, COEF_MEAN_BAND);
}

static void
_coef_set(uint32_t coef, int32_t value)
{
	DSP_REG(DSP_COEF, coef) = (uint16_t)((uint32_t)((value > COEF_MAX) ? COEF_MAX : value) << COEF_SHIFT);
}

/* f = 2 sin(x / 2), x = 2 pi centre / 44100, in 4096ths, by its series x - x^3 / 24 + x^5 / 1920: within a 4096th of it up
 * to SCSP_CD_LEVEL_CENTRE_MAX. Not fix16_sin(): a band at 40 Hz turns half of one of its table's angles, and its f
 * came out 0; and fix16_sin_trunc()'s table is 32 KB of the program. */
static int32_t
_f(uint32_t centre)
{
	const uint32_t x = ((centre * TWO_PI) + (SAMPLES_PER_SECOND / 2)) / SAMPLES_PER_SECOND;	/* 65536ths */
	const uint32_t x2 = ((x / 2) * (x / 2)) >> 14;
	const uint32_t x4 = (x2 >> 8) * (x2 >> 8);

	return (int32_t)((x - ((x * ((x2 / 24) - (x4 / 1920))) >> 16) + 8) >> 4);
}

/* Puts -1.0 in MEMS 0. Returns whether the DSP answered. */
static bool
_minus_one_load(void)
{
	volatile uint16_t * const borrowed = (volatile uint16_t *)SOUND_RAM(BORROWED);
	const uint16_t was = *borrowed;
	const uint16_t answer = (DSP_REG(DSP_EFREG, LOAD_EFREG) == ANSWER_A) ? ANSWER_B : ANSWER_A;
	step_t step = { .index = LOAD_STEP_READ };
	bool answered = false;

	*borrowed = MINUS_ONE;
	scsp_rbl_rbp_set(scsp_rbl_rbp_pack(0, 0));
	DSP_REG(DSP_MADRS, BORROWED_MADRS) = BORROWED / sizeof(uint16_t);
	_coef_set(COEF_MINUS_ONE, ANSWER_COEF(answer));

	step.words[2] = STEP_TABLE | STEP_MRT;
	step.words[3] = STEP_NOFL | STEP_MASA(BORROWED_MADRS);
	_step_end(&step);
	step.index = LOAD_STEP_TAKE;
	step.words[1] = STEP_IWT(0);
	_step_end(&step);
	step.index = LOAD_STEP_SHOW;
	_input_mul(&step, INPUT_MEMS(0), COEF_MINUS_ONE, STEP_ZERO);
	step.words[2] = STEP_EWT(LOAD_EFREG);
	_step_end(&step);

	for (uint32_t i = 0; (i < ANSWER_READS) && !answered; i++) {
		answered = (DSP_REG(DSP_EFREG, LOAD_EFREG) == answer);
	}
	scsp_dsp_stop();
	*borrowed = was;

	return answered;
}

/* The side of a channel of EXTS, 0 the left's (ST-077-R2 p. 107). */
static scsp_cd_level_side_t
_side(uint32_t channel)
{
	return (channel == 0) ? SCSP_CD_LEVEL_LEFT : SCSP_CD_LEVEL_RIGHT;
}

static bool
_side_used(const scsp_cd_level_band_t *bands, uint32_t count, scsp_cd_level_side_t side)
{
	for (uint32_t i = 0; i < count; i++) {
		if (bands[i].side == side) {
			return true;
		}
	}
	return false;
}

int32_t
scsp_cd_level_start(const scsp_cd_level_band_t *bands, uint32_t count, uint16_t time)
{
	if ((count > SCSP_CD_LEVEL_BANDS_MAX) || ((count != 0) && (bands == NULL)) || (time == 0) ||
	    (time > SCSP_CD_LEVEL_TIME_MAX)) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}
	for (uint32_t i = 0; i < count; i++) {
		if ((bands[i].centre < SCSP_CD_LEVEL_CENTRE_MIN) || (bands[i].centre > SCSP_CD_LEVEL_CENTRE_MAX) ||
		    (bands[i].width >= bands[i].centre) || ((uint32_t)bands[i].side > SCSP_CD_LEVEL_RIGHT) ||
		    (((uint32_t)bands[i].width * SCSP_CD_LEVEL_NARROWEST) < bands[i].centre)) {
			return SCSP_SOUND_ERROR_ARGUMENT;
		}
	}

	scsp_dsp_stop();
	_bands_count = 0;
	if (!_minus_one_load()) {
		return SCSP_SOUND_ERROR_NOT_READY;
	}

	/* a, a sample's part of the mean, in 4096ths: 4096 / (44100 time), to the nearest. */
	const uint32_t samples = ((uint32_t)time * SAMPLES_PER_SECOND) / MS_PER_SECOND;
	const int32_t mean = (int32_t)((COEF_ONE + (samples / 2)) / samples);

	_coef_set(COEF_ZERO, 0);
	_coef_set(COEF_MINUS_ONE, -COEF_ONE);
	_coef_set(COEF_QUARTER, COEF_ONE / 4);
	_coef_set(COEF_HALF, COEF_ONE / 2);
	_coef_set(COEF_REST, COEF_ONE - mean);
	_coef_set(COEF_MEAN, mean);
	_coef_set(COEF_MEAN_CUT, -2 * mean);
	_coef_set(COEF_MEAN_BAND, 2 * mean);
	_coef_set(COEF_MEAN_BAND_CUT, -4 * mean);
	for (uint32_t i = 0; i < count; i++) {
		const uint32_t centre = bands[i].centre;

		_coef_set(COEF_F(i), _f(centre));
		_coef_set(COEF_Q(i), (int32_t)((((uint32_t)bands[i].width * COEF_ONE) + (centre / 2)) / centre));
	}

	step_t step = { .index = 0 };

	_input_mul(&step, INPUT_EXTS(0), COEF_QUARTER, STEP_ZERO);
	_input_mul(&step, INPUT_EXTS(1), COEF_QUARTER, STEP_BSEL);
	_temp_write(&step, TEMP_MONO);
	for (uint32_t i = 0; i < CHANNELS; i++) {
		if (_side_used(bands, count, _side(i))) {
			_input_mul(&step, INPUT_EXTS(i), COEF_HALF, STEP_ZERO);
			_temp_write(&step, TEMP_SIDE(i));
		}
	}
	for (uint32_t i = 0; i < CHANNELS; i++) {
		/* -x: its absolute value is x's, and -1 is a coefficient that 1 isn't. */
		_input_mul(&step, INPUT_EXTS(i), COEF_MINUS_ONE, STEP_ZERO);
		_mean_add(&step, TEMP_WAVE, i, COEF_MEAN);
	}
	for (uint32_t i = 0; i < count; i++) {
		_band_add(&step, i, (bands[i].side == SCSP_CD_LEVEL_BOTH) ? TEMP_MONO :
		    TEMP_SIDE((bands[i].side == SCSP_CD_LEVEL_LEFT) ? 0 : 1));
	}
	_step_end(&step);
	_bands_count = count;

	return SCSP_SOUND_OK;
}

void
scsp_cd_level_get(scsp_cd_level_t *level)
{
	uint16_t * const levels[CHANNELS] = { &level->left, &level->right };

	for (uint32_t i = 0; i < LEVELS_MAX; i++) {
		/* What the products drop leaves a silent mean a little under 0. */
		const int16_t read = (i < (CHANNELS + _bands_count)) ? (int16_t)DSP_REG(DSP_EFREG, i) : 0;
		uint16_t * const to = (i < CHANNELS) ? levels[i] : &level->bands[i - CHANNELS];

		*to = (read > 0) ? (uint16_t)read : 0;
	}
}
