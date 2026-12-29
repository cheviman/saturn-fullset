/**
 *    Name:         samples.c
 *    Description:  Sounds kept as samples in codec_qoa_pool (#1169, codec/qoa_pool.h): one channel and two, whole, from
 *                  a sample on, in a loop, evicted and played again, beside a QOA sound, and one of the other width.
 *                  The slave decodes and there are begins, so a job for a sound that is samples would show. Each time
 *                  the sound's room in sound RAM is read back and held to its source; what differs goes out on the
 *                  master's SCI, with what a play and an update take of it beside a QOA sound's. qoa_pool_samples is a
 *                  pool of 16 bits and qoa_pool_samples_pcm8b one of 8. sdk/tests/qoa_pool.py reads it.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines on the SCI, numbers decimal, are "<name> <number> <number>": qoa_pool.py says what each must be. A
 *    sound's line has the samples of its room that aren't its source's, and the ones not written yet.
 */

#include <janus.h>

#include <codec/qoa_pool.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "snd_c.h"
#include "snd_fill.h"

#ifndef QOA_POOL_PCM8B
#define QOA_POOL_PCM8B		0
#endif

#if QOA_POOL_PCM8B
typedef int8_t sample_t;
#else
typedef int16_t sample_t;
#endif

// Sound RAM as the SH-2 reaches it, cache-through (SCU User's Manual, Figure 1.5).
#define SOUND_RAM(x)		(0x25A00000UL + (x))

#define POOL_SAMPLES		(72 * 1024)
#define SOUNDS			16
#define SLICES			160
#define BEGINS			4
#define RATE			44100

#define MONO_SAMPLES		20000
#define SIDES_SAMPLES		12001
#define LOOP_SAMPLES		3001
#define LOOP_START		1000
// An odd one: the room's first sample is the slice before it, and the slot's an odd byte in 8 bits.
#define FROM_SAMPLE		7777
#define LOOP_FROM		2001

#define FRAMES_WHOLE		45
#define FRAMES_FILL		100
#define COST_UPDATES		12

CODEC_QOA_POOL_DEFINE(_pool, POOL_SAMPLES, SOUNDS, SLICES, CPU_JOB_SLAVE);
static codec_qoa_pool_begin_t _begins[BEGINS] __aligned(16);

static sample_t _mono[MONO_SAMPLES] __aligned(4);
static sample_t _left[SIDES_SAMPLES] __aligned(4);
static sample_t _right[SIDES_SAMPLES] __aligned(4);
static sample_t _round[LOOP_SAMPLES] __aligned(4);
static int16_t _other[4] __aligned(4);

static const codec_qoa_pool_samples_t _sound_mono =
    CODEC_QOA_POOL_SAMPLES(_mono, NULL, MONO_SAMPLES, QOA_POOL_PCM8B);
static const codec_qoa_pool_samples_t _sound_sides =
    CODEC_QOA_POOL_SAMPLES(_left, _right, SIDES_SAMPLES, QOA_POOL_PCM8B);
static const codec_qoa_pool_samples_t _sound_loop =
    CODEC_QOA_POOL_SAMPLES(_round, NULL, LOOP_SAMPLES, QOA_POOL_PCM8B);
// Of the width that isn't the pool's.
static const codec_qoa_pool_samples_t _sound_other = CODEC_QOA_POOL_SAMPLES(_other, NULL, 4, !QOA_POOL_PCM8B);

static void
_line(const char *name, int32_t a, int32_t b)
{
	char line[64];

	snprintf(line, sizeof(line), "%s %ld %ld\n", name, (long)a, (long)b);
	printf("%s", line);
}

// Noise, so that a sample in the wrong place is another one (a linear congruential generator, its high bits).
static void
_fill(sample_t *samples, uint32_t count, uint32_t *seed)
{
	for (uint32_t i = 0; i < count; i++) {
		*seed = *seed * 1664525UL + 1013904223UL;
		samples[i] = (sample_t)(*seed >> (32 - 8 * sizeof(sample_t)));
	}
}

static void
_frames(uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		codec_qoa_pool_update(&_pool);
		vdp2_sync();
		vdp2_sync_wait();
	}
}

static scsp_sound_play_t
_play_at(void)
{
	scsp_sound_play_t play = { .level = 0 };

	codec_qoa_pool_pitch_get(RATE, &play);
	return play;
}

static int32_t
_play(uint8_t slot, const codec_qoa_pool_samples_t *source, const scsp_sound_play_t *play, uint32_t from)
{
	return codec_qoa_pool_play_from(&_pool, slot, source, sizeof(*source), play, from);
}

// A sample of the sound RAM, at a byte address of it: in 8 bits, its byte of the word (the high one first).
static sample_t
_ram(uint32_t address)
{
#if QOA_POOL_PCM8B
	const uint16_t word = *(volatile uint16_t *)SOUND_RAM(address & ~(uint32_t)1);

	return (sample_t)((address & 1) != 0 ? word & 0xFF : word >> 8);
#else
	return *(volatile int16_t *)SOUND_RAM(address);
#endif
}

// The written samples of a sound's room that aren't the source's, each expected from shift samples further on: 0 but for
// the control.
static uint32_t
_wrong(const codec_qoa_pool_sound_t *sound, const codec_qoa_pool_samples_t *source, uint32_t shift)
{
	const uint32_t align = 4 / sizeof(sample_t);
	const uint32_t room = (sound->samples + align - 1) & ~(align - 1);
	uint32_t wrong = 0;

	for (uint32_t c = 0; c < sound->channels; c++) {
		const sample_t * const data = (c == 0) ? source->data : source->right;

		for (uint32_t i = 0; i + shift < sound->written; i++) {
			const uint32_t at = (i < sound->turn) ? sound->first + i : sound->back + (i - sound->turn);
			const uint32_t address = _pool.address + (sound->at + c * room + i) * sizeof(sample_t);

			wrong += (_ram(address) != data[at + shift]);
		}
	}
	return wrong;
}

static void
_held(const char *name, const codec_qoa_pool_sound_t *sound, const codec_qoa_pool_samples_t *source)
{
	if (sound == NULL) {
		_line(name, -1, -1);
		return;
	}
	_line(name, (int32_t)_wrong(sound, source, 0), (int32_t)(sound->samples - sound->written));
}

// The beginnings that are out, and whether the slot waits: a sound that is samples has neither.
static void
_begins_out(const char *name, uint8_t slot)
{
	int32_t out = 0;

	for (uint32_t i = 0; i < BEGINS; i++) {
		out += (_begins[i].sound != NULL);
	}
	_line(name, out, _pool.voices[slot].waiting);
}

static void
_steps(void)
{
	const scsp_sound_play_t play = _play_at();
	scsp_sound_play_t loop = play;
	const codec_qoa_pool_sound_t *sound;
	int32_t errors = 0;

	loop.loop = true;
	loop.loop_start = LOOP_START;

	errors += _play(4, &_sound_mono, &play, 0);
	_begins_out("begins", 4);
	sound = _pool.voices[4].sound;
	_frames(FRAMES_WHOLE);
	_held("whole", sound, &_sound_mono);
	// The control: the same room beside the source a sample on has to differ.
	_line("control", (sound != NULL) ? (int32_t)_wrong(sound, &_sound_mono, 1) : 0, 0);

	errors += _play(12, &_sound_sides, &play, 0);
	sound = _pool.voices[12].sound;
	_frames(FRAMES_WHOLE);
	_held("sides", sound, &_sound_sides);

	(void)codec_qoa_pool_forget(&_pool, NULL);
	_frames(12);
	errors += _play(4, &_sound_mono, &play, FROM_SAMPLE);
	sound = _pool.voices[4].sound;
	_frames(FRAMES_WHOLE);
	_held("from", sound, &_sound_mono);

	// A loop from its beginning, and one entered past its start, which the room keeps turned
	errors += _play(4, &_sound_loop, &loop, 0);
	sound = _pool.voices[4].sound;
	_frames(10);
	_held("loop", sound, &_sound_loop);
	errors += codec_qoa_pool_stop(&_pool, 4);
	_frames(12);
	errors += _play(4, &_sound_loop, &loop, LOOP_FROM);
	sound = _pool.voices[4].sound;
	_frames(10);
	_held("turned", sound, &_sound_loop);
	errors += codec_qoa_pool_stop(&_pool, 4);
	_frames(12);

	// Out of the pool by a QOA sound that takes most of it, and back
	{
		const codec_qoa_pool_play_t fill = { .slot = 4, .file = snd_fill, .size = SND_FILL_SIZE, .play = play };

		(void)codec_qoa_pool_forget(&_pool, NULL);
		_frames(12);
		errors += _play(4, &_sound_mono, &play, 0);
		_frames(FRAMES_WHOLE);

		errors += codec_qoa_pool_play_together(&_pool, &fill, 1);
		_frames(FRAMES_FILL);

		const uint32_t copied = _pool.stats.decoded;

		errors += _play(4, &_sound_mono, &play, 0);
		sound = _pool.voices[4].sound;
		_frames(FRAMES_WHOLE);
		_line("evicted", (int32_t)(_pool.stats.decoded - copied), 0);
		_held("again", sound, &_sound_mono);
	}

	// Beside a QOA sound, which waits for its job: they start together
	{
		const codec_qoa_pool_play_t two[2] = {
			{ .slot = 4, .file = &_sound_mono, .size = sizeof(_sound_mono), .play = play },
			{ .slot = 5, .file = snd_c, .size = SND_C_SIZE, .play = play }
		};

		(void)codec_qoa_pool_forget(&_pool, NULL);
		_frames(12);
		errors += codec_qoa_pool_play_together(&_pool, two, 2);
		sound = _pool.voices[4].sound;
		_frames(FRAMES_WHOLE);
		_held("mixed", sound, &_sound_mono);
	}

	_line("width", _play(6, &_sound_other, &play, 0), codec_qoa_pool_playing(&_pool, 6));
	_line("steps", errors, (int32_t)_pool.stats.late);
}

static uint32_t
_us(uint32_t since)
{
	return cpu_perf_ticks_us(cpu_perf_count_get() - since, cpu_frt_clock_div_get(), cpu_perf_clock_get());
}

// What the master takes for a play, and for the updates after it, the mean and the longest, in us.
static void
_cost(const char *play_name, const char *update_name, const void *file, uint32_t size)
{
	const scsp_sound_play_t play = _play_at();
	uint32_t sum = 0;
	uint32_t max = 0;

	(void)codec_qoa_pool_forget(&_pool, NULL);
	_frames(12);

	const uint32_t start = cpu_perf_count_get();

	(void)codec_qoa_pool_play(&_pool, 4, file, size, &play);

	const uint32_t call = _us(start);

	for (uint32_t i = 0; i < COST_UPDATES; i++) {
		vdp2_sync();
		vdp2_sync_wait();

		const uint32_t before = cpu_perf_count_get();

		codec_qoa_pool_update(&_pool);

		const uint32_t us = _us(before);

		sum += us;
		max = (us > max) ? us : max;
	}
	_line(play_name, (int32_t)call, 0);
	_line(update_name, (int32_t)(sum / COST_UPDATES), (int32_t)max);
}

int
main(void)
{
	uint32_t seed = 1169;

	scsp_sound_init();
	cpu_perf_init();

	_fill(_mono, MONO_SAMPLES, &seed);
	_fill(_left, SIDES_SAMPLES, &seed);
	_fill(_right, SIDES_SAMPLES, &seed);
	_fill(_round, LOOP_SAMPLES, &seed);

	_pool.config.pcm8b = QOA_POOL_PCM8B;
	_pool.config.begins = _begins;
	_pool.config.begins_max = BEGINS;
	_line("init", codec_qoa_pool_init(&_pool), 0);

	_steps();
	_cost("cost_play_samples", "cost_update_samples", &_sound_mono, sizeof(_sound_mono));
	_cost("cost_play_qoa", "cost_update_qoa", snd_c, SND_C_SIZE);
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
