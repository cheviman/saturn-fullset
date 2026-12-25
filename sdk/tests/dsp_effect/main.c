/**
 *    Name:         main.c
 *    Description:  The test of a DSP program of the program's own (scsp/dsp.h, #1019): what its calls refuse and give, the
 *                  registers read back, and five sounds, each on the right as it is and on the left through the DSP, which
 *                  sdk/tests/dsp_effect.py compares sample by sample.
 *    Version:      0.1.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The control (DSP_EFFECT_CONTROL) does everything but load the programs: the left must be silent then.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include "echo.h"

/* dsp_effect.py has the same numbers. The second delay doesn't fit the shortest ring, so it is heard only if RBL is right. */
#define SAMPLES			20000
#define DELAY_A			1000
#define GAIN_A			1
#define DELAY_B			12000
#define GAIN_B			2
#define RBL_B			1

/* A sound of SAMPLES lasts 28 fields, and its echo 17 more. */
#define SOUND_FIELDS		60
#define SLOT			5
#define PAN_LEFT		0x1F
#define PAN_RIGHT		0x0F
#define TABLE_BYTES		0x102

#define REGISTER(offset)	((volatile uint16_t *)(0x25B00000UL + (offset)))
#define SOUND_WORDS(address)	((volatile uint16_t *)(0x25A00000UL + (address)))
#define DSP_COEF		0x700
#define DSP_MADRS		0x780
#define DSP_MPRO		0x800
#define DSP_WORDS		((0xC00 - DSP_COEF) / 2)
#define SLOT_SEND(slot)		(((slot) * 0x20) + 0x14)

static int16_t _noise[SAMPLES];
static uint16_t _coef[ECHO_COEFS];
static uint16_t _madrs[ECHO_ADDRESSES];
static uint16_t _steps[ECHO_STEPS * ECHO_STEP_WORDS];
static uint32_t _wrong;

#define CHECK(name, got, want) do { \
	const long _got = (long)(got); \
	const long _want = (long)(want); \
	if (_got != _want) { \
		printf("wrong %s: %ld, not %ld\n", (name), _got, _want); \
		_wrong++; \
	} \
} while (false)

static scsp_dsp_program_t
_echo(uint16_t delay, uint32_t gain_shift, uint8_t rbl)
{
	echo_words(_coef, _madrs, _steps, delay, gain_shift);
	return (scsp_dsp_program_t) {
		.coef = _coef, .madrs = _madrs, .steps = _steps,
		.coef_count = ECHO_COEFS, .madrs_count = ECHO_ADDRESSES, .step_count = ECHO_STEPS, .rbl = rbl
	};
}

/* The 0A00H bytes of COEF to MPRO: the program's words, and 0 in every other. */
static uint32_t
_registers_wrong(const scsp_dsp_program_t *program)
{
	uint32_t wrong = 0;

	for (uint32_t i = 0; i < DSP_WORDS; i++) {
		const uint32_t at = DSP_COEF + (2 * i);
		uint16_t want = 0;

		if (at >= DSP_MPRO) {
			const uint32_t word = (at - DSP_MPRO) / 2;

			want = (word < ((uint32_t)program->step_count * ECHO_STEP_WORDS)) ? program->steps[word] : 0;
		} else if (at >= DSP_MADRS + (2 * SCSP_DSP_MADRS_MAX)) {
			continue;	/* 7C0H to 7FFH, which the SCSP doesn't have. */
		} else if (at >= DSP_MADRS) {
			const uint32_t word = (at - DSP_MADRS) / 2;

			want = (word < program->madrs_count) ? program->madrs[word] : 0;
		} else {
			const uint32_t word = (at - DSP_COEF) / 2;

			want = (word < program->coef_count) ? program->coef[word] : 0;
		}
		wrong += (*REGISTER(at) != want) ? 1 : 0;
	}
	return wrong;
}

static uint32_t
_words_not(uint32_t address, uint32_t bytes, uint16_t value)
{
	uint32_t wrong = 0;

	for (uint32_t i = 0; i < (bytes / 2); i++) {
		wrong += (SOUND_WORDS(address)[i] != value) ? 1 : 0;
	}
	return wrong;
}

static void
_load(const scsp_dsp_program_t *program, uint32_t ring)
{
	/* The return at 0 while the steps change (scsp/dsp.h). */
	(void)scsp_sound_dsp_return_set(0, 0, 0);
	scsp_sound_sync();
#ifndef DSP_EFFECT_CONTROL
	for (uint32_t i = 0; i < (SCSP_RING_BUFFER_BYTES(program->rbl) / 2); i++) {
		SOUND_WORDS(ring)[i] = 0x5A5A;
	}
	CHECK("load", scsp_dsp_program_load(program, ring), SCSP_SOUND_OK);
	CHECK("registers", _registers_wrong(program), 0);
	/* Silence comes in, so the ring stays as the load cleared it. */
	CHECK("ring", _words_not(ring, SCSP_RING_BUFFER_BYTES(program->rbl), 0), 0);
#else
	(void)program;
	(void)ring;
#endif
	(void)scsp_sound_dsp_return_set(0, SCSP_DSP_LEVEL_MAX, PAN_LEFT);
}

static void
_sound(const scsp_sound_sample_t *sample)
{
	static const scsp_sound_play_t play = { .level = 0, .pan = PAN_RIGHT };

	CHECK("play", scsp_sound_play(SLOT, sample, &play), SCSP_SOUND_OK);
	vdp2_tvmd_vblank_in_next_wait(SOUND_FIELDS);
}

static uint32_t
_refusals(void)
{
	uint32_t ring = 1;

	CHECK("ring before the driver", scsp_sound_dsp_ring_take(&ring, 0, 0), SCSP_SOUND_ERROR_NOT_LOADED);
	CHECK("send before the driver", scsp_sound_dsp_send_set(0, 0, 7), SCSP_SOUND_ERROR_NOT_LOADED);
	scsp_sound_init();
	CHECK("ring NULL", scsp_sound_dsp_ring_take(NULL, 0, 0), SCSP_SOUND_ERROR_ARGUMENT);
	CHECK("ring rbl 4", scsp_sound_dsp_ring_take(&ring, 4, 0), SCSP_SOUND_ERROR_ARGUMENT);

	/* Four bytes less than what is left whole, so that the boundary isn't where the driver ends. */
	scsp_sound_sample_t four;

	CHECK("four bytes", scsp_sound_sample_take(&four, 2, false), SCSP_SOUND_OK);

	const uint32_t free_bytes = scsp_sound_free_get();
	const uint32_t first = SCSP_SOUND_RAM_SIZE - free_bytes;
	const uint32_t boundary = (first + SCSP_RBP_ALIGN_MASK) & ~SCSP_RBP_ALIGN_MASK;
	const uint32_t most = SCSP_SOUND_RAM_SIZE - boundary - SCSP_RING_BUFFER_BYTES(RBL_B);

	CHECK("ring too long", scsp_sound_dsp_ring_take(&ring, RBL_B, most + 1), SCSP_SOUND_ERROR_NO_ROOM);
	CHECK("ring that wraps", scsp_sound_dsp_ring_take(&ring, RBL_B, 0xFFFFFFFFUL), SCSP_SOUND_ERROR_NO_ROOM);
	CHECK("ring untouched", ring, 1);
	CHECK("room untouched", scsp_sound_free_get(), free_bytes);

	for (uint32_t i = 0; i < ((TABLE_BYTES + 6) / 2); i++) {
		SOUND_WORDS(boundary + SCSP_RING_BUFFER_BYTES(RBL_B))[i] = 0x5A5A;
	}
	CHECK("ring", scsp_sound_dsp_ring_take(&ring, RBL_B, TABLE_BYTES), SCSP_SOUND_OK);
	CHECK("ring's place", ring, boundary);
	CHECK("room", SCSP_SOUND_RAM_SIZE - scsp_sound_free_get(), boundary + SCSP_RING_BUFFER_BYTES(RBL_B) + TABLE_BYTES + 2);
	CHECK("table", _words_not(boundary + SCSP_RING_BUFFER_BYTES(RBL_B), TABLE_BYTES + 2, 0), 0);
	CHECK("past the table", SOUND_WORDS(boundary + SCSP_RING_BUFFER_BYTES(RBL_B))[(TABLE_BYTES + 2) / 2], 0x5A5A);

	const scsp_dsp_program_t right = _echo(DELAY_A, GAIN_A, 0);
	scsp_dsp_program_t wrong = right;

	CHECK("no program", scsp_dsp_program_load(NULL, ring), SCSP_SOUND_ERROR_ARGUMENT);
	wrong.coef_count = SCSP_DSP_COEF_MAX + 1;
	CHECK("65 coefficients", scsp_dsp_program_load(&wrong, ring), SCSP_SOUND_ERROR_ARGUMENT);
	wrong = right;
	wrong.madrs_count = SCSP_DSP_MADRS_MAX + 1;
	CHECK("33 addresses", scsp_dsp_program_load(&wrong, ring), SCSP_SOUND_ERROR_ARGUMENT);
	wrong = right;
	wrong.step_count = SCSP_DSP_STEPS_MAX + 1;
	CHECK("129 steps", scsp_dsp_program_load(&wrong, ring), SCSP_SOUND_ERROR_ARGUMENT);
	wrong.step_count = 0;
	CHECK("no steps", scsp_dsp_program_load(&wrong, ring), SCSP_SOUND_ERROR_ARGUMENT);
	wrong = right;
	wrong.coef = NULL;
	CHECK("coefficients NULL", scsp_dsp_program_load(&wrong, ring), SCSP_SOUND_ERROR_ARGUMENT);
	wrong = right;
	wrong.rbl = SCSP_RBL_MAX + 1;
	CHECK("rbl 4", scsp_dsp_program_load(&wrong, ring), SCSP_SOUND_ERROR_ARGUMENT);
	CHECK("off the boundary", scsp_dsp_program_load(&right, ring + 4), SCSP_SOUND_ERROR_ARGUMENT);
	CHECK("past the memory", scsp_dsp_program_load(&right, SCSP_SOUND_RAM_SIZE - 0x2000), SCSP_SOUND_ERROR_ARGUMENT);
	CHECK("no ring", scsp_dsp_program_load(&right, SCSP_DSP_RING_NONE), SCSP_SOUND_ERROR_ARGUMENT);
	/* None of them touched the DSP, stopped since scsp_sound_init(). */
	CHECK("a refusal that wrote", _words_not(0x100000 + DSP_MPRO, 0x400, 0), 0);
	/* The input by -1, to the output: no sound RAM. */
	wrong = right;
	wrong.madrs_count = 0;
	wrong.madrs = NULL;
	wrong.step_count = 1;
	CHECK("a program without a ring", scsp_dsp_program_load(&wrong, SCSP_DSP_RING_NONE), SCSP_SOUND_OK);
	CHECK("its registers", _registers_wrong(&wrong), 0);
	scsp_dsp_stop();

	CHECK("send slot 32", scsp_sound_dsp_send_set(32, 0, 7), SCSP_SOUND_ERROR_ARGUMENT);
	CHECK("send input 16", scsp_sound_dsp_send_set(0, 16, 7), SCSP_SOUND_ERROR_ARGUMENT);
	CHECK("send level 8", scsp_sound_dsp_send_set(0, 0, 8), SCSP_SOUND_ERROR_ARGUMENT);
	CHECK("return output 16", scsp_sound_dsp_return_set(16, 7, 0), SCSP_SOUND_ERROR_ARGUMENT);
	CHECK("return level 8", scsp_sound_dsp_return_set(0, 8, 0), SCSP_SOUND_ERROR_ARGUMENT);
	CHECK("return pan 32", scsp_sound_dsp_return_set(0, 7, 32), SCSP_SOUND_ERROR_ARGUMENT);

	CHECK("send", scsp_sound_dsp_send_set(31, 15, 5), SCSP_SOUND_OK);
	scsp_sound_sync();
	CHECK("the send's word", *REGISTER(SLOT_SEND(31)), (15 << 3) | 5);
	(void)scsp_sound_dsp_send_set(31, 0, 0);
	return ring;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();
}

void
main(void)
{
	printf("start\n");

	const uint32_t ring = _refusals();
	scsp_sound_sample_t sample;

	echo_noise(_noise, SAMPLES, 1);
	CHECK("sample", scsp_sound_sample_load(&sample, _noise, SAMPLES, false), SCSP_SOUND_OK);

	scsp_dsp_program_t echo = _echo(DELAY_A, GAIN_A, 0);

	_load(&echo, ring);
	CHECK("send", scsp_sound_dsp_send_set(SLOT, 0, SCSP_DSP_LEVEL_MAX), SCSP_SOUND_OK);
	/* The BIOS's own sound ends just before: a silence tells them apart. */
	vdp2_tvmd_vblank_in_next_wait(SOUND_FIELDS);
	/* The first sound; the same again, whose key on must leave the send; the other effect; the send at 0; the DSP
	 * stopped, with the send back. */
	_sound(&sample);
	_sound(&sample);
	echo = _echo(DELAY_B, GAIN_B, RBL_B);
	_load(&echo, ring);
	_sound(&sample);
	(void)scsp_sound_dsp_send_set(SLOT, 0, 0);
	_sound(&sample);
	(void)scsp_sound_dsp_send_set(SLOT, 0, SCSP_DSP_LEVEL_MAX);
	scsp_dsp_stop();
	_sound(&sample);

	printf("wrong %lu\nend\n", (unsigned long)_wrong);
	while (true) {
	}
}
