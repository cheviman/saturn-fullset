/**
 *    Name:         rollback.c
 *    Description:  Rollback (#47): see rollback.h
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A packet, its numbers with the high byte first:
 *
 *        0   'R'
 *        1   how many inputs
 *        2   the frames the sender is ahead of what it knows of the other, signed
 *        3   zero
 *        4   the sender has the other's inputs of every frame under this one
 *        8   the first input's frame
 *        12  the last frame it compared, a multiple of ROLLBACK_CHECK_FRAMES, or 0
 *        16  that state's sum
 *        20  the inputs, 4 bytes each
 *
 *    HOW MANY INPUTS a packet may need: a machine is never more than `frames` past what it knows of the other, and what it
 *    knows came in a packet that also said what the other had. So the inputs the other lacks are at most
 *    2 x (frames + delay), 40, and the rings of 64 never go round over one that is needed. A sender that isn't this one could
 *    say anything: what would pass the rings is refused.
 */

#include <stddef.h>
#include <string.h>

#include "rollback.h"

#define INPUTS_SIZE	64
#define INPUTS_MASK	(INPUTS_SIZE - 1)
#define CHECKS_SIZE	4

// The other's inputs past this end's frame: 2 x delay + frames, 28, and up.
#define KNOWN_AHEAD_MAX	(INPUTS_SIZE / 2)

#define FRAME_NONE	0xFFFFFFFFU

#define PACKET_KIND	'R'
#define PACKET_HEADER	20
#define PACKET_AHEAD_MAX	127

// Between two waits to let the other end come up: the picture skips one frame in this many at most.
#define SKIP_FRAMES	8
// What each end is ahead by moves with each packet's lag, so their difference is averaged over about 16 frames, in 1/256 of a
// frame. A frame waited takes 2 from it: this end's falls by one and the other's rises by one.
#define LEAD_ONE	256
#define LEAD_SHARE	16
#define LEAD_LIMIT	(LEAD_ONE + (LEAD_ONE / 2))

static uint32_t
_long_get(const uint8_t *bytes)
{
	return (((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3]);
}

static void
_long_put(uint8_t *bytes, uint32_t value)
{
	bytes[0] = (uint8_t)(value >> 24);
	bytes[1] = (uint8_t)(value >> 16);
	bytes[2] = (uint8_t)(value >> 8);
	bytes[3] = (uint8_t)value;
}

static uint32_t
_size_round(uint32_t size)
{
	return ((size + 3) & ~3U);
}

static uint32_t
_state_size(const rollback_region_t *regions, uint32_t regions_count)
{
	uint32_t size = 0;

	for (uint32_t i = 0; i < regions_count; i++) {
		size += _size_round(regions[i].size);
	}

	return size;
}

static uint8_t *
_slot_get(const rollback_t *r, uint32_t frame)
{
	return &((uint8_t *)r->config.memory)[(frame % r->slots) * r->state_size];
}

// The state before `frame` is played.
static void
_state_save(const rollback_t *r, uint32_t frame)
{
	uint8_t *to = _slot_get(r, frame);

	for (uint32_t i = 0; i < r->config.regions_count; i++) {
		const rollback_region_t * const region = &r->config.regions[i];

		(void)memcpy(to, region->address, region->size);
		to += _size_round(region->size);
	}
}

static void
_state_load(const rollback_t *r, uint32_t frame)
{
	const uint8_t *from = _slot_get(r, frame);

	for (uint32_t i = 0; i < r->config.regions_count; i++) {
		const rollback_region_t * const region = &r->config.regions[i];

		(void)memcpy(region->address, from, region->size);
		from += _size_round(region->size);
	}
}

// Fletcher's two sums over the longs: a long that moved changes it, where one sum alone wouldn't see it. The bytes past a
// region's end in its last long are zero from the start and nobody writes them.
static uint32_t
_state_sum(const rollback_t *r, uint32_t frame)
{
	const uint32_t *longs = (const uint32_t *)(const void *)_slot_get(r, frame);
	uint32_t a = 1;
	uint32_t b = 0;

	for (uint32_t i = 0; i < (r->state_size / 4); i++) {
		a += longs[i];
		b += a;
	}

	return (a ^ ((b << 16) | (b >> 16)));
}

// The other's input for a frame: what came or, past it, what it held last.
static uint32_t
_input_guess(const rollback_t *r, uint32_t frame)
{
	const uint32_t other = 1 - r->config.player;

	if (frame < r->known) {
		return r->inputs[other][frame & INPUTS_MASK];
	}

	return (r->known == 0) ? 0 : r->inputs[other][(r->known - 1) & INPUTS_MASK];
}

static void
_step(rollback_t *r, uint32_t frame, bool again)
{
	const uint32_t player = r->config.player;
	uint32_t inputs[ROLLBACK_PLAYERS];

	inputs[player] = r->inputs[player][frame & INPUTS_MASK];
	inputs[1 - player] = _input_guess(r, frame);
	// What was played on, for rollback_receive() to compare.
	if (frame >= r->known) {
		r->inputs[1 - player][frame & INPUTS_MASK] = inputs[1 - player];
	}

	_state_save(r, frame);
	r->config.step(r->config.work, inputs, again);
}

static void
_correct(rollback_t *r)
{
	if (r->wrong == FRAME_NONE) {
		return;
	}

	const uint32_t from = r->wrong;
	const uint32_t count = r->frame - from;

	r->wrong = FRAME_NONE;
	_state_load(r, from);
	for (uint32_t frame = from; frame < r->frame; frame++) {
		_step(r, frame, true);
	}

	r->counts.returns++;
	r->counts.again += count;
	r->counts.longest = (count > r->counts.longest) ? count : r->counts.longest;
}

static void
_compare(rollback_t *r, uint32_t frame, uint32_t sum)
{
	const uint32_t i = (frame / ROLLBACK_CHECK_FRAMES) % CHECKS_SIZE;

	if ((frame != 0) && (r->checks_frame[i] == frame) && (r->checks[i] != sum) && (r->apart == FRAME_NONE)) {
		r->apart = frame;
	}
}

// The state before a frame is final once every input under it came and what they changed was played again.
static void
_check(rollback_t *r)
{
	const uint32_t next = r->checked + ROLLBACK_CHECK_FRAMES;

	if ((next <= r->known) && (next < r->frame)) {
		const uint32_t i = (next / ROLLBACK_CHECK_FRAMES) % CHECKS_SIZE;

		r->checks[i] = _state_sum(r, next);
		r->checks_frame[i] = next;
		r->checked = next;
	}
}

static int32_t
_ahead(const rollback_t *r)
{
	const int32_t ahead = (int32_t)(r->frame + r->config.delay) - (int32_t)r->known;

	return (ahead > PACKET_AHEAD_MAX) ? PACKET_AHEAD_MAX : ((ahead < -PACKET_AHEAD_MAX) ? -PACKET_AHEAD_MAX : ahead);
}

static void
_send(rollback_t *r)
{
	const uint32_t end = r->frame + r->config.delay;
	const uint32_t count = end - r->acked;
	uint8_t bytes[ROLLBACK_PACKET_SIZE];

	bytes[0] = PACKET_KIND;
	bytes[1] = (uint8_t)count;
	bytes[2] = (uint8_t)_ahead(r);
	bytes[3] = 0;
	_long_put(&bytes[4], r->known);
	_long_put(&bytes[8], r->acked);
	_long_put(&bytes[12], r->checked);
	_long_put(&bytes[16], r->checks[(r->checked / ROLLBACK_CHECK_FRAMES) % CHECKS_SIZE]);
	for (uint32_t i = 0; i < count; i++) {
		_long_put(&bytes[PACKET_HEADER + (4 * i)], r->inputs[r->config.player][(r->acked + i) & INPUTS_MASK]);
	}

	r->config.send(r->config.work, bytes, PACKET_HEADER + (4 * count));
}

uint32_t
rollback_memory_size(const rollback_region_t *regions, uint32_t regions_count, uint32_t frames)
{
	// One for each frame that may be guessed, and the frame being compared.
	return (_state_size(regions, regions_count) * (frames + 1));
}

bool
rollback_start(rollback_t *rollback, const rollback_config_t *config)
{
	if ((config->frames > ROLLBACK_FRAMES_MAX) || (config->delay > ROLLBACK_DELAY_MAX) ||
	    (config->player >= ROLLBACK_PLAYERS) || (config->step == NULL) || (config->send == NULL) ||
	    (config->memory == NULL) || (((uintptr_t)config->memory & 3) != 0) ||
	    (rollback_memory_size(config->regions, config->regions_count, config->frames) > config->memory_size)) {
		return false;
	}

	(void)memset(rollback, 0, sizeof(*rollback));
	(void)memset(config->memory, 0, config->memory_size);
	rollback->config = *config;
	rollback->state_size = _state_size(config->regions, config->regions_count);
	rollback->slots = config->frames + 1;
	rollback->wrong = FRAME_NONE;
	rollback->apart = FRAME_NONE;
	// The frames of the delay are played with nothing pressed, at both ends, and nobody sends them.
	rollback->known = config->delay;
	rollback->acked = config->delay;

	return true;
}

bool
rollback_receive(rollback_t *rollback, const uint8_t *bytes, uint32_t size)
{
	rollback_t * const r = rollback;

	if ((size < PACKET_HEADER) || (bytes[0] != PACKET_KIND) || (size != (PACKET_HEADER + (4 * (uint32_t)bytes[1])))) {
		return false;
	}

	const uint32_t count = bytes[1];
	const uint32_t acked = _long_get(&bytes[4]);
	const uint32_t first = _long_get(&bytes[8]);
	uint32_t * const inputs = r->inputs[1 - r->config.player];

	// One of before, or of another match: what it says was already said.
	if ((acked > (r->frame + r->config.delay)) || (first > r->known)) {
		return false;
	}
	if (acked > r->acked) {
		r->acked = acked;
	}

	for (uint32_t i = 0; i < count; i++) {
		const uint32_t frame = first + i;
		const uint32_t input = _long_get(&bytes[PACKET_HEADER + (4 * i)]);

		if ((frame != r->known) || (r->known >= (r->frame + KNOWN_AHEAD_MAX))) {
			continue;
		}
		if ((frame < r->frame) && (inputs[frame & INPUTS_MASK] != input) && (r->wrong == FRAME_NONE)) {
			r->wrong = frame;
		}
		inputs[frame & INPUTS_MASK] = input;
		r->known++;
		r->ahead = (int8_t)bytes[2];
	}

	_compare(r, _long_get(&bytes[12]), _long_get(&bytes[16]));

	return true;
}

bool
rollback_frame(rollback_t *rollback, uint32_t input)
{
	rollback_t * const r = rollback;
	bool played = false;

	_correct(r);
	_check(r);

	// The lag is in both ends' figures alike, and goes away in the difference.
	r->lead += (((_ahead(r) - r->ahead) * LEAD_ONE) - r->lead) / LEAD_SHARE;

	const bool leading = (r->lead >= LEAD_LIMIT) && ((r->frame - r->skipped) >= SKIP_FRAMES);
	const bool late = ((int32_t)(r->frame - r->known) >= (int32_t)r->config.frames) ||
	    ((r->frame + r->config.delay - r->acked) >= INPUTS_SIZE);

	if (late || leading) {
		if (leading) {
			r->lead -= 2 * LEAD_ONE;
			r->skipped = r->frame;
		}
		r->counts.waits++;
	} else {
		r->inputs[r->config.player][(r->frame + r->config.delay) & INPUTS_MASK] = input;
		_step(r, r->frame, false);
		r->frame++;
		r->counts.frames++;
		played = true;
	}

	// With no frame played too: what was lost may be what the other waits for.
	_send(r);

	return played;
}

bool
rollback_apart(const rollback_t *rollback, uint32_t *frame)
{
	if ((rollback->apart != FRAME_NONE) && (frame != NULL)) {
		*frame = rollback->apart;
	}

	return (rollback->apart != FRAME_NONE);
}

const rollback_counts_t *
rollback_counts_get(const rollback_t *rollback)
{
	return &rollback->counts;
}
