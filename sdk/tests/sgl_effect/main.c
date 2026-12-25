/**
 *    Name:         main.c
 *    Description:  A DSP effect through SGL's functions on libsgl (#1019): the cases of spec/sgl/records/snd_data.txt, each an
 *                  effect of our own moved with SND_MoveData and asked for with SND_ChgEfct, and whether the DSP's registers
 *                  are its bytes then; and an echo heard on slPCMOn's sounds. sdk/tests/sgl_effect.py judges both.
 *    Version:      0.1.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The control (SGL_EFFECT_CONTROL) never calls SND_ChgEfct: no effect is there then, and none is heard.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <sgl.h>
#include <sega_snd.h>

#include "../dsp_effect/echo.h"
/* MOVES, AREA_CASES and EFFECT_CASES. */
#include "cases.h"

#ifdef SGL_EFFECT_CONTROL
#define SND_ChgEfct(bank)	((void)(bank), 0)
#endif

#define TEST_TV_320X224		0x0000

#define EFFECT_BYTES		0x540
#define EFFECT_RBL		0x20
#define EFFECT_COEF		0x40
#define EFFECT_MADRS		0xC0
#define EFFECT_MPRO		0x140
#define DATA_BYTES		0x700
#define KIND_RING		3
#define MAP_AREAS		5
#define MAP_BYTES		((MAP_AREAS * 8) + 2)

#define REGISTERS(offset)	((volatile uint16_t *)(0x25B00000UL + (offset)))
#define SOUND_RAM_WORDS		((volatile uint16_t *)0x25A00000UL)
#define SOUND_RAM_BYTES		0x80000UL
#define SLOT_SEND(slot)		*REGISTERS(((slot) * 0x20) + 0x14)
#define SLOT_OUT(slot)		*REGISTERS(((slot) * 0x20) + 0x16)

/* sgl_effect.py has the same numbers. */
#define SAMPLES			20000
#define DELAY_A			1000
#define GAIN_A			1
#define DELAY_B			12000
#define GAIN_B			2
#define SOUND_FRAMES		70
#define PAN_LEFT		0x1F

static uint8_t _map[MAP_BYTES] __aligned(4);
static uint8_t _data[DATA_BYTES] __aligned(4);
static int16_t _noise[SAMPLES];
static uint32_t _seed = 1;

static uint8_t
_random(void)
{
	_seed = (_seed * 1103515245UL) + 12345UL;
	return (uint8_t)(_seed >> 16);
}

static void
_area(uint32_t index, uint8_t kind_number, uint32_t address, uint32_t bytes)
{
	uint8_t * const area = &_map[index * 8];

	area[0] = kind_number;
	area[1] = (uint8_t)(address >> 16);
	area[2] = (uint8_t)(address >> 8);
	area[3] = (uint8_t)address;
	area[4] = 0;
	area[5] = (uint8_t)(bytes >> 16);
	area[6] = (uint8_t)(bytes >> 8);
	area[7] = (uint8_t)bytes;
}

/* The record's map, with another size of area 30: it ends where sound RAM does. */
static void
_start(uint32_t ring_bytes)
{
	SndIniDt data = { .ara_adr = (uint16_t *)_map, .ara_sz = MAP_BYTES };

	_area(0, 0x02, 0x50000, 0x1000);
	_area(1, 0x10, 0x30000, 0x1000);
	_area(2, 0x21, 0x40000, 0x600);
	_area(3, 0x23, 0x48000, 0x600);
	_area(4, KIND_RING << 4, SOUND_RAM_BYTES - ring_bytes, ring_bytes);
	_map[MAP_BYTES - 2] = 0xFF;
	_map[MAP_BYTES - 1] = 0xFF;
	SND_Init(&data);
	(void)SND_ChgMap(0);
}

/* Where the data is in sound RAM: how many of its bytes, up to 8 past its size, or -1. */
static int32_t
_found(uint32_t size)
{
	for (uint32_t at = 0; at < SOUND_RAM_BYTES; at += 2) {
		uint32_t bytes = 0;

		while (((at + bytes) < SOUND_RAM_BYTES) && (bytes < size)) {
			const uint16_t word = SOUND_RAM_WORDS[(at + bytes) / 2];

			if ((uint8_t)(((bytes & 1) == 0) ? (word >> 8) : word) != _data[bytes]) {
				break;
			}
			bytes++;
		}
		/* A place is its first 6 bytes, more than chance gives. */
		if (bytes >= 6) {
			return (int32_t)bytes;
		}
	}
	return -1;
}

static void
_moves(void)
{
	static const struct { uint8_t kind; uint8_t number; uint16_t size; } moves[] = { MOVES };

	_start(0x8000);
	for (uint32_t i = 0; i < (sizeof(moves) / sizeof(moves[0])); i++) {
		for (uint32_t j = 0; j < DATA_BYTES; j++) {
			_data[j] = _random();
		}
		SND_MoveData((uint16_t *)_data, moves[i].size, moves[i].kind, moves[i].number);
		printf("move %ld\n", (long)_found(moves[i].size));
	}
}

/* An effect in _data, its header at 0: the echo's words, and random ones in the rest of COEF and MADRS. Of the steps after
 * the echo's only MASA is random, which does nothing by itself: a whole random step could write over sound RAM. */
static void
_effect_make(uint16_t delay, uint32_t gain_shift)
{
	uint16_t * const words = (uint16_t *)_data;
	uint16_t coef[ECHO_COEFS];
	uint16_t madrs[ECHO_ADDRESSES];

	for (uint32_t i = 0; i < EFFECT_BYTES; i++) {
		_data[i] = (i < EFFECT_COEF) ? 0 : _random();
	}
	memset(&_data[EFFECT_MPRO], 0, EFFECT_BYTES - EFFECT_MPRO);
	for (uint32_t i = ECHO_STEPS; i < SCSP_DSP_STEPS_MAX; i++) {
		words[(EFFECT_MPRO / 2) + (i * ECHO_STEP_WORDS) + 3] = (uint16_t)((_random() & 0x1F) << 2);
	}
	echo_words(coef, madrs, &words[EFFECT_MPRO / 2], delay, gain_shift);
	/* COEF is 13 bits at the word's top, and the rest of the word is left at 0. */
	for (uint32_t i = 0; i < SCSP_DSP_COEF_MAX; i++) {
		words[(EFFECT_COEF / 2) + i] &= 0xFFF8;
	}
	memcpy(&words[EFFECT_COEF / 2], coef, sizeof(coef));
	memcpy(&words[EFFECT_MADRS / 2], madrs, sizeof(madrs));
}

static bool
_registers_right(void)
{
	const uint16_t * const words = (const uint16_t *)_data;

	for (uint32_t at = EFFECT_COEF; at < EFFECT_BYTES; at += 2) {
		/* 100H to 13FH is what the SCSP doesn't have. */
		if (((at < 0x100) || (at >= EFFECT_MPRO)) && (*REGISTERS(0x700 + at - EFFECT_COEF) != words[at / 2])) {
			return false;
		}
	}
	return true;
}

/* Whether MPRO has the echo's second step, the write of its ring, which the analysis's program has nowhere. */
static bool
_echo_there(void)
{
	return REGISTERS(0x800)[ECHO_STEP_WORDS + 2] == ECHO_WRITE;
}

static void
_cases(void)
{
	static const struct { uint32_t ring_bytes; uint16_t count; } areas[] = { AREA_CASES };
	/* A byte of the header and its value; 40H and on, a header whole (HEADER_*). */
	static const struct { uint8_t byte; uint8_t value; } cases[] = { EFFECT_CASES };
	static char line[1 + (sizeof(cases) / sizeof(cases[0]))];
	uint32_t next = 0;

	for (uint32_t i = 0; i < (sizeof(areas) / sizeof(areas[0])); i++) {
		_start(areas[i].ring_bytes);
		for (uint32_t j = 0; j < areas[i].count; j++) {
			const uint8_t byte = cases[next].byte;

			_effect_make(DELAY_A, GAIN_A);
			for (uint32_t k = 0; k < EFFECT_COEF; k++) {
				_data[k] = (byte == HEADER_PATTERN) ? (uint8_t)((k % 8) * 0x11) :
				    ((byte == HEADER_FF) ? 0xFF : (((byte == HEADER_PLACE) && (k >= EFFECT_RBL)) ? (uint8_t)k : 0));
			}
			if (byte < EFFECT_COEF) {
				_data[byte] = cases[next].value;
			}
			SND_MoveData((uint16_t *)_data, EFFECT_BYTES, SND_KD_DSP_PRG, 1);
			if (SND_ChgEfct(1) != 0) {
				line[j] = 'x';
			} else {
				line[j] = _registers_right() ? '1' : '0';
			}
			next++;
		}
		line[areas[i].count] = '\0';
		printf("area %lX %s\n", (unsigned long)areas[i].ring_bytes, line);
	}
}

static void
_play(void)
{
	/* On the right alone. */
	static PCM pcm = { .level = 127, .pan = 127, .pitch = 0 };

	(void)slPCMOn(&pcm, _noise, sizeof(_noise));
	for (uint32_t i = 0; i < SOUND_FRAMES; i++) {
		slSynch();
	}
}

static void
_heard(void)
{
	_start(0x10040);
	/* The numbers 1 and 3, in rings of 16 and 32 KB. */
	_effect_make(DELAY_A, GAIN_A);
	SND_MoveData((uint16_t *)_data, EFFECT_BYTES, SND_KD_DSP_PRG, 1);
	_effect_make(DELAY_B, GAIN_B);
	_data[EFFECT_RBL] = 1;
	SND_MoveData((uint16_t *)_data, EFFECT_BYTES, SND_KD_DSP_PRG, 3);

	/* What isn't there changes nothing, and neither does an effect moved in part. */
	(void)SND_ChgEfct(3);
	const bool before = _registers_right();

	(void)SND_ChgEfct(2);
	(void)SND_ChgEfct(200);
	printf("missing %d %d\n", before, _registers_right());
	(void)SND_ChgEfct(1);

	uint32_t sends = 0;

	for (uint32_t i = 0; i < 16; i++) {
		sends |= SLOT_SEND(i) | SLOT_OUT(i);
	}
	printf("sends %lX\n", (unsigned long)sends);

	/* The five sounds: with nothing sent; the first effect; the second; the analysis, which has the DSP; and after it. */
	_play();
	(void)scsp_sound_dsp_send_set(0, 0, SCSP_DSP_LEVEL_MAX);
	(void)scsp_sound_dsp_return_set(0, SCSP_DSP_LEVEL_MAX, PAN_LEFT);
	_play();
	(void)SND_ChgEfct(3);
	_play();
	/* Its levels are in the outputs, and aren't a sound (scsp/cd_level.h). */
	(void)scsp_sound_dsp_return_set(0, 0, 0);
	printf("analysis %d\n", SND_StartVlAnl());
	(void)SND_ChgEfct(1);
	printf("effect in it %d\n", _echo_there());
	_play();
	(void)SND_StopVlAnl();
	printf("effect after it %d\n", _echo_there());
	(void)scsp_sound_dsp_return_set(0, SCSP_DSP_LEVEL_MAX, PAN_LEFT);
	_play();
}

int
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, 1);
	printf("start\n");
	_moves();
	_cases();
	echo_noise(_noise, SAMPLES, 2);
	_heard();
	printf("end\n");
	while (true) {
		slSynch();
	}
}
