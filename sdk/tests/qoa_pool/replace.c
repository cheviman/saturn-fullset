/**
 *    Name:         replace.c
 *    Description:  A sound played in the place of the one a slot plays (#1175, codec_qoa_pool_replace()): one that only
 *                  fits in the room of the one it stops, one with room elsewhere, one from a sample on, one that is
 *                  samples, a slot of two channels, a sound the program stopped itself besides, and one with nothing to
 *                  make way; and a sound of two channels that loses one of its slots, whose other has to fall silent with no
 *                  key off too many (#1194). What the calls return and how long they take goes out on the master's SCI, and the sound is
 *                  sdk/tests/qoa_pool.py's to read. The discs decode on the master or by the slave's jobs, with the pool
 *                  in 16 or 8 bits, and with the beginnings left to jobs.
 *    Version:      0.2.2
 *    Created:      29-12-2026
 *    Modified:     29-12-2026 (0.2.2: with beginnings, the old sound heard long enough to fit the gain to, #1175);
 *                  29-12-2026 (0.2.1: the beginnings only in the disc that gives them to the pool);
 *                  29-12-2026 (0.2.0: two channels that lose a slot, #1194);
 *                  29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines on the SCI, numbers decimal, are "<name> <number> <number>": qoa_pool.py says what each must be.
 */

#include <janus.h>

#include <codec/qoa_pool.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "snd_b.h"
#include "snd_d.h"
#include "snd_fill.h"
#include "snd_long.h"
#include "snd_sides.h"

#ifndef QOA_POOL_CPUS
#define QOA_POOL_CPUS		CPU_JOB_MASTER
#endif
#ifndef QOA_POOL_PCM8B
#define QOA_POOL_PCM8B		0
#endif
#ifndef QOA_POOL_BEGINS
#define QOA_POOL_BEGINS		0
#endif

#if QOA_POOL_PCM8B
typedef int8_t sample_t;
#else
typedef int16_t sample_t;
#endif

// FILL doesn't fit with LONG, with SIDES nor with the samples: each has to take its room.
#define POOL_SAMPLES		(64 * 1024)
#define SOUNDS			16
#define SLICES			160
#define BEGINS			4
#define RATE			44100
#define RAW_SAMPLES		40000
#define FROM_SAMPLE		30000

#define PAN_LEFT		0x1F
#define PAN_RIGHT		0x0F

// A sound is stopped or replaced this many frames after the call that plays it, and heard for HEARD_FRAMES after that.
// qoa_pool.py fits the slot's gain to the first 4,096 outputs of the first one, and with beginnings left to jobs it
// starts up to 3 frames after the call: 6 frames left it 2,947 outputs there, and the fit took in the next sound.
#define OLD_FRAMES		(QOA_POOL_BEGINS ? 9 : 6)
#define HEARD_FRAMES		20
// The silence after each step, which tells one from the next, and the room's 100 ms over.
#define GAP_FRAMES		16

CODEC_QOA_POOL_DEFINE(_pool, POOL_SAMPLES, SOUNDS, SLICES, QOA_POOL_CPUS);
#if QOA_POOL_BEGINS
static codec_qoa_pool_begin_t _begins[BEGINS] __aligned(16);
#endif

static sample_t _raw[RAW_SAMPLES] __aligned(4);
static const codec_qoa_pool_samples_t _sound_raw = CODEC_QOA_POOL_SAMPLES(_raw, NULL, RAW_SAMPLES, QOA_POOL_PCM8B);

static void
_line(const char *name, int32_t a, int32_t b)
{
	char line[64];

	snprintf(line, sizeof(line), "%s %ld %ld\n", name, (long)a, (long)b);
	printf("%s", line);
}

static uint32_t
_us(uint32_t since)
{
	return cpu_perf_ticks_us(cpu_perf_count_get() - since, cpu_frt_clock_div_get(), cpu_perf_clock_get());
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

static codec_qoa_pool_play_t
_sound(uint8_t slot, const void *file, uint32_t size, uint32_t rate, uint8_t pan)
{
	codec_qoa_pool_play_t one = { .slot = slot, .file = file, .size = size, .play = { .pan = pan } };

	codec_qoa_pool_pitch_get(rate, &one.play);
	return one;
}

static int32_t
_play(const codec_qoa_pool_play_t *one)
{
	return codec_qoa_pool_play_together(&_pool, one, 1);
}

// The call, and the time until the slot is keyed on: the call's, and with beginnings the updates' until the one that
// starts it.
static void
_replace(const char *name, const codec_qoa_pool_play_t *one)
{
	const uint32_t start = cpu_perf_count_get();
	const int32_t result = codec_qoa_pool_replace(&_pool, one);

	while (result == CODEC_QOA_POOL_OK && _pool.voices[one->slot].waiting) {
		_frames(1);
	}
	scsp_sound_sync();
	_line(name, result, (int32_t)_us(start));
}

// The end of a step: what plays is stopped, and the pool emptied for the next.
static void
_end(void)
{
	(void)codec_qoa_pool_forget(&_pool, NULL);
	_frames(GAP_FRAMES);
}

// The steps qoa_pool.py listens to, in its order.
static void
_heard(void)
{
	const codec_qoa_pool_play_t fill = _sound(4, snd_fill, SND_FILL_SIZE, SND_FILL_RATE, PAN_LEFT);
	const codec_qoa_pool_play_t longer = _sound(4, snd_long, SND_LONG_SIZE, SND_LONG_RATE, PAN_LEFT);

	// One that only fits in the room of the one it stops
	(void)_play(&fill);
	_frames(OLD_FRAMES);
	{
		const uint32_t no_room = _pool.stats.no_room;

		_replace("replace", &longer);
		_line("refused", (int32_t)(_pool.stats.no_room - no_room), 0);
	}
	_frames(HEARD_FRAMES);
	_end();

	// One with room elsewhere: the play alone, the old one cut and not waited for
	{
		const codec_qoa_pool_play_t d = _sound(4, snd_d, SND_D_SIZE, SND_D_RATE, PAN_LEFT);
		const codec_qoa_pool_play_t b = _sound(4, snd_b, SND_B_SIZE, SND_B_RATE, PAN_LEFT);

		(void)_play(&d);
		_frames(OLD_FRAMES);
		_replace("elsewhere", &b);
		_frames(HEARD_FRAMES);
		_end();
	}

	// From a sample on
	{
		codec_qoa_pool_play_t from = fill;

		from.from = FROM_SAMPLE;
		(void)_play(&longer);
		_frames(OLD_FRAMES);
		_replace("from", &from);
		_frames(HEARD_FRAMES);
		_end();
	}

	// One that is samples
	{
		const codec_qoa_pool_play_t raw = _sound(4, &_sound_raw, sizeof(_sound_raw), RATE, PAN_LEFT);

		(void)_play(&fill);
		_frames(OLD_FRAMES);
		_replace("samples", &raw);
		_frames(HEARD_FRAMES);
		_end();
	}
}

// A sound of two channels, looped, that loses one of its slots (#1194): to a sound of one on its first, on its second, and
// to one of the program's own, not the pool's. Each time another sound then takes the pool's room.
static void
_channels(void)
{
	static int16_t silence[64] __aligned(4);
	codec_qoa_pool_play_t sides = _sound(4, snd_sides, SND_SIDES_SIZE, SND_SIDES_RATE, 0);
	const codec_qoa_pool_play_t b = _sound(4, snd_b, SND_B_SIZE, SND_B_RATE, PAN_LEFT);
	const codec_qoa_pool_play_t d = _sound(5, snd_d, SND_D_SIZE, SND_D_RATE, PAN_RIGHT);
	const codec_qoa_pool_play_t fill_left = _sound(6, snd_fill, SND_FILL_SIZE, SND_FILL_RATE, PAN_LEFT);
	const codec_qoa_pool_play_t fill_right = _sound(6, snd_fill, SND_FILL_SIZE, SND_FILL_RATE, PAN_RIGHT);
	scsp_sound_sample_t own;

	sides.play.loop = true;

	(void)_play(&sides);
	_frames(OLD_FRAMES);
	(void)_play(&b);
	_frames(30);
	(void)_play(&fill_left);
	_frames(10);
	_end();

	(void)_play(&sides);
	_frames(OLD_FRAMES);
	(void)_play(&d);
	_frames(20);
	(void)_play(&fill_right);
	_frames(10);
	_end();

	(void)scsp_sound_sample_load(&own, silence, sizeof(silence) / sizeof(silence[0]), false);
	(void)_play(&sides);
	_frames(OLD_FRAMES);
	(void)scsp_sound_play(4, &own, &b.play);
	_frames(1);
	_line("own", codec_qoa_pool_playing(&_pool, 4), codec_qoa_pool_playing(&_pool, 5));
	_frames(8);
	(void)_play(&fill_left);
	_frames(10);
	_end();
}

// The commands the driver takes for a play, until its slot is keyed on.
static int32_t
_commands(const codec_qoa_pool_play_t *one)
{
	scsp_sound_sync();

	const uint16_t done = scsp_sound_done_get();

	(void)_play(one);
	while (_pool.voices[one->slot].waiting) {
		_frames(1);
	}
	scsp_sound_sync();
	return (uint16_t)(scsp_sound_done_get() - done);
}

// Over two channels, what a play queues beyond what it queues over silent slots: none for another two on the same two
// slots, a key off for one that takes one of them. The sounds are in the pool from before, so nothing waits for a
// beginning but in "over_waiting".
static void
_key_offs(void)
{
	codec_qoa_pool_play_t sides = _sound(4, snd_sides, SND_SIDES_SIZE, SND_SIDES_RATE, 0);
	codec_qoa_pool_play_t first = _sound(4, snd_d, SND_D_SIZE, SND_D_RATE, PAN_LEFT);
	codec_qoa_pool_play_t second = first;

	sides.play.loop = true;
	second.slot = 5;

	(void)_play(&sides);
	{
		const codec_qoa_pool_play_t preload = _sound(10, snd_d, SND_D_SIZE, SND_D_RATE, PAN_LEFT);

		(void)_play(&preload);
	}
	_frames(30);
	(void)codec_qoa_pool_stop(&_pool, 4);
	(void)codec_qoa_pool_stop(&_pool, 10);
	_frames(GAP_FRAMES);

	const int32_t two = _commands(&sides);

	_line("over_same", _commands(&sides) - two, codec_qoa_pool_playing(&_pool, 4));
	(void)codec_qoa_pool_stop(&_pool, 4);
	_frames(GAP_FRAMES);

	const int32_t one = _commands(&first);

	(void)codec_qoa_pool_stop(&_pool, 4);
	_frames(GAP_FRAMES);

	(void)_commands(&sides);
	_line("over_first", _commands(&first) - one, codec_qoa_pool_playing(&_pool, 4));
	(void)codec_qoa_pool_stop(&_pool, 4);
	_frames(GAP_FRAMES);

	(void)_commands(&sides);
	_line("over_second", _commands(&second) - one, codec_qoa_pool_playing(&_pool, 4));
	_end();

	// One that may still wait for its beginning: never started, so nothing to key off
	(void)_play(&sides);
	_line("over_waiting", _commands(&first) - one, codec_qoa_pool_playing(&_pool, 5));
	_end();

	// The call that waits for room, on the second slot of two channels
	{
		const codec_qoa_pool_play_t fill = _sound(5, snd_fill, SND_FILL_SIZE, SND_FILL_RATE, PAN_LEFT);

		(void)_play(&sides);
		_frames(OLD_FRAMES);

		const int32_t result = codec_qoa_pool_replace(&_pool, &fill);

		_line("replace_second", result, codec_qoa_pool_playing(&_pool, 4));
		_end();
	}
}

// What only the SCI tells.
static void
_said(void)
{
	const codec_qoa_pool_play_t fill = _sound(4, snd_fill, SND_FILL_SIZE, SND_FILL_RATE, PAN_LEFT);
	const codec_qoa_pool_play_t longer = _sound(4, snd_long, SND_LONG_SIZE, SND_LONG_RATE, PAN_LEFT);

	// Control: a stop and a play, as before #1175, is refused
	(void)_play(&fill);
	_frames(OLD_FRAMES);
	{
		const int32_t stopped = codec_qoa_pool_stop(&_pool, 4);

		_line("old", stopped, _play(&longer));
	}
	// The same stop, and then the call that waits
	_replace("stopped", &longer);
	_end();

	// A slot of two channels, both stopped for one
	{
		const codec_qoa_pool_play_t sides = _sound(4, snd_sides, SND_SIDES_SIZE, SND_SIDES_RATE, 0);

		(void)_play(&sides);
		_frames(OLD_FRAMES);
		_replace("sides", &fill);
		_line("second", codec_qoa_pool_playing(&_pool, 5), codec_qoa_pool_playing(&_pool, 4));
		_end();
	}

	// The room of two: one the program stops, and the slot's
	{
		const codec_qoa_pool_play_t d = _sound(5, snd_d, SND_D_SIZE, SND_D_RATE, PAN_RIGHT);

		(void)_play(&longer);
		(void)_play(&d);
		_frames(OLD_FRAMES);
		(void)codec_qoa_pool_stop(&_pool, 5);
		_replace("two", &fill);
		_end();
	}

	// On a slot that plays nothing, what plays stays
	{
		codec_qoa_pool_play_t other = longer;

		other.slot = 6;
		(void)_play(&fill);
		_frames(OLD_FRAMES);

		const uint32_t no_room = _pool.stats.no_room;
		const int32_t result = codec_qoa_pool_replace(&_pool, &other);

		_line("kept", result, codec_qoa_pool_playing(&_pool, 4));
		_line("counted", (int32_t)(_pool.stats.no_room - no_room), 0);
		_end();
	}

	_line("arguments", codec_qoa_pool_replace(&_pool, NULL), 0);
}

int
main(void)
{
	scsp_sound_init();
	cpu_perf_init();
	_pool.config.pcm8b = QOA_POOL_PCM8B;
#if QOA_POOL_BEGINS
	_pool.config.begins = _begins;
	_pool.config.begins_max = BEGINS;
#endif

	// What qoa_pool.py works out the same way: nothing in it repeats soon.
	for (uint32_t i = 0; i < RAW_SAMPLES; i++) {
		const int32_t value = (int32_t)((i * i * 31 + i * 977) & 0x3FFF) - 0x2000;

		_raw[i] = (sample_t)(QOA_POOL_PCM8B ? value >> 8 : value);
	}

	_line("init", codec_qoa_pool_init(&_pool), 0);
	_heard();
	_channels();
	_said();
	_key_offs();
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
