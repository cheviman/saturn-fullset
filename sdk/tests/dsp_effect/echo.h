/**
 *    Name:         echo.h
 *    Description:  An echo for the SCSP's DSP, made for the tests of the effects (#1019): what comes in by MIXS 0 goes out by
 *                  EFREG 0 so many samples later, multiplied by a gain. The registers' words, for dsp_effect (Janus's
 *                  scsp/dsp.h) and for sgl_effect (libsgl's SND_ChgEfct).
 *    Version:      0.1.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026
 *    Author:       Sebastian Toyos
 *
 *    COEF is 13 bits, signed, at the word's top (ST-077-R2 p. 31, Figure 4.5), and -1 is one of them where 1 isn't: the input
 *    is written in the ring by -1, and what comes back is multiplied by the gain, negative too.
 *    //? The manual has no table of a step's bits: these are the ones the native emulator reads (ScspEngine::_decodeDsp in
 *    emu/src/scsp/scsp.cpp), as scsp_cd_level.c's. An access to sound RAM is at an odd step, and what it reads is there two
 *    steps later (scsp_cd_level.c, LOAD_STEP_READ).
 */

#ifndef ECHO_H
#define ECHO_H

#include <stdint.h>

#define ECHO_COEFS		2
#define ECHO_ADDRESSES		2
#define ECHO_STEPS		8
#define ECHO_STEP_WORDS		4

/* The gain is 1 / 2^n. */
#define ECHO_COEF_ONE		4096
#define ECHO_COEF_SHIFT		3
#define ECHO_COEF(gain_shift)	((uint16_t)(-(ECHO_COEF_ONE >> (gain_shift)) * (1 << ECHO_COEF_SHIFT)))

/* The second word of a step: X is INPUTS, Y is COEF's, what INPUTS is, and the write of what was read in MEMS 0. */
#define ECHO_X_INPUTS		(1 << 15)
#define ECHO_Y_COEF		(1 << 13)
#define ECHO_INPUT_MIXS_0	(0x20 << 6)
#define ECHO_MEMS_0_WRITE	(1 << 5)
/* The third: the ring's write and read, SFT to EFREG 0, and nothing added. */
#define ECHO_WRITE		(1 << 14)
#define ECHO_READ		(1 << 13)
#define ECHO_OUTPUT_0		(1 << 12)
#define ECHO_ZERO		(1 << 1)
/* The fourth: COEF 1, the word as it is and not a float, and MADRS 1. */
#define ECHO_COEF_1		(1 << 9)
#define ECHO_NO_FLOAT		(1 << 8)
#define ECHO_ADDRESS_1		(1 << 2)

/* The ring goes back a word a sample, so what is written at its first word is, delay samples later, delay words on. */
static inline void
echo_words(uint16_t coef[ECHO_COEFS], uint16_t madrs[ECHO_ADDRESSES], uint16_t steps[ECHO_STEPS * ECHO_STEP_WORDS],
    uint16_t delay, uint32_t gain_shift)
{
	static const uint16_t words[ECHO_STEPS][ECHO_STEP_WORDS] = {
		{ 0, ECHO_X_INPUTS | ECHO_Y_COEF | ECHO_INPUT_MIXS_0, ECHO_ZERO, 0 },
		{ 0, 0, ECHO_WRITE, ECHO_NO_FLOAT },
		{ 0, 0, 0, 0 },
		{ 0, 0, ECHO_READ, ECHO_NO_FLOAT | ECHO_ADDRESS_1 },
		{ 0, 0, 0, 0 },
		{ 0, ECHO_MEMS_0_WRITE, 0, 0 },
		{ 0, ECHO_X_INPUTS | ECHO_Y_COEF, ECHO_ZERO, ECHO_COEF_1 },
		{ 0, 0, ECHO_OUTPUT_0, 0 }
	};

	coef[0] = ECHO_COEF(0);
	coef[1] = ECHO_COEF(gain_shift);
	madrs[0] = 0;
	madrs[1] = delay;
	for (uint32_t i = 0; i < (ECHO_STEPS * ECHO_STEP_WORDS); i++) {
		steps[i] = words[i / ECHO_STEP_WORDS][i % ECHO_STEP_WORDS];
	}
}

/* The noise the tests play: the C standard's example generator, its bits 16 to 29, less 8192: 14 bits, 12 dB under full. */
static inline void
echo_noise(int16_t *to, uint32_t count, uint32_t seed)
{
	for (uint32_t i = 0; i < count; i++) {
		seed = (seed * 1103515245UL) + 12345UL;
		to[i] = (int16_t)((int32_t)((seed >> 16) & 0x3FFF) - 8192);
	}
}

#endif /* !ECHO_H */
