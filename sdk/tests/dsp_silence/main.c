/**
 *    Name:         main.c
 *    Description:  What a DSP program finds when it is loaded (scsp/dsp.h, #1238): an echo that reads its ring as floats,
 *                  with nothing sent to it, over a ring cleared with its silent word and over one cleared with 0000H; and
 *                  TEMP and MEMS after a program takes another's place. sdk/tests/dsp_silence.py listens to the first and
 *                  reads the lines.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The control of the audio is the second case, in the same disc. The control of TEMP and MEMS is the disc
 *    dsp_silence_uncleared, whose loader is a copy that doesn't clear them (CMakeLists.txt).
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include "../dsp_effect/echo.h"

/* dsp_silence.py has the same numbers. The delay is shorter than the ring of RBL 0 (8192 words): what is heard of the
 * cleared ring is its first DELAY samples. */
#define DELAY			4000
#define GAIN_SHIFT		2
/* The steps of echo_words() that write and read the ring. */
#define STEP_RING_WRITE		1
#define STEP_RING_READ		3
#define STEP_WORD_MEMORY	2
#define STEP_WORD_FORMAT	3

#define MARKER_SAMPLES		2000
#define MARKER_SLOT		5
#define MARKER_FIELDS		10
/* The first lap of the echo and more. */
#define LISTEN_FIELDS		40
/* Long enough for the judge to tell the next marker apart. */
#define QUIET_FIELDS		20
#define PAN_LEFT		0x1F
#define PAN_RIGHT		0x0F

#define REGISTER(offset)	((volatile uint16_t *)(0x25B00000UL + (offset)))
#define SOUND_WORDS(address)	((volatile uint16_t *)(0x25A00000UL + (address)))
#define DSP_TEMP		0xC00
#define DSP_TEMP_WORDS		(128 * 2)
#define DSP_MEMS		0xE00
#define DSP_MEMS_WORDS		(32 * 2)
#define DSP_EFREG		0xEC0
/* The loads that look for a word written while the steps go in, and how much each waits more than the one before, so
 * that they meet the DSP's samples at different places. */
#define STRAY_LOADS		200
#define STRAY_STAGGER		7
/* Its low byte too, which is all the first word of each two keeps. */
#define LEFT_OVER		0x5A5A

static int16_t _marker[MARKER_SAMPLES];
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

/* echo.h's echo with the ring's words as floats, not as they are. */
static scsp_dsp_program_t
_float_echo(void)
{
	echo_words(_coef, _madrs, _steps, DELAY, GAIN_SHIFT);
	_steps[(STEP_RING_WRITE * ECHO_STEP_WORDS) + STEP_WORD_FORMAT] &= (uint16_t)~ECHO_NO_FLOAT;
	_steps[(STEP_RING_READ * ECHO_STEP_WORDS) + STEP_WORD_FORMAT] &= (uint16_t)~ECHO_NO_FLOAT;
	return (scsp_dsp_program_t) {
		.coef = _coef, .madrs = _madrs, .steps = _steps,
		.coef_count = ECHO_COEFS, .madrs_count = ECHO_ADDRESSES, .step_count = ECHO_STEPS
	};
}

static void
_silence_checks(void)
{
	scsp_dsp_program_t program = _float_echo();

	CHECK("silence of floats", scsp_dsp_program_ring_silence_get(&program), SCSP_DSP_RING_SILENCE_FLOAT);
	/* The ring read outside itself, TABLE, isn't the ring. */
	_steps[(STEP_RING_READ * ECHO_STEP_WORDS) + STEP_WORD_MEMORY] |= 1 << 15;
	CHECK("silence of a table", scsp_dsp_program_ring_silence_get(&program), 0);
	echo_words(_coef, _madrs, _steps, DELAY, GAIN_SHIFT);
	CHECK("silence of words as they are", scsp_dsp_program_ring_silence_get(&program), 0);
	CHECK("silence of no program", scsp_dsp_program_ring_silence_get(NULL), 0);
}

/* A marker on the right, by which the judge finds the case, and then the program loaded with its return already open on the
 * left: what the DSP makes of the ring is heard from the first sample. */
static void
_listen(const scsp_sound_sample_t *marker, uint32_t ring, uint16_t silence)
{
	static const scsp_sound_play_t play = { .level = 0, .pan = PAN_RIGHT };
	scsp_dsp_program_t program = _float_echo();

	program.ring_silence = silence;
	CHECK("play", scsp_sound_play(MARKER_SLOT, marker, &play), SCSP_SOUND_OK);
	vdp2_tvmd_vblank_in_next_wait(MARKER_FIELDS);
	(void)scsp_sound_dsp_return_set(0, SCSP_DSP_LEVEL_MAX, PAN_LEFT);
	scsp_sound_sync();
	CHECK("load", scsp_dsp_program_load(&program, ring), SCSP_SOUND_OK);
	vdp2_tvmd_vblank_in_next_wait(LISTEN_FIELDS);
	(void)scsp_sound_dsp_return_set(0, 0, 0);
	scsp_sound_sync();
	scsp_dsp_stop();
	vdp2_tvmd_vblank_in_next_wait(QUIET_FIELDS);
}

/* The outputs hold what the program before left in them until a step writes them, and here that is the BIOS's program:
 * -1 in EFREG 0 on the native, heard by an open return while the first program's steps go in (the reason scsp/dsp.h asks
 * for the returns at 0 then). The echo is run once first, so that what _listen() hears is the ring's. */
static void
_outputs_zero(uint32_t ring)
{
	scsp_dsp_program_t program = _float_echo();

	program.ring_silence = SCSP_DSP_RING_SILENCE_FLOAT;
	CHECK("outputs' load", scsp_dsp_program_load(&program, ring), SCSP_SOUND_OK);
	vdp2_tvmd_vblank_in_next_wait(2);
	scsp_dsp_stop();
	CHECK("EFREG 0", *REGISTER(DSP_EFREG), 0);
}

static uint32_t
_left_over(uint32_t offset, uint32_t words)
{
	uint32_t count = 0;

	for (uint32_t i = 0; i < words; i++) {
		count += (REGISTER(offset)[i] != 0) ? 1 : 0;
	}
	return count;
}

/* The echo is loaded and runs, TEMP and MEMS are left full (by the CPU: every word, which no one program writes), and a
 * program of one step that does nothing takes its place. */
static void
_take_over(uint32_t ring)
{
	static const uint16_t nothing[SCSP_DSP_STEP_WORDS];
	const scsp_dsp_program_t first = _float_echo();
	const scsp_dsp_program_t second = { .steps = nothing, .step_count = 1 };

	CHECK("first load", scsp_dsp_program_load(&first, ring), SCSP_SOUND_OK);
	vdp2_tvmd_vblank_in_next_wait(2);
	scsp_dsp_stop();
	for (uint32_t i = 0; i < DSP_TEMP_WORDS; i++) {
		REGISTER(DSP_TEMP)[i] = LEFT_OVER;
	}
	for (uint32_t i = 0; i < DSP_MEMS_WORDS; i++) {
		REGISTER(DSP_MEMS)[i] = LEFT_OVER;
	}
	/* The check must have something to find. */
	CHECK("TEMP filled", _left_over(DSP_TEMP, DSP_TEMP_WORDS), DSP_TEMP_WORDS);
	CHECK("MEMS filled", _left_over(DSP_MEMS, DSP_MEMS_WORDS), DSP_MEMS_WORDS);
	CHECK("second load", scsp_dsp_program_load(&second, SCSP_DSP_RING_NONE), SCSP_SOUND_OK);
	vdp2_tvmd_vblank_in_next_wait(2);
	printf("left over: TEMP %lu, MEMS %lu\n", (unsigned long)_left_over(DSP_TEMP, DSP_TEMP_WORDS),
	    (unsigned long)_left_over(DSP_MEMS, DSP_MEMS_WORDS));
	scsp_dsp_stop();
}

/* The steps are written while the DSP runs: no step may write the ring before it says in what format. The echo writes the
 * words as they are and nothing is sent to it, so every word of the ring stays 0; a zero written as a float would be
 * 6000H, heard an echo later. */
static void
_stray_writes(uint32_t ring)
{
	const scsp_dsp_program_t plain = {
		.coef = _coef, .madrs = _madrs, .steps = _steps,
		.coef_count = ECHO_COEFS, .madrs_count = ECHO_ADDRESSES, .step_count = ECHO_STEPS
	};
	uint32_t strays = 0;

	echo_words(_coef, _madrs, _steps, DELAY, GAIN_SHIFT);
	for (uint32_t i = 0; i < STRAY_LOADS; i++) {
		for (volatile uint32_t wait = 0; wait < (i * STRAY_STAGGER); wait++) {
		}
		CHECK("stray load", scsp_dsp_program_load(&plain, ring), SCSP_SOUND_OK);
		for (uint32_t at = 0; at < (SCSP_RING_BUFFER_BYTES(0) / 2); at++) {
			if (SOUND_WORDS(ring)[at] != 0) {
				strays++;
				break;
			}
		}
	}
	printf("loads that left a word in the ring: %lu of %u\n", (unsigned long)strays, STRAY_LOADS);
	scsp_dsp_stop();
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

	scsp_sound_init();

	uint32_t ring = 0;
	scsp_sound_sample_t marker;

	CHECK("ring", scsp_sound_dsp_ring_take(&ring, 0, 0), SCSP_SOUND_OK);
	echo_noise(_marker, MARKER_SAMPLES, 1);
	CHECK("marker", scsp_sound_sample_load(&marker, _marker, MARKER_SAMPLES, false), SCSP_SOUND_OK);
	_silence_checks();
	_outputs_zero(ring);

	/* The BIOS's own sound ends before the first marker. */
	vdp2_tvmd_vblank_in_next_wait(LISTEN_FIELDS + QUIET_FIELDS);
	_listen(&marker, ring, SCSP_DSP_RING_SILENCE_FLOAT);
	/* What the program left in the ring is silence: nothing was sent to it. */
	uint32_t not_silent = 0;

	for (uint32_t i = 0; i < (SCSP_RING_BUFFER_BYTES(0) / 2); i++) {
		not_silent += (SOUND_WORDS(ring)[i] != SCSP_DSP_RING_SILENCE_FLOAT) ? 1 : 0;
	}
	CHECK("ring's words not silent", not_silent, 0);
	_listen(&marker, ring, 0);
	_take_over(ring);
	_stray_writes(ring);

	printf("wrong %lu\nend\n", (unsigned long)_wrong);
	while (true) {
	}
}
