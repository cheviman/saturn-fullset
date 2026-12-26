/**
 *    Name:         main.c
 *    Description:  Several slots started at the same sample (#1064): a known wave split in two halves, its even samples and
 *                  its odd ones, played on two slots with scsp_sound_play_together(): one a side, both at the centre, over
 *                  slots that play, one of them a long sample, and then the most slots one call starts. What the calls
 *                  return goes out on the master's SCI, and the sound is sdk/tests/sound_together.py's to read.
 *                  SOUND_TOGETHER_APART plays the same parts with a scsp_sound_play() each, as a program had to.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines on the SCI, numbers decimal: "load <errors> 0", "arguments <errors that must be -2> <commands queued by
 *    them>", "steps <errors in the steps> 0", "full <the first group's error> <the second's, with no room>", "done".
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

// sound_together.py has the same numbers. The wave is noise, so it is like itself at no place but its own.
#define WAVE_SAMPLES	2048U
#define WAVE_SEED	1064U
#define OTHER_SEED	385U
#define STEP_FRAMES	12U

// A sample longer than a slot reaches: the even half and then silence.
#define LONG_SAMPLES	(SCSP_SOUND_SAMPLES_MAX + 4096U)

#define PAN_CENTRE	0x00
#define PAN_LEFT	0x1F
#define PAN_RIGHT	0x0F

// TL 48 is 18 dB down, an eighth (ST-077-R2 p. 72): the most slots at once don't pass 16 bits.
#define MOST_LEVEL	48

static int16_t _wave[WAVE_SAMPLES] __aligned(4);
static int16_t _even[WAVE_SAMPLES] __aligned(4);
static int16_t _odd[WAVE_SAMPLES] __aligned(4);
static int16_t _other[WAVE_SAMPLES] __aligned(4);
static int16_t _silence[WAVE_SAMPLES] __aligned(4);
static scsp_sound_sample_t _wave_sample;
static scsp_sound_sample_t _even_sample;
static scsp_sound_sample_t _odd_sample;
static scsp_sound_sample_t _other_sample;
static scsp_sound_sample_t _long_sample;
static scsp_sound_part_t _most[SCSP_SOUND_TOGETHER_MAX + 1];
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
_noise(int16_t *to, uint32_t seed)
{
	for (uint32_t i = 0; i < WAVE_SAMPLES; i++) {
		seed = (seed * 1103515245U) + 12345U;
		to[i] = (int16_t)((int32_t)((seed >> 16) & 0x3FFF) - 0x2000);
	}
}

static int32_t
_group(const scsp_sound_part_t *parts, uint32_t count)
{
#ifdef SOUND_TOGETHER_APART
	int32_t error = SCSP_SOUND_OK;

	for (uint32_t i = 0; i < count && error == SCSP_SOUND_OK; i++) {
		error = scsp_sound_play(parts[i].slot, parts[i].sample, &parts[i].play);
	}
	return error;
#else
	return scsp_sound_play_together(parts, count);
#endif
}

static void
_step(const scsp_sound_sample_t *first, uint8_t first_pan, const scsp_sound_sample_t *second, uint8_t second_pan)
{
	const scsp_sound_part_t parts[2] = {
		{ .slot = 4, .sample = first, .play = { .pan = first_pan } },
		{ .slot = 9, .sample = second, .play = { .pan = second_pan } }
	};

	_errors += (_group(parts, 2) != SCSP_SOUND_OK);
	_frames(STEP_FRAMES);
}

static void
_line(const char *name, int32_t a, int32_t b)
{
	char line[48];

	snprintf(line, sizeof(line), "%s %ld %ld\n", name, (long)a, (long)b);
	printf("%s", line);
}

static uint32_t
_load(void)
{
	uint32_t errors = 0;

	errors += (scsp_sound_sample_load(&_wave_sample, _wave, WAVE_SAMPLES, false) != SCSP_SOUND_OK);
	errors += (scsp_sound_sample_load(&_even_sample, _even, WAVE_SAMPLES, false) != SCSP_SOUND_OK);
	errors += (scsp_sound_sample_load(&_odd_sample, _odd, WAVE_SAMPLES, false) != SCSP_SOUND_OK);
	errors += (scsp_sound_sample_load(&_other_sample, _other, WAVE_SAMPLES, false) != SCSP_SOUND_OK);
	errors += (scsp_sound_sample_take(&_long_sample, LONG_SAMPLES, false) != SCSP_SOUND_OK);
	for (uint32_t at = 0; at < LONG_SAMPLES; at += WAVE_SAMPLES) {
		errors += (scsp_sound_sample_write(&_long_sample, at, (at == 0) ? _even : _silence, WAVE_SAMPLES) !=
		    SCSP_SOUND_OK);
	}
	return errors;
}

// What scsp_sound_play_together() refuses, and that none of it goes in the queue.
static void
_arguments(void)
{
	const scsp_sound_part_t good = { .slot = 0, .sample = &_wave_sample };
	const scsp_sound_part_t slot[2] = { good, { .slot = 32, .sample = &_wave_sample } };
	const scsp_sound_part_t twice[2] = { good, good };
	const scsp_sound_part_t none[2] = { good, { .slot = 1, .sample = NULL } };
	const scsp_sound_part_t pan[2] = { good, { .slot = 1, .sample = &_wave_sample, .play = { .pan = 32 } } };
	const scsp_sound_part_t one_ring[2] = {
		{ .slot = 0, .sample = &_long_sample }, { .slot = 1, .sample = &_long_sample }
	};
	uint32_t refused = 0;

	scsp_sound_sync();
	const uint16_t before = scsp_sound_done_get();

	refused += (scsp_sound_play_together(slot, 2) == SCSP_SOUND_ERROR_ARGUMENT);
	refused += (scsp_sound_play_together(twice, 2) == SCSP_SOUND_ERROR_ARGUMENT);
	refused += (scsp_sound_play_together(none, 2) == SCSP_SOUND_ERROR_ARGUMENT);
	refused += (scsp_sound_play_together(pan, 2) == SCSP_SOUND_ERROR_ARGUMENT);
	refused += (scsp_sound_play_together(one_ring, 2) == SCSP_SOUND_ERROR_ARGUMENT);
	refused += (scsp_sound_play_together(NULL, 2) == SCSP_SOUND_ERROR_ARGUMENT);
	refused += (scsp_sound_play_together(&good, 0) == SCSP_SOUND_ERROR_ARGUMENT);
	refused += (scsp_sound_play_together(_most, SCSP_SOUND_TOGETHER_MAX + 1) == SCSP_SOUND_ERROR_ARGUMENT);
	scsp_sound_sync();
	_frames(1);
	_line("arguments", (int32_t)refused, (int32_t)(uint16_t)(scsp_sound_done_get() - before));
}

int
main(void)
{
	_noise(_wave, WAVE_SEED);
	_noise(_other, OTHER_SEED);
	for (uint32_t i = 0; i < WAVE_SAMPLES; i++) {
		if ((i & 1) == 0) {
			_even[i] = _wave[i];
		} else {
			_odd[i] = _wave[i];
		}
	}
	for (uint32_t i = 0; i <= SCSP_SOUND_TOGETHER_MAX; i++) {
		_most[i] = (scsp_sound_part_t){
			.slot = (uint8_t)(i * 2), .sample = &_wave_sample, .play = { .level = MOST_LEVEL }
		};
	}

	scsp_sound_init();
	_line("load", (int32_t)_load(), 0);
	_arguments();

	// A half a side, and the two at the centre
	_step(&_even_sample, PAN_LEFT, &_odd_sample, PAN_RIGHT);
	_step(&_even_sample, PAN_CENTRE, &_odd_sample, PAN_CENTRE);

	// Over two slots that play: the second is keyed off after the first has been given its half
	{
		const scsp_sound_play_t left = { .pan = PAN_LEFT, .loop = true };
		const scsp_sound_play_t right = { .pan = PAN_RIGHT, .loop = true };

		_errors += (scsp_sound_play(4, &_other_sample, &left) != SCSP_SOUND_OK);
		_errors += (scsp_sound_play(9, &_other_sample, &right) != SCSP_SOUND_OK);
		_frames(STEP_FRAMES);
	}
	_step(&_even_sample, PAN_LEFT, &_odd_sample, PAN_RIGHT);

	// The even half as the start of a long sample, which plays through its ring
	_step(&_long_sample, PAN_LEFT, &_odd_sample, PAN_RIGHT);
	(void)scsp_sound_stop(4);
	(void)scsp_sound_stop(9);
	_frames(STEP_FRAMES);

	// The most slots, and again at once: there is no room for them
	{
		scsp_sound_sync();
		const int32_t first = _group(_most, SCSP_SOUND_TOGETHER_MAX);
		const int32_t second = _group(_most, SCSP_SOUND_TOGETHER_MAX);

		_frames(STEP_FRAMES);
		_line("steps", (int32_t)_errors, 0);
		_line("full", first, second);
	}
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
