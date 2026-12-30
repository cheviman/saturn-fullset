/**
 *    Name:         reference.c
 *    Description:  The words of the two DSP programs written by hand, as they are today: sdk/tests/dsp_effect/echo.h's
 *                  echo and the two of scsp_cd_level.c, compiled here as they are, for satscsp_test.py to compare
 *                  satscsp's output with (#1240). It also loads nothing but compiles what satscsp generated for the
 *                  echo against Janus's scsp_dsp_program_t.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Prints a line a part: its name and its words in hexadecimal. The delay and the gain of the echo are echo.scsp's,
 *    1000 samples and an eighth; the meter's bands and time are cd_level.scsp's.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <scsp.h>
#include <scsp/cd_level.h>
#include <scsp/dsp.h>
#include <scu/map.h>

#include "echo.h"
/* Written by satscsp from echo.scsp, at the build. */
#include "echo_dsp.h"

#define ECHO_DELAY		1000
#define ECHO_GAIN_SHIFT		3

#define REGISTER_WORDS		(0x1000 / 2)
/* By words: COEF 700H, MADRS 780H, MPRO 800H to BFFH, EFREG 15 (ST-077-R2 p. 31-32). */
#define COEF_AT			(0x700 / 2)
#define MADRS_AT		(0x780 / 2)
#define MPRO_AT			(0x800 / 2)
#define MPRO_WORDS		(128 * 4)
#define EFREG_15		((0xEC0 / 2) + 15)

uint16_t reference_registers[REGISTER_WORDS];
uint16_t reference_sound_ram[0x80000 / 2];

/* The load program's words, taken as the DSP is stopped with it in. */
static uint16_t _load[REGISTER_WORDS];
static int _load_taken;

uint16_t
scsp_rbl_rbp_pack(uint8_t rbl, uint32_t address)
{
	(void)rbl;
	(void)address;
	return 0;
}

/* The load program's start: the answer is there, as the DSP's would be a sample later. */
void
scsp_rbl_rbp_set(uint16_t word)
{
	(void)word;
	reference_registers[EFREG_15] = 0x4000;
}

void
scsp_dsp_stop(void)
{
	for (uint32_t i = 0; i < MPRO_WORDS; i++) {
		if ((reference_registers[MPRO_AT + i] != 0) && !_load_taken) {
			memcpy(_load, reference_registers, sizeof(_load));
			_load_taken = 1;
		}
	}
	memset(&reference_registers[MPRO_AT], 0, MPRO_WORDS * sizeof(uint16_t));
}

static void
_print(const char *name, const uint16_t *words, uint32_t count)
{
	printf("%s", name);
	for (uint32_t i = 0; i < count; i++) {
		printf(" %04X", words[i]);
	}
	printf("\n");
}

int
main(void)
{
	static uint16_t coef[ECHO_COEFS], madrs[ECHO_ADDRESSES], steps[ECHO_STEPS * ECHO_STEP_WORDS];
	static const scsp_cd_level_band_t bands[3] = {
		{ .centre = 90, .width = 64, .side = SCSP_CD_LEVEL_BOTH },
		{ .centre = 1000, .width = 700, .side = SCSP_CD_LEVEL_LEFT },
		{ .centre = 4000, .width = 2000, .side = SCSP_CD_LEVEL_RIGHT }
	};
	/* The initializer satscsp writes, into Janus's own type. */
	static const scsp_dsp_program_t generated = ECHO_DSP_PROGRAM;

	echo_words(coef, madrs, steps, ECHO_DELAY, ECHO_GAIN_SHIFT);
	_print("echo_coef", coef, ECHO_COEFS);
	_print("echo_madrs", madrs, ECHO_ADDRESSES);
	_print("echo_steps", steps, ECHO_STEPS * ECHO_STEP_WORDS);
	_print("generated_coef", generated.coef, generated.coef_count);
	_print("generated_madrs", generated.madrs, generated.madrs_count);
	_print("generated_steps", generated.steps, (uint32_t)generated.step_count * SCSP_DSP_STEP_WORDS);
	printf("generated_rbl %u\n", generated.rbl);

	const int32_t result = scsp_cd_level_start(bands, 3, 23);

	if ((result != SCSP_SOUND_OK) || !_load_taken) {
		printf("error: scsp_cd_level_start gave %ld\n", (long)result);
		return 1;
	}
	_print("load_coef", &_load[COEF_AT], 64);
	_print("load_madrs", &_load[MADRS_AT], 32);
	_print("load_steps", &_load[MPRO_AT], MPRO_WORDS);
	_print("level_coef", &reference_registers[COEF_AT], 64);
	_print("level_steps", &reference_registers[MPRO_AT], MPRO_WORDS);
	return 0;
}
