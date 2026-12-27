/**
 *    Name:         rollback_test.c
 *    Description:  The check of rollback on the PC (#47): two ends play a match of the two-console Pong through a network
 *                  whose lag changes, that loses and repeats packets, and each frame must be the one that the same buttons
 *                  give with no network at all
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    THE REFERENCE is the rules run straight through with the buttons both ends played, one after the other. Each end writes
 *    down the state before each frame, again when it plays it again, and at the end every one is compared.
 *
 *    Time goes by in thousandths of a frame. Each case also asks for what it is about (frames played again, waits): without
 *    them it would have proved nothing.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "match.h"

#define ENDS		2
#define FRAMES		3600	// a minute
#define TAIL		64	// more, so that the last ones are final
#define FRAMES_ALL	(FRAMES + TAIL)
#define PACKETS_MAX	512
#define FRAME_TIME	1000
#define TIME_LIMIT	(20 * FRAMES * FRAME_TIME)

typedef struct play {
	const char *name;
	uint32_t frames;
	uint32_t delay;
	// Thousandths of a frame.
	uint32_t lag_min;
	uint32_t lag_max;
	// Of each 100 packets.
	uint32_t lost;
	uint32_t repeated;
	// The second end's frame, in thousandths of the first's, and when it starts.
	uint32_t second_time;
	uint32_t second_start;
	// The network cut for so many frames, at the middle.
	uint32_t cut;
	bool returns;
	bool waits;
	// The frames played again are shared by the two ends, whoever is faster.
	bool shared;
	// The second end reads something that isn't state: rollback_apart() must say so.
	bool unruly;
} play_t;

typedef struct packet {
	bool used;
	int to;
	uint32_t arrives;
	uint32_t size;
	uint8_t bytes[ROLLBACK_PACKET_SIZE];
} packet_t;

typedef struct end {
	int number;
	match_t match;
	rollback_t rollback;
	rollback_region_t regions[MATCH_REGIONS];
	uint32_t memory[1024];
	match_t before[FRAMES_ALL];	// The state before each frame
	uint32_t frame;			// The one step() is given next
	uint32_t held;
	uint32_t held_left;
	uint32_t heard;
	uint32_t now;			// Of its own clock, for the unruly
} end_t;

static end_t _ends[ENDS];
static packet_t _packets[PACKETS_MAX];
static uint32_t _inputs[ENDS][FRAMES_ALL + 1024];
static match_t _reference;
static const play_t *_play;
static uint32_t _time;
static uint32_t _random;

static uint32_t
_chance(uint32_t of)
{
	_random ^= _random << 13;
	_random ^= _random >> 17;
	_random ^= _random << 5;

	return (_random % of);
}

static void
_packet_put(int to, const uint8_t *bytes, uint32_t size)
{
	for (uint32_t i = 0; i < PACKETS_MAX; i++) {
		packet_t * const p = &_packets[i];

		if (!p->used) {
			p->used = true;
			p->to = to;
			p->arrives = _time + _play->lag_min + _chance(_play->lag_max - _play->lag_min + 1);
			p->size = size;
			memcpy(p->bytes, bytes, size);
			return;
		}
	}
}

static void
_send(void *work, const uint8_t *bytes, uint32_t size)
{
	const end_t * const end = work;
	const uint32_t middle = (FRAMES / 2) * FRAME_TIME;

	if ((_time >= middle) && (_time < (middle + (_play->cut * FRAME_TIME)))) {
		return;
	}
	if (_chance(100) < _play->lost) {
		return;
	}
	_packet_put(1 - end->number, bytes, size);
	if (_chance(100) < _play->repeated) {
		_packet_put(1 - end->number, bytes, size);
	}
}

static void
_step(void *work, const uint32_t inputs[ROLLBACK_PLAYERS], bool again)
{
	end_t * const end = work;
	// The match says which frame this is: played again, the count went back with rollback's.
	const uint32_t frame = end->frame;

	if (frame < FRAMES_ALL) {
		end->before[frame] = end->match;
	}
	end->frame++;

	const uint32_t heard = match_step(&end->match, inputs);

	if (_play->unruly && (end->number == 1) && ((end->now % 100) == 0)) {
		end->match.court.ball_x++;
	}
	if (!again && (heard != 0)) {
		end->heard++;
	}
}

// A player who holds a direction for a while and then another.
static uint32_t
_player(end_t *end)
{
	if (end->held_left == 0) {
		end->held = _chance(3);
		end->held_left = 1 + _chance(20);
	}
	end->held_left--;

	return end->held;
}

static void
_end_frame(end_t *end)
{
	const uint32_t player = (uint32_t)end->number;

	for (uint32_t i = 0; i < PACKETS_MAX; i++) {
		packet_t * const p = &_packets[i];

		if (p->used && (p->to == end->number) && (p->arrives <= _time)) {
			(void)rollback_receive(&end->rollback, p->bytes, p->size);
			p->used = false;
		}
	}

	const uint32_t input = _player(end);
	const uint32_t frame = end->rollback.frame;

	// step() is given the frames in order from the one the state went back to.
	end->frame = (end->rollback.wrong < frame) ? end->rollback.wrong : frame;
	end->now++;
	if (rollback_frame(&end->rollback, input) && ((frame + _play->delay) < (sizeof(_inputs[0]) / sizeof(_inputs[0][0])))) {
		_inputs[player][frame + _play->delay] = input;
	}
}

static bool
_fail(const char *what, uint32_t number)
{
	printf("FAIL %s: %s (%u)\n", _play->name, what, (unsigned int)number);

	return false;
}

static bool
_run(const play_t *play)
{
	uint32_t next[ENDS] = {0, play->second_start};

	_play = play;
	_time = 0;
	_random = 2463534242U;
	memset(_packets, 0, sizeof(_packets));
	memset(_inputs, 0, sizeof(_inputs));

	for (int i = 0; i < ENDS; i++) {
		end_t * const end = &_ends[i];
		rollback_config_t config;

		memset(end, 0, sizeof(*end));
		end->number = i;
		match_start(&end->match, 12345);
		match_regions(&end->match, end->regions);
		memset(&config, 0, sizeof(config));
		config.regions = end->regions;
		config.regions_count = MATCH_REGIONS;
		config.memory = end->memory;
		config.memory_size = sizeof(end->memory);
		config.frames = play->frames;
		config.delay = play->delay;
		config.player = (uint32_t)i;
		config.step = _step;
		config.send = _send;
		config.work = end;
		if (!rollback_start(&end->rollback, &config)) {
			return _fail("rollback_start()", (uint32_t)i);
		}
	}

	while ((_ends[0].rollback.frame < FRAMES_ALL) || (_ends[1].rollback.frame < FRAMES_ALL)) {
		const int i = (next[0] <= next[1]) ? 0 : 1;

		_time = next[i];
		next[i] += (i == 0) ? FRAME_TIME : play->second_time;
		// One that is done goes on: what the other lacks may have been lost.
		_end_frame(&_ends[i]);
		if (_time > TIME_LIMIT) {
			return _fail("the two ends stopped at frame", _ends[0].rollback.frame);
		}
	}

	bool apart = false;

	for (int i = 0; i < ENDS; i++) {
		uint32_t frame = 0;

		if (rollback_apart(&_ends[i].rollback, &frame)) {
			apart = true;
			if (!play->unruly) {
				return _fail("rollback_apart() at frame", frame);
			}
		}
	}
	if (play->unruly) {
		if (!apart) {
			return _fail("rollback_apart() saw nothing", 0);
		}
		printf("ok   %s\n", play->name);
		return true;
	}

	uint32_t points = 0;

	match_start(&_reference, 12345);
	for (uint32_t frame = 0; frame < FRAMES; frame++) {
		const uint32_t inputs[ENDS] = {_inputs[0][frame], _inputs[1][frame]};

		for (int i = 0; i < ENDS; i++) {
			if (memcmp(&_ends[i].before[frame], &_reference, sizeof(_reference)) != 0) {
				return _fail((i == 0) ? "the first end's state at frame" : "the second end's state at frame", frame);
			}
		}
		points += ((match_step(&_reference, inputs) & HEARD_POINT) != 0) ? 1 : 0;
	}

	const rollback_counts_t * const a = rollback_counts_get(&_ends[0].rollback);
	const rollback_counts_t * const b = rollback_counts_get(&_ends[1].rollback);

	if (points < 5) {
		return _fail("nothing happened in the match, points", points);
	}
	if (play->returns != ((a->returns + b->returns) > 0)) {
		return _fail("frames played again", a->again + b->again);
	}
	if ((a->longest > play->frames) || (b->longest > play->frames)) {
		return _fail("a return longer than it may be", (a->longest > b->longest) ? a->longest : b->longest);
	}
	if (play->shared && (((a->again * 3) < b->again) || ((b->again * 3) < a->again))) {
		return _fail("one end plays most of the frames again", (a->again > b->again) ? a->again : b->again);
	}
	if (!play->waits && ((a->waits + b->waits) > (FRAMES / 100))) {
		return _fail("frames waited with no reason", a->waits + b->waits);
	}
	if (play->waits && ((a->waits + b->waits) == 0)) {
		return _fail("nobody waited", 0);
	}

	printf("ok   %s: %u points; returns %u and %u, frames again %u and %u, longest %u and %u, waits %u and %u\n", play->name,
	    (unsigned int)points, (unsigned int)a->returns, (unsigned int)b->returns, (unsigned int)a->again,
	    (unsigned int)b->again, (unsigned int)a->longest, (unsigned int)b->longest, (unsigned int)a->waits,
	    (unsigned int)b->waits);

	return true;
}

static const play_t _plays[] = {
	{.name = "no lag", .frames = 8, .second_time = 1000, .second_start = 500, .returns = true},
	{.name = "lag", .frames = 8, .lag_min = 3000, .lag_max = 3000, .second_time = 1000, .returns = true},
	{.name = "lag varies", .frames = 8, .lag_min = 500, .lag_max = 6000, .second_time = 1000, .returns = true},
	{.name = "delay hides the lag", .frames = 8, .delay = 3, .lag_min = 1000, .lag_max = 2000, .second_time = 1000},
	{.name = "lost and repeated", .frames = 10, .delay = 1, .lag_min = 500, .lag_max = 4000, .lost = 20, .repeated = 20,
	    .second_time = 1000, .returns = true},
	{.name = "one faster", .frames = 8, .lag_min = 1500, .lag_max = 2500, .second_time = 990, .returns = true, .waits = true,
	    .shared = true},
	{.name = "one late", .frames = 8, .lag_min = 1500, .lag_max = 2500, .second_time = 1000, .second_start = 90000, .returns = true,
	    .waits = true},
	{.name = "cut", .frames = 12, .lag_min = 1000, .lag_max = 3000, .second_time = 1000, .cut = 60, .returns = true, .waits = true},
	{.name = "no guess", .frames = 0, .delay = 4, .lag_min = 1000, .lag_max = 6000, .lost = 5, .second_time = 1000, .waits = true},
	// The lag at its longest is past what may be guessed and held back together.
	{.name = "most", .frames = ROLLBACK_FRAMES_MAX, .delay = ROLLBACK_DELAY_MAX, .lag_min = 5000, .lag_max = 25000, .lost = 30,
	    .second_time = 1000, .returns = true, .waits = true},
	{.name = "unruly", .frames = 8, .lag_min = 1000, .lag_max = 1000, .second_time = 1000, .unruly = true}
};

int
main(void)
{
	int failed = 0;

	for (uint32_t i = 0; i < (sizeof(_plays) / sizeof(_plays[0])); i++) {
		failed += _run(&_plays[i]) ? 0 : 1;
	}
	printf((failed == 0) ? "all right\n" : "%d failed\n", failed);

	return (failed == 0) ? 0 : 1;
}
