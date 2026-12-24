/**
 *    Name:         main.c
 *    Description:  A slot's pitch changed while it plays (#999): a sine on slot 0, its pitch moved by steps and slid
 *                  every frame, its level with it, and then the 32 slots' pitches in one call. What the calls return
 *                  goes out on the master's SCI, and the sound and the slots' registers are sdk/tests/sound_pitch.py's
 *                  to read. SOUND_PITCH_REPLAY plays the sample again at each pitch instead, as a program had to.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines on the SCI, numbers decimal: "load <error>", "arguments <errors that must be -2>", "steps <errors
 *    in the steps>", "all <the 32's error> <too many's error>", "done".
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

// The sample: SINE_LOOPS periods of SINE_PERIOD samples and one more, the loop's first again. sound_pitch.py has the
// same numbers.
#define SINE_PERIOD	64U
#define SINE_LOOPS	16U
#define SINE_SAMPLES	((SINE_PERIOD * SINE_LOOPS) + 1)
#define SINE_PEAK	16000

// The frames of each step, and of the slide in its place, a new pitch each.
#define STEP_FRAMES	30U
#define SLIDE_FNS	16U

// More changes than the queue's 15 commands carry.
#define TOO_MANY	((15U * SCSP_SOUND_CHANGES_MAX) + 1)

static int16_t _sine[SINE_SAMPLES] __aligned(4);
static scsp_sound_sample_t _sample;
static scsp_sound_change_t _changes[TOO_MANY];
static uint32_t _errors;

static void
_frames(uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

static void
_play(int8_t oct, uint16_t fns, uint8_t level)
{
	const scsp_sound_play_t play = { .oct = oct, .fns = fns, .level = level, .pan = 0, .loop = true, .loop_start = 0 };

	if (scsp_sound_play(0, &_sample, &play) != SCSP_SOUND_OK) {
		_errors++;
	}
}

static void
_pitch(int8_t oct, uint16_t fns)
{
#ifdef SOUND_PITCH_REPLAY
	_play(oct, fns, 0);
#else
	if (scsp_sound_pitch_set(0, oct, fns) != SCSP_SOUND_OK) {
		_errors++;
	}
#endif
}

static void
_line(const char *name, int32_t a, int32_t b)
{
	char line[48];

	snprintf(line, sizeof(line), "%s %ld %ld\n", name, (long)a, (long)b);
	printf("%s", line);
}

int
main(void)
{
	for (uint32_t i = 0; i < SINE_SAMPLES; i++) {
		_sine[i] = (int16_t)fix16_int32_to(fix16_mul(FIX16(SINE_PEAK),
		    fix16_sin((angle_t)((i % SINE_PERIOD) * (0x10000U / SINE_PERIOD)))));
	}

	scsp_sound_init();
	_line("load", scsp_sound_sample_load(&_sample, _sine, SINE_SAMPLES, false), 0);

	uint32_t refused = 0;
	const scsp_sound_change_t nothing = { .slot = 0 };
	const scsp_sound_change_t pan = { .slot = 0, .place = true, .pan = 32 };

	refused += (scsp_sound_pitch_set(32, 0, 0) == SCSP_SOUND_ERROR_ARGUMENT);
	refused += (scsp_sound_pitch_set(0, 8, 0) == SCSP_SOUND_ERROR_ARGUMENT);
	refused += (scsp_sound_pitch_set(0, 0, 1024) == SCSP_SOUND_ERROR_ARGUMENT);
	refused += (scsp_sound_changes_set(&nothing, 1) == SCSP_SOUND_ERROR_ARGUMENT);
	refused += (scsp_sound_changes_set(&pan, 1) == SCSP_SOUND_ERROR_ARGUMENT);
	refused += (scsp_sound_changes_set(&pan, 0) == SCSP_SOUND_ERROR_ARGUMENT);
	_line("arguments", (int32_t)refused, 0);

	// The steps: the sample's own rate, 3/2 of it, a slide from there up to 2 less a bit, 2 and 1/2, and 1/2 at 6 dB
	// down
	_play(0, 0, 0);
	_frames(STEP_FRAMES);
	_pitch(0, 512);
	_frames(STEP_FRAMES);
	for (uint32_t i = 0; i < STEP_FRAMES; i++) {
		_pitch(0, (uint16_t)(512 + (i * SLIDE_FNS)));
		_frames(1);
	}
	_pitch(1, 0);
	_frames(STEP_FRAMES);
	_pitch(-1, 0);
	_frames(STEP_FRAMES);
	{
		const scsp_sound_change_t both = {
			.slot = 0, .pitch = true, .oct = 0, .fns = 0, .place = true, .level = 16, .pan = 0
		};

#ifdef SOUND_PITCH_REPLAY
		_play(both.oct, both.fns, both.level);
#else
		_errors += (scsp_sound_changes_set(&both, 1) != SCSP_SOUND_OK);
#endif
	}
	_frames(STEP_FRAMES);
	_line("steps", (int32_t)_errors, 0);
	(void)scsp_sound_stop(0);
	_frames(2);
	scsp_sound_sync();

	// The 32 slots at once, none of them playing: each its own pitch, which stays in its register
	for (uint32_t i = 0; i < TOO_MANY; i++) {
		_changes[i] = (scsp_sound_change_t){
			.slot = (uint8_t)(i % 32), .pitch = true, .oct = (int8_t)((int32_t)(i % 16) - 8),
			.fns = (uint16_t)((i % 32) * 33)
		};
	}
	const int32_t many = scsp_sound_changes_set(_changes, TOO_MANY);
	const int32_t all = scsp_sound_changes_set(_changes, 32);

	scsp_sound_sync();
	_line("all", all, many);
	_frames(4);
	printf("done\n");

	while (true) {
		_frames(1);
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 3, 7));
	vdp2_tvmd_display_set();
}
