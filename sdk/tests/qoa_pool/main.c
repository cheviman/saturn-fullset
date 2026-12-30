/**
 *    Name:         main.c
 *    Description:  Sound effects kept as QOA and decoded into a pool of sound RAM (#1096, codec/qoa_pool.h): one alone, four
 *                  that start together, one that is still in the pool, one with a loop, one of two channels from the
 *                  cartridge, one of 60,000 samples, one that a frame of ten fields catches half decoded, one whose room
 *                  was given to others and one whose pitch changes. What the calls return and what they take goes out on
 *                  the master's SCI, and the sound is sdk/tests/qoa_pool.py's to read. The _pcm8b discs are the same with
 *                  the pool in 8 bits (#1160). The _budget discs change the slices an update decodes at every update
 *                  (config.slices, #1225).
 *    Version:      0.3.0
 *    Created:      27-12-2026
 *    Modified:     29-12-2026 (0.3.0: the _budget discs, #1225);
 *                  29-12-2026 (0.2.0: the pool in 8 bits, the sound RAM it takes and a job's time, #1160);
 *                  27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines on the SCI, numbers decimal, are "<name> <number> <number>": qoa_pool.py says what each must be.
 */

#include <janus.h>

#include <codec/qoa_pool.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "snd_a.h"
#include "snd_b.h"
#include "snd_c.h"
#include "snd_d.h"
#include "snd_fill.h"
#include "snd_long.h"
#include "snd_loop.h"
#include "snd_sides.h"

#ifndef QOA_POOL_CPUS
#define QOA_POOL_CPUS		CPU_JOB_MASTER
#endif
#ifndef QOA_POOL_HOLD_MS
#define QOA_POOL_HOLD_MS	CODEC_QOA_POOL_HOLD_MS
#endif
#ifndef QOA_POOL_PCM8B
#define QOA_POOL_PCM8B		0
#endif
#ifndef QOA_POOL_BUDGETS
#define QOA_POOL_BUDGETS	0
#endif

// FILL and LONG don't fit together, so LONG is decoded over what FILL left.
#define POOL_SAMPLES	(72 * 1024)
// Three sounds at 44,100 Hz are 2,205 samples a frame.
#define SLICES		160
// And what the times are measured with, for effects at 22,050 Hz.
#define SLICES_COST	80
// What a game of 60 frames a second can do with: two frames decoded at the start, and six of silence.
#define SHORT_START_MS	34
#define SHORT_HOLD_MS	100

#define PAN_LEFT	0x1F
#define PAN_RIGHT	0x0F

// The silence after each step, which tells one from the next.
#define GAP_FRAMES	14
#define HELD_FIELDS	10
#define LATENCY_TIMES	16
// The updates whose jobs are timed: more than the longest of the sounds needs.
#define JOB_UPDATES	24

CODEC_QOA_POOL_DEFINE(_pool, POOL_SAMPLES, 16, SLICES, QOA_POOL_CPUS);

// What an update takes: the longest, and all of them.
static uint32_t _update_max;
static uint32_t _update_sum;
static uint32_t _updates;

#if QOA_POOL_BUDGETS
// The budgets the updates take in turn (#1225): the most the job's memory was sized for, the least there may be, and an
// odd one. About three quarters of SLICES on average, over the 110 a frame that three sounds at 44,100 Hz take.
// The first updates after a play take SLICES: a job's slices land an update later, and with a small budget there the
// three new sounds of four together were late on the slave's disc (30-12-2026).
static const uint16_t _budgets[] = { SLICES, SLICES, SLICES, 2, SLICES, SLICES_COST + 1 };
static uint32_t _budget_at;
#define BUDGET_FULL_UPDATES	2
static uint16_t _budget_least = SLICES;
static uint16_t _budget_most;
#endif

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
		const uint32_t start = cpu_perf_count_get();

#if QOA_POOL_BUDGETS
		const uint16_t budget = (i < BUDGET_FULL_UPDATES) ? SLICES :
		    _budgets[_budget_at++ % (sizeof(_budgets) / sizeof(_budgets[0]))];

		_pool.config.slices = budget;
		_budget_least = (budget < _budget_least) ? budget : _budget_least;
		_budget_most = (budget > _budget_most) ? budget : _budget_most;
#endif
		codec_qoa_pool_update(&_pool);

		const uint32_t us = _us(start);

		_update_max = (us > _update_max) ? us : _update_max;
		_update_sum += us;
		_updates++;
		vdp2_sync();
		vdp2_sync_wait();
	}
}

static void
_updates_clear(void)
{
	_update_max = 0;
	_update_sum = 0;
	_updates = 0;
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
	return codec_qoa_pool_play(&_pool, one->slot, one->file, one->size, &one->play);
}

// What the calls refuse, with nothing played.
static void
_arguments(void)
{
	static uint32_t bad[16];
	codec_qoa_pool_play_t one = _sound(4, snd_a, SND_A_SIZE, SND_A_RATE, 0);
	codec_qoa_pool_play_t twice[2] = { one, one };
	uint32_t refused = 0;

	refused += (codec_qoa_pool_play(&_pool, 4, NULL, SND_A_SIZE, &one.play) == CODEC_QOA_POOL_ERROR_ARGUMENT);
	refused += (codec_qoa_pool_play(&_pool, 4, snd_a, SND_A_SIZE, NULL) == CODEC_QOA_POOL_ERROR_ARGUMENT);
	refused += (codec_qoa_pool_play(&_pool, 32, snd_a, SND_A_SIZE, &one.play) == CODEC_QOA_POOL_ERROR_ARGUMENT);
	refused += (codec_qoa_pool_play(&_pool, 31, snd_sides, SND_SIDES_SIZE, &one.play) == CODEC_QOA_POOL_ERROR_ARGUMENT);
	refused += (codec_qoa_pool_play(&_pool, 4, bad, sizeof(bad), &one.play) == CODEC_QOA_POOL_ERROR_FORMAT);
	refused += (codec_qoa_pool_play_together(&_pool, twice, 2) == CODEC_QOA_POOL_ERROR_ARGUMENT);
	refused += (codec_qoa_pool_play_together(&_pool, twice, 0) == CODEC_QOA_POOL_ERROR_ARGUMENT);
	one.play.oct = 8;
	refused += (_play(&one) == CODEC_QOA_POOL_ERROR_ARGUMENT);
	_line("arguments", (int32_t)refused, (int32_t)_pool.stats.plays);
}

// The steps qoa_pool.py looks for in the sound, in its order.
static void
_steps(const uint32_t *cart_sides)
{
	int32_t errors = 0;
	const codec_qoa_pool_play_t a = _sound(4, snd_a, SND_A_SIZE, SND_A_RATE, PAN_LEFT);
	const codec_qoa_pool_play_t b = _sound(9, snd_b, SND_B_SIZE, SND_B_RATE, PAN_RIGHT);
	const codec_qoa_pool_play_t held = _sound(6, snd_long, SND_LONG_SIZE, SND_LONG_RATE, PAN_RIGHT);

	// Alone
	errors += _play(&a);
	_frames(31 + GAP_FRAMES);

	// Four that start together: the one of before, and three to decode
	{
		const codec_qoa_pool_play_t four[4] = {
			a,
			_sound(5, snd_b, SND_B_SIZE, SND_B_RATE, PAN_LEFT),
			_sound(6, snd_c, SND_C_SIZE, SND_C_RATE, PAN_RIGHT),
			_sound(7, snd_d, SND_D_SIZE, SND_D_RATE, PAN_RIGHT)
		};

		errors += codec_qoa_pool_play_together(&_pool, four, 4);
		_frames(31 + GAP_FRAMES);
	}

	// One that is in the pool: nothing is decoded
	{
		const uint32_t decoded = _pool.stats.decoded;
		const uint32_t again = _pool.stats.again;

		errors += _play(&b);
		_frames(24 + GAP_FRAMES);
		_line("again", (int32_t)(_pool.stats.again - again), (int32_t)(_pool.stats.decoded - decoded));
	}

	// A loop
	{
		codec_qoa_pool_play_t loop = _sound(4, snd_loop, SND_LOOP_SIZE, SND_LOOP_RATE, PAN_LEFT);

		loop.play.loop = true;
		errors += _play(&loop);
		_frames(40);
		_line("playing", codec_qoa_pool_playing(&_pool, 4), codec_qoa_pool_playing(&_pool, 5));
		errors += codec_qoa_pool_stop(&_pool, 4);
		_line("stopped", codec_qoa_pool_playing(&_pool, 4), 0);
		_frames(GAP_FRAMES);
	}

	// Two channels at half the slots' rate, from the cartridge
	{
		const codec_qoa_pool_play_t sides = _sound(12, cart_sides, SND_SIDES_SIZE, SND_SIDES_RATE, 0);

		errors += _play(&sides);
		_frames(42 + GAP_FRAMES);
	}

	// A long one, all of the pool but 13,728 samples
	{
		const codec_qoa_pool_play_t fill = _sound(4, snd_fill, SND_FILL_SIZE, SND_FILL_RATE, PAN_LEFT);

		errors += _play(&fill);
		_frames(82 + GAP_FRAMES);
	}
	_line("late", (int32_t)_pool.stats.late, 0);

	// A frame of ten fields while a sound is half decoded, over the one of before
	_pool.config.hold_ms = QOA_POOL_HOLD_MS;
	errors += _play(&held);
	_frames(1);
	vdp2_tvmd_vblank_in_next_wait(HELD_FIELDS);
	_frames(72 + GAP_FRAMES);
	_line("held", (int32_t)_pool.stats.late, (int32_t)_pool.stats.no_room);
	_pool.config.hold_ms = CODEC_QOA_POOL_HOLD_MS;

	// The first again, whose room was given to others
	{
		const uint32_t decoded = _pool.stats.decoded;

		errors += _play(&a);
		_frames(31 + GAP_FRAMES);
		_line("back", (int32_t)(_pool.stats.decoded - decoded), 0);
	}

	// A pitch that changes: an octave up after six frames
	{
		const uint32_t late = _pool.stats.late;

		errors += _play(&b);
		_frames(6);
		errors += codec_qoa_pool_pitch_set(&_pool, 9, 1, 0);
		_frames(14 + GAP_FRAMES);
		_line("pitch", (int32_t)(_pool.stats.late - late), 0);
	}
	_line("steps", errors, 0);
}

// Room that something plays from isn't given out, and once it's stopped it is.
static void
_room(void)
{
	const codec_qoa_pool_play_t fill = _sound(4, snd_fill, SND_FILL_SIZE, SND_FILL_RATE, PAN_LEFT);
	const codec_qoa_pool_play_t other = _sound(5, snd_long, SND_LONG_SIZE, SND_LONG_RATE, PAN_LEFT);

	int32_t first = _play(&fill);
	int32_t second = _play(&other);

	_line("room", first, second);
	first = codec_qoa_pool_stop(&_pool, 4);
	second = _play(&other);
	_line("room_stopped", first, second);
	_frames(12);
	_line("room_later", _play(&other), 0);
	_frames(3);
	_line("forget", codec_qoa_pool_forget(&_pool, NULL), codec_qoa_pool_playing(&_pool, 5));
	_frames(12);
}

// From a call to the driver having keyed its slot on, in microseconds: the mean and the longest.
static void
_latency(const char *name, const codec_qoa_pool_play_t *one, const scsp_sound_sample_t *pcm)
{
	uint32_t sum = 0;
	uint32_t max = 0;

	for (uint32_t i = 0; i < LATENCY_TIMES; i++) {
		(void)codec_qoa_pool_forget(&_pool, NULL);
		_frames(9);
		scsp_sound_sync();
		// Another place of the driver's tick each time
		for (const uint32_t start = cpu_perf_count_get(); _us(start) < i * 367;) {
		}

		const uint16_t done = scsp_sound_done_get();
		const uint32_t start = cpu_perf_count_get();

		if (pcm != NULL) {
			(void)scsp_sound_play(one->slot, pcm, &one->play);
		} else {
			(void)_play(one);
		}
		while (scsp_sound_done_get() == done) {
		}

		const uint32_t us = _us(start);

		sum += us;
		max = (us > max) ? us : max;
	}
	_line(name, (int32_t)(sum / LATENCY_TIMES), (int32_t)max);
}

static uint32_t
_call(const codec_qoa_pool_play_t *plays, uint32_t count)
{
	const uint32_t start = cpu_perf_count_get();

	(void)codec_qoa_pool_play_together(&_pool, plays, count);
	return _us(start);
}

// What the slave takes for an update's job, in us, the mean and the longest: from the update's return to the job done.
// 0 0 where the master decodes.
static void
_job_time(const char *name, const codec_qoa_pool_play_t *plays, uint32_t count)
{
	uint32_t sum = 0;
	uint32_t max = 0;
	uint32_t jobs = 0;

	(void)codec_qoa_pool_forget(&_pool, NULL);
	_frames(12);
	(void)codec_qoa_pool_play_together(&_pool, plays, count);

	for (uint32_t i = 0; i < JOB_UPDATES; i++) {
		vdp2_sync();
		vdp2_sync_wait();
		codec_qoa_pool_update(&_pool);
		if (_pool.job == CPU_JOB_NONE) {
			continue;
		}

		const uint32_t start = cpu_perf_count_get();

		cpu_jobs_job_wait(_pool.job);

		const uint32_t us = _us(start);

		sum += us;
		max = (us > max) ? us : max;
		jobs++;
	}
	_line(name, (jobs != 0) ? (int32_t)(sum / jobs) : 0, (int32_t)max);
}

static void
_costs(void)
{
	static int16_t pcm[2048] __aligned(4);
	scsp_sound_sample_t sample;
	codec_qoa_pool_play_t one = _sound(4, snd_c, SND_C_SIZE, 22050, PAN_LEFT);
	const codec_qoa_pool_play_t four[4] = {
		_sound(4, snd_a, SND_A_SIZE, 22050, PAN_LEFT), _sound(5, snd_b, SND_B_SIZE, 22050, PAN_LEFT),
		_sound(6, snd_c, SND_C_SIZE, 22050, PAN_LEFT), _sound(7, snd_d, SND_D_SIZE, 22050, PAN_LEFT)
	};

	_pool.config.slices = SLICES_COST;

	// Nothing plays
	_updates_clear();
	_frames(20);
	_line("cost_idle", (int32_t)(_update_sum / _updates), (int32_t)_update_max);

	// One at 22,050 Hz: the call the first time and again, and the updates while it's decoded
	const uint32_t first = _call(&one, 1);

	_updates_clear();
	_frames(8);
	_line("cost_one", (int32_t)(_update_sum / _updates), (int32_t)_update_max);
	_frames(40);
	_line("call_one", (int32_t)first, (int32_t)_call(&one, 1));
	_frames(40);

	(void)codec_qoa_pool_forget(&_pool, NULL);
	_frames(12);

	const uint32_t together = _call(four, 4);

	_updates_clear();
	_frames(24);
	_line("cost_four", (int32_t)(_update_sum / _updates), (int32_t)_update_max);
	_frames(50);
	_line("call_four", (int32_t)together, (int32_t)_call(four, 4));
	_frames(70);

	// The first time with less decoded and cleared in the call: one, and four
	(void)codec_qoa_pool_forget(&_pool, NULL);
	_frames(12);
	_pool.config.start_ms = SHORT_START_MS;
	_pool.config.hold_ms = SHORT_HOLD_MS;

	const uint32_t short_one = _call(&one, 1);

	_frames(50);
	(void)codec_qoa_pool_forget(&_pool, NULL);
	_frames(12);
	_line("call_short", (int32_t)short_one, (int32_t)_call(four, 4));
	_frames(70);

	// Only what goes before the start: what the call does after it would hide the wait
	_pool.config.start_ms = 0;
	_pool.config.hold_ms = 0;
	_latency("latency_qoa", &one, NULL);
	_pool.config.start_ms = CODEC_QOA_POOL_START_MS;
	_pool.config.hold_ms = CODEC_QOA_POOL_HOLD_MS;
	(void)scsp_sound_sample_load(&sample, pcm, sizeof(pcm) / sizeof(pcm[0]), false);
	_latency("latency_pcm", &one, &sample);
	_job_time("job_one", &one, 1);
	_job_time("job_four", four, 4);
}

int
main(void)
{
	int32_t error;

	scsp_sound_init();
	cpu_perf_init();
	dram_cart_init();
	_pool.config.pcm8b = QOA_POOL_PCM8B;

	error = codec_qoa_pool_play(&_pool, 4, snd_a, SND_A_SIZE, &(scsp_sound_play_t){ .level = 0 });
	_line("before", error, 0);
	error = codec_qoa_pool_init(&_pool);
	_line("init", error, codec_qoa_pool_init(&_pool));

	// What is taken after the pool starts where it ends: the bytes of sound RAM it took.
	{
		scsp_sound_sample_t after;

		(void)scsp_sound_sample_take(&after, 2, false);
		_line("ram", (int32_t)(after.address - _pool.address), 0);
	}

	// The file in the cartridge's RAM, as a game's loader leaves it there
	const bool cart = (dram_cart_id_get() != DRAM_CART_ID_INVALID);
	uint32_t * const cart_sides = cart ? dram_cart_area_get() : NULL;

	if (cart) {
		memcpy(cart_sides, snd_sides, SND_SIDES_SIZE);
	}
	_line("cartridge", cart, 0);

	_arguments();
	_steps(cart_sides);
#if QOA_POOL_BUDGETS
	_line("budgets", _budget_least, _budget_most);
#endif
	_room();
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
