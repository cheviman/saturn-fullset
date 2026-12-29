/**
 *    Name:         from.c
 *    Description:  A play from a sample on, and the beginnings left to jobs (#1148, codec/qoa_pool.h): sounds heard from
 *                  their middle, one of them again from the pool, loops entered before and past their start, four that
 *                  start together and, with the beginnings out, plays dropped before they are heard. qoa_pool_from decodes
 *                  on the master; qoa_pool_begins has begins and all of the pool in low work RAM, filled by hand. What
 *                  the calls return and what they take of the master goes out on its SCI, and the sound is
 *                  sdk/tests/qoa_pool.py's to read. The _pcm8b discs are the same with the pool in 8 bits (#1160).
 *    Version:      0.2.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026 (0.2.0: the pool in 8 bits, #1160);
 *                  29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines on the SCI, numbers decimal, are "<name> <number> <number>": qoa_pool.py says what each must be.
 */

#include <janus.h>

#include <codec/qoa_pool.h>
#include <mm/lwram.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "snd_a.h"
#include "snd_b.h"
#include "snd_c.h"
#include "snd_d.h"
#include "snd_long.h"
#include "snd_loop.h"
#include "snd_sides.h"

#ifndef QOA_POOL_BEGINS
#define QOA_POOL_BEGINS		0
#endif
#ifndef QOA_POOL_PCM8B
#define QOA_POOL_PCM8B		0
#endif

#define POOL_SAMPLES	(72 * 1024)
#define SOUNDS		16
#define SLICES		160
#define SLICES_COST	80

#define PAN_LEFT	0x1F
#define PAN_RIGHT	0x0F

#define GAP_FRAMES	14
#define LOOP_FRAMES	34
#define COST_TIMES	8

#if QOA_POOL_BEGINS
static codec_qoa_pool_t *_pool;
#else
CODEC_QOA_POOL_DEFINE(_pool_defined, POOL_SAMPLES, SOUNDS, SLICES, CPU_JOB_MASTER);
static codec_qoa_pool_t * const _pool = &_pool_defined;
#endif

static void
_line(const char *name, int32_t a, int32_t b)
{
	char line[64];

	snprintf(line, sizeof(line), "%s %ld %ld\n", name, (long)a, (long)b);
	printf("%s", line);
}

static void
_frames(uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		codec_qoa_pool_update(_pool);
		vdp2_sync();
		vdp2_sync_wait();
	}
}

static codec_qoa_pool_play_t
_sound(uint8_t slot, const void *file, uint32_t size, uint32_t rate, uint8_t pan, uint32_t from)
{
	codec_qoa_pool_play_t one = { .slot = slot, .file = file, .size = size, .play = { .pan = pan }, .from = from };

	codec_qoa_pool_pitch_get(rate, &one.play);
	return one;
}

static int32_t
_play(const codec_qoa_pool_play_t *one)
{
	return codec_qoa_pool_play_from(_pool, one->slot, one->file, one->size, &one->play, one->from);
}

// A frame as a game has it: the field's end, and then the pool's update.
static void
_field(void)
{
	vdp2_sync();
	vdp2_sync_wait();
	codec_qoa_pool_update(_pool);
}

static bool
_waits(uint8_t slot)
{
	return _pool->voices[slot].sound != NULL && _pool->voices[slot].waiting;
}

// The updates, one a field, until the slot was started: 0 for one that started in the call.
static int32_t
_waited(uint8_t slot)
{
	int32_t updates = 0;

	while (_waits(slot) && updates < 60) {
		_field();
		updates++;
	}
	return updates;
}

static void
_one(const codec_qoa_pool_play_t *one, uint32_t frames, int32_t *errors)
{
	*errors += _play(one);
	_frames(frames + GAP_FRAMES);
}

static void
_loop(const void *file, uint32_t size, uint32_t rate, uint8_t pan, uint32_t loop_start, uint32_t from, int32_t *errors)
{
	codec_qoa_pool_play_t one = _sound(4, file, size, rate, pan, from);

	one.play.loop = true;
	one.play.loop_start = loop_start;
	*errors += _play(&one);
	_frames(LOOP_FRAMES);
	*errors += codec_qoa_pool_stop(_pool, 4);
	_frames(GAP_FRAMES);
}

// The steps qoa_pool.py looks for in the sound, in its order.
static void
_steps(void)
{
	int32_t errors = 0;
	codec_qoa_pool_play_t one;

	// With one from its beginning beside it, which says when both started: a sound alone, heard a sample late, can't
	// be told from one heard from a sample further on
	{
		const codec_qoa_pool_play_t two[2] = {
			_sound(4, snd_a, SND_A_SIZE, SND_A_RATE, PAN_LEFT, 7777),
			_sound(5, snd_d, SND_D_SIZE, SND_D_RATE, PAN_RIGHT, 0)
		};

		errors += codec_qoa_pool_play_together(_pool, two, 2);
		_line("waited", _waited(4), 0);
		_frames(31 + GAP_FRAMES);
	}

	// In the pool from 7760 on: only the slot is started further on
	{
		const uint32_t decoded = _pool->stats.decoded;
		const uint32_t again = _pool->stats.again;

		one = _sound(9, snd_a, SND_A_SIZE, SND_A_RATE, PAN_RIGHT, 10001);
		_one(&one, 24, &errors);
		_line("again", (int32_t)(_pool->stats.again - again), (int32_t)(_pool->stats.decoded - decoded));
	}

	// From before what the pool holds: decoded again, from its start
	one = _sound(4, snd_a, SND_A_SIZE, SND_A_RATE, PAN_LEFT, 0);
	_one(&one, 31, &errors);

	one = _sound(9, snd_long, SND_LONG_SIZE, SND_LONG_RATE, PAN_RIGHT, 30000);
	_one(&one, 33, &errors);

	one = _sound(12, snd_sides, SND_SIDES_SIZE, SND_SIDES_RATE, 0, 9001);
	_one(&one, 18, &errors);

	// A loop entered before its start, past it and at its last sample, and one past its start and near its end, whose
	// loop's start is far into its second frame
	_loop(snd_loop, SND_LOOP_SIZE, SND_LOOP_RATE, PAN_LEFT, 1000, 500, &errors);
	{
		codec_qoa_pool_play_t two[2] = {
			_sound(4, snd_loop, SND_LOOP_SIZE, SND_LOOP_RATE, PAN_RIGHT, 2000),
			_sound(5, snd_d, SND_D_SIZE, SND_D_RATE, PAN_LEFT, 0)
		};

		two[0].play.loop = true;
		two[0].play.loop_start = 1000;
		errors += codec_qoa_pool_play_together(_pool, two, 2);
		_frames(LOOP_FRAMES);
		errors += codec_qoa_pool_stop(_pool, 4);
		_frames(GAP_FRAMES);
	}
	_loop(snd_loop, SND_LOOP_SIZE, SND_LOOP_RATE, PAN_LEFT, 1000, 3000, &errors);
	_loop(snd_long, SND_LONG_SIZE, SND_LONG_RATE, PAN_RIGHT, 6001, 51000, &errors);

	// Four that start together, each from its own sample
	{
		const codec_qoa_pool_play_t four[4] = {
			_sound(4, snd_a, SND_A_SIZE, SND_A_RATE, PAN_LEFT, 100),
			_sound(5, snd_b, SND_B_SIZE, SND_B_RATE, PAN_LEFT, 5000),
			_sound(6, snd_c, SND_C_SIZE, SND_C_RATE, PAN_RIGHT, 0),
			_sound(7, snd_d, SND_D_SIZE, SND_D_RATE, PAN_RIGHT, 9000)
		};

		errors += codec_qoa_pool_play_together(_pool, four, 4);
		_frames(31 + GAP_FRAMES);
	}
#if QOA_POOL_BEGINS
	// Stopped before it is heard, and one played over another before either is: only the last comes out
	{
		(void)codec_qoa_pool_forget(_pool, NULL);
		_frames(12);
		one = _sound(4, snd_c, SND_C_SIZE, SND_C_RATE, PAN_LEFT, 0);
		errors += _play(&one);

		const bool playing = codec_qoa_pool_playing(_pool, 4);

		errors += codec_qoa_pool_stop(_pool, 4);
		_line("dropped", playing, codec_qoa_pool_playing(_pool, 4));
		one = _sound(4, snd_d, SND_D_SIZE, SND_D_RATE, PAN_LEFT, 0);
		errors += _play(&one);
		one = _sound(4, snd_b, SND_B_SIZE, SND_B_RATE, PAN_LEFT, 3);
		_one(&one, 26, &errors);
	}
#endif
	_line("steps", errors, (int32_t)_pool->stats.late);
}

static void
_arguments(void)
{
	codec_qoa_pool_play_t one = _sound(4, snd_a, SND_A_SIZE, SND_A_RATE, 0, 22000);
	const int32_t past = _play(&one);

	one.from = 0;
	one.play.loop = true;
	one.play.loop_start = 22000;
	_line("arguments", past, _play(&one));

#if QOA_POOL_BEGINS
	// A beginning for one only: two that need theirs are refused, and nothing of them is heard
	const codec_qoa_pool_play_t two[2] = {
		_sound(5, snd_c, SND_C_SIZE, SND_C_RATE, 0, 0), _sound(6, snd_d, SND_D_SIZE, SND_D_RATE, 0, 0)
	};

	_pool->config.begins_max = 1;
	(void)codec_qoa_pool_forget(_pool, NULL);
	_frames(12);
	(void)codec_qoa_pool_init(_pool);
	_line("no_room", codec_qoa_pool_play_together(_pool, two, 2), codec_qoa_pool_playing(_pool, 5));
	_pool->config.begins_max = 8;
	(void)codec_qoa_pool_init(_pool);
#endif
}

static uint32_t
_us(uint32_t since)
{
	return cpu_perf_ticks_us(cpu_perf_count_get() - since, cpu_frt_clock_div_get(), cpu_perf_clock_get());
}

static void
_clear_pool(void)
{
	(void)codec_qoa_pool_forget(_pool, NULL);
	_frames(12);
}

// What a play takes of the master, in us, the update that starts it (the first, for one that started in the call), the
// longest of the others and the updates it waited for: COST_TIMES of each, the mean and the most.
static void
_cost(const char *call_name, const char *start_name, const char *update_name, const char *wait_name, const codec_qoa_pool_play_t *plays, uint32_t count, bool warm)
{
	uint32_t call_sum = 0;
	uint32_t call_max = 0;
	uint32_t update_sum = 0;
	uint32_t update_max = 0;
	uint32_t start_sum = 0;
	uint32_t start_max = 0;
	uint32_t wait_sum = 0;
	uint32_t wait_max = 0;

	for (uint32_t i = 0; i < COST_TIMES; i++) {
		_clear_pool();
		if (warm) {
			(void)codec_qoa_pool_play_together(_pool, plays, count);
			_frames(60);
		}

		const uint32_t start = cpu_perf_count_get();

		(void)codec_qoa_pool_play_together(_pool, plays, count);

		const uint32_t call = _us(start);
		uint32_t worst = 0;
		uint32_t started = 0;
		uint32_t waited = 0;

		for (uint32_t frame = 0; frame < 6; frame++) {
			const bool waiting = _waits(plays[0].slot);

			vdp2_sync();
			vdp2_sync_wait();

			const uint32_t before = cpu_perf_count_get();

			codec_qoa_pool_update(_pool);

			const uint32_t update = _us(before);

			if (waiting && !_waits(plays[0].slot)) {
				started = update;
				waited = frame + 1;
			} else {
				worst = (update > worst) ? update : worst;
			}
		}
		start_sum += started;
		start_max = (started > start_max) ? started : start_max;
		wait_sum += waited;
		wait_max = (waited > wait_max) ? waited : wait_max;
		call_sum += call;
		call_max = (call > call_max) ? call : call_max;
		update_sum += worst;
		update_max = (worst > update_max) ? worst : update_max;
	}
	_line(call_name, (int32_t)(call_sum / COST_TIMES), (int32_t)call_max);
	_line(update_name, (int32_t)(update_sum / COST_TIMES), (int32_t)update_max);
	_line(start_name, (int32_t)(start_sum / COST_TIMES), (int32_t)start_max);
	_line(wait_name, (int32_t)(wait_sum / COST_TIMES), (int32_t)wait_max);
}

static void
_costs(void)
{
	const codec_qoa_pool_play_t one = _sound(4, snd_c, SND_C_SIZE, 22050, PAN_LEFT, 0);
	// The most there can be to drop: the last slice's samples of the first frame.
	const codec_qoa_pool_play_t mid = _sound(4, snd_a, SND_A_SIZE, 22050, PAN_LEFT, 5119);
	const codec_qoa_pool_play_t three[3] = {
		_sound(4, snd_a, SND_A_SIZE, 22050, PAN_LEFT, 0), _sound(5, snd_b, SND_B_SIZE, 22050, PAN_LEFT, 0),
		_sound(6, snd_c, SND_C_SIZE, 22050, PAN_LEFT, 0)
	};

	_pool->config.slices = SLICES_COST;
	_cost("call_one", "start_one", "update_one", "wait_one",
	    &one, 1, false);
	_cost("call_three", "start_three", "update_three", "wait_three",
	    three, 3, false);
	_cost("call_mid", "start_mid", "update_mid", "wait_mid",
	    &mid, 1, false);
	_cost("call_pool", "start_pool", "update_pool", "wait_pool",
	    &one, 1, true);
}

int
main(void)
{
	scsp_sound_init();
	cpu_perf_init();

#if QOA_POOL_BEGINS
	// All of the pool in low work RAM, as codec/qoa_pool.h says
	_pool = lwram_malloc(sizeof(codec_qoa_pool_t));
	memset(_pool, 0, sizeof(*_pool));
	_pool->config = (codec_qoa_pool_config_t) {
		.samples = POOL_SAMPLES,
		.sounds = lwram_malloc(SOUNDS * sizeof(codec_qoa_pool_sound_t)),
		.sounds_max = SOUNDS,
		.slices = SLICES,
		.work = lwram_memalign(16, CODEC_QOA_POOL_WORK_SIZE(SLICES)),
		.workers = CPU_JOB_SLAVE,
		.start_ms = CODEC_QOA_POOL_START_MS,
		.hold_ms = CODEC_QOA_POOL_HOLD_MS,
		.begins = lwram_memalign(16, 8 * sizeof(codec_qoa_pool_begin_t)),
		.begins_max = 8
	};
#endif
	_pool->config.pcm8b = QOA_POOL_PCM8B;
	_line("init", codec_qoa_pool_init(_pool), 0);
	_line("sizes", (int32_t)sizeof(codec_qoa_pool_sound_t), (int32_t)sizeof(codec_qoa_pool_t));
	_line("sizes_begin", (int32_t)sizeof(codec_qoa_pool_begin_t), (int32_t)sizeof(codec_qoa_pool_voice_t));

	_steps();
	_arguments();
	_costs();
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
