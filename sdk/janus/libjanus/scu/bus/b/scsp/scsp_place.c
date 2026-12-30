/**
 *    Name:         scsp_place.c
 *    Description:  Sounds with a place (scsp/place.h, #1242): each source's level, pan, pitch and send from where it
 *                  and the listener are, and the frame's changes in one call
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>
#include <stdint.h>

#include <gamemath/fix16.h>
#include <scsp.h>
#include <scsp/dsp.h>
#include <scsp/place.h>

#include "scsp-internal.h"

#define ONE		0x10000

/* TL 255, the least a slot gives (ST-077-R2 p. 72, Table 4.18). */
#define TL_SILENT	255U
/* TL's steps that halve the gain: the 6 dB weight is bit 4 (ST-077-R2 p. 72, Table 4.18). */
#define TL_HALF		16U

/* DIPAN's side bit, set for the left, and the steps below it; the last one cuts the lower side (ST-077-R2 p. 86,
 * Table 4.28). */
#define PAN_LEFT	0x10U
#define PAN_STEPS	15U

/* FNS's steps in an octave: the rate is 2^OCT (1024 + FNS) / 1024 (ST-077-R2 p. 73). */
#define FNS_ONE		1024U

/* Where the gain's mantissa, 1 to under 2, rounds to one TL step less: 2^((i + 1/2) / 16) in fix16. */
#define TL_EDGE(i)	((uint32_t)((ONE * __builtin_exp2(((i) + 0.5) / TL_HALF)) + 0.5))

static const uint32_t _tl_edges[TL_HALF] = {
	TL_EDGE(0), TL_EDGE(1), TL_EDGE(2), TL_EDGE(3), TL_EDGE(4), TL_EDGE(5), TL_EDGE(6), TL_EDGE(7), TL_EDGE(8),
	TL_EDGE(9), TL_EDGE(10), TL_EDGE(11), TL_EDGE(12), TL_EDGE(13), TL_EDGE(14), TL_EDGE(15)
};

/* The |p| between DIPAN's step n and n + 1: the ratio of the two sides there is half way between them in dB, its square
 * q = 2^-(n + 1/2), and |p| = (1 - q) / (1 + q). */
#define PAN_Q(n)	__builtin_exp2(-((n) + 0.5))
#define PAN_EDGE(n)	((fix16_t)((ONE * ((1.0 - PAN_Q(n)) / (1.0 + PAN_Q(n)))) + 0.5))

static const fix16_t _pan_edges[PAN_STEPS] = {
	PAN_EDGE(0), PAN_EDGE(1), PAN_EDGE(2), PAN_EDGE(3), PAN_EDGE(4), PAN_EDGE(5), PAN_EDGE(6), PAN_EDGE(7),
	PAN_EDGE(8), PAN_EDGE(9), PAN_EDGE(10), PAN_EDGE(11), PAN_EDGE(12), PAN_EDGE(13), PAN_EDGE(14)
};

/* TL's steps that keep left^2 + right^2 at each DIPAN step, against one side alone: 10 log10(1 + 2^-n) dB, which is
 * 8 log2(1 + 2^-n) steps. The last step cuts the lower side, so it adds nothing. */
#define PAN_TL(n)	((uint8_t)(((TL_HALF / 2) * __builtin_log2(1.0 + __builtin_exp2(-(n)))) + 0.5))

static const uint8_t _pan_tl[PAN_STEPS + 1] = {
	PAN_TL(0), PAN_TL(1), PAN_TL(2), PAN_TL(3), PAN_TL(4), PAN_TL(5), PAN_TL(6), PAN_TL(7), PAN_TL(8),
	PAN_TL(9), PAN_TL(10), PAN_TL(11), PAN_TL(12), PAN_TL(13), PAN_TL(14), 0
};

static_assert(SCSP_SLOT_COUNT == 32, "the slots");

/* a - b, stopped at fix16's ends: a source and a listener at opposite ends of the world are past any far distance, not
 * next to each other. */
static inline fix16_t __always_inline
_sub(fix16_t a, fix16_t b)
{
	fix16_t result;

	if (__builtin_sub_overflow(a, b, &result)) {
		return (a < 0) ? INT32_MIN : INT32_MAX;
	}
	return result;
}

/* The TL that gives a gain of 0 to 1: -16 log2(gain), rounded. */
static uint32_t
_tl(fix16_t gain)
{
	if (gain <= 0) {
		return TL_SILENT;
	}
	if (gain >= ONE) {
		return 0;
	}

	const uint32_t octaves = (uint32_t)__builtin_clz((uint32_t)gain) - (uint32_t)__builtin_clz(ONE);
	const uint32_t mantissa = (uint32_t)gain << octaves;
	uint32_t steps = 0;

	/* 16 edges, halved four times. */
	for (uint32_t half = TL_HALF / 2; half != 0; half >>= 1) {
		if (mantissa >= _tl_edges[steps + half - 1]) {
			steps += half;
		}
	}
	if (mantissa >= _tl_edges[steps]) {
		steps++;
	}
	return (octaves * TL_HALF) - steps;
}

static uint32_t
_distance_tl(const scsp_place_source_t *source, fix16_t distance)
{
	const fix16_t near = source->near_distance;
	const fix16_t far = source->far_distance;

	if (distance <= near) {
		return 0;
	}
	if (source->curve == SCSP_PLACE_CURVE_LINEAR) {
		return (distance >= far) ? TL_SILENT : _tl(fix16_div(far - distance, far - near));
	}

	const fix16_t held = (distance < far) ? distance : far;

	return (near <= 0) ? TL_SILENT : ((held <= near) ? 0 : _tl(fix16_div(near, held)));
}

/* The sound's own OCT and FNS by factor, 1/3 to 3. */
static void
_pitch(scsp_sound_play_t *play, fix16_t factor)
{
	/* (1024 + FNS) in fix16, at most 2047 * 3 of them. */
	uint32_t rate = (FNS_ONE + play->fns) * (uint32_t)factor;
	int32_t oct = play->oct;

	while (rate >= ((2 * FNS_ONE) * ONE)) {
		rate >>= 1;
		oct++;
	}
	while (rate < (FNS_ONE * ONE)) {
		rate <<= 1;
		oct--;
	}

	uint32_t fns = ((rate + (ONE / 2)) / ONE) - FNS_ONE;

	if (fns > SCSP_SOUND_FNS_MAX) {
		fns = 0;
		oct++;
	}
	if (oct > SCSP_SOUND_OCT_MAX) {
		oct = SCSP_SOUND_OCT_MAX;
		fns = SCSP_SOUND_FNS_MAX;
	} else if (oct < SCSP_SOUND_OCT_MIN) {
		oct = SCSP_SOUND_OCT_MIN;
		fns = 0;
	}
	play->oct = (int8_t)oct;
	play->fns = (uint16_t)fns;
}

/* A speed along the line to the source, within half of sound's either way. */
static inline fix16_t __always_inline
_towards(const fix16_vec3_t *unit, const fix16_vec3_t *velocity, fix16_t half)
{
	const fix16_t speed = fix16_vec3_inline_dot(unit, velocity);

	return (speed > half) ? half : ((speed < -half) ? -half : speed);
}

uint8_t
scsp_place_source_get(const scsp_place_listener_t *listener, const scsp_place_source_t *source,
    const scsp_sound_play_t *own, scsp_sound_play_t *play)
{
	const fix16_vec3_t to = {
		.x = _sub(source->position.x, listener->position.x),
		.y = _sub(source->position.y, listener->position.y),
		.z = _sub(source->position.z, listener->position.z)
	};
	const fix16_t distance = fix16_vec3_length(&to);
	fix16_vec3_t unit = { .x = 0, .y = 0, .z = 0 };

	/* No component is longer than the whole, so each quotient is within 1. */
	if (distance > 0) {
		unit.x = fix16_div(to.x, distance);
		unit.y = fix16_div(to.y, distance);
		unit.z = fix16_div(to.z, distance);
	}

	fix16_t side = fix16_vec3_inline_dot(&unit, &listener->right);

	if (distance < source->near_distance) {
		side = fix16_mul(side, fix16_div(distance, source->near_distance));
	}

	const fix16_t magnitude = (side < 0) ? -side : side;
	uint32_t step = 0;

	/* 15 edges, halved four times. */
	for (uint32_t half = (PAN_STEPS + 1) / 2; half != 0; half >>= 1) {
		if (magnitude > _pan_edges[step + half - 1]) {
			step += half;
		}
	}

	uint32_t level = own->level + _distance_tl(source, distance) + _pan_tl[step];

	if (play != own) {
		*play = *own;
	}
	play->level = (uint8_t)((level > TL_SILENT) ? TL_SILENT : level);
	play->pan = (uint8_t)((step == 0) ? 0 : ((side < 0) ? (PAN_LEFT | step) : step));

	if (listener->sound_speed > 0) {
		/* Halved twice over, so that c + a speed fits whatever c is. */
		const fix16_t half = listener->sound_speed >> 1;
		const fix16_t mine = _towards(&unit, &listener->velocity, half);
		const fix16_t its = _towards(&unit, &source->velocity, half);
		const fix16_t above = half + (mine >> 1);
		const fix16_t below = half + (its >> 1);

		if (above != below && below > 0) {
			_pitch(play, fix16_div(above, below));
		}
	}

	if ((listener->send_near | listener->send_far) == 0) {
		return 0;
	}
	if (distance <= source->near_distance) {
		return listener->send_near;
	}
	if (distance >= source->far_distance) {
		return listener->send_far;
	}

	const fix16_t along = fix16_div(distance - source->near_distance, source->far_distance - source->near_distance);
	const int32_t rise = (int32_t)listener->send_far - (int32_t)listener->send_near;

	return (uint8_t)(listener->send_near + (((rise * along) + (ONE / 2)) >> 16));
}

void
scsp_place_source_attach(scsp_place_source_t *source, const scsp_sound_play_t *own)
{
	source->state = (scsp_place_state_t) {
		.starts = __scsp_sound_starts(),
		.take = (source->slot < SCSP_SLOT_COUNT) ? __scsp_sound_takes(source->slot) : 0,
		.own_oct = own->oct,
		.own_fns = own->fns,
		.own_level = own->level,
		.live = (source->slot < SCSP_SLOT_COUNT)
	};
}

/* Keeps what was queued of a source. */
static inline void __always_inline
_sent(scsp_place_state_t *state, const scsp_sound_play_t *play)
{
	state->oct = play->oct;
	state->fns = play->fns;
	state->level = play->level;
	state->pan = play->pan;
	state->sent = true;
}

/* The send's level before one was queued: no IMXL has it, so the first one goes. The driver keeps a slot's send from one
 * sound to the next, so a sound with a send of 0 says so too. */
#define SEND_NONE	0xFFU

static bool
_sends(const scsp_place_listener_t *listener)
{
	return (listener->send_near | listener->send_far) != 0;
}

int32_t
scsp_place_source_play(const scsp_place_listener_t *listener, scsp_place_source_t *source,
    const scsp_sound_sample_t *sample, const scsp_sound_play_t *own)
{
	if (listener == NULL || source == NULL || own == NULL) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	scsp_sound_play_t play;
	const uint8_t send = scsp_place_source_get(listener, source, own, &play);
	const int32_t error = scsp_sound_play(source->slot, sample, &play);

	if (error != SCSP_SOUND_OK) {
		return error;
	}

	/* After the play: it is the one that counts the slot's take. */
	scsp_place_source_attach(source, own);
	_sent(&source->state, &play);
	source->state.send = SEND_NONE;
	if (_sends(listener) && scsp_sound_dsp_send_set(source->slot, listener->send_input, send) == SCSP_SOUND_OK) {
		source->state.send = send;
	}
	return SCSP_SOUND_OK;
}

int32_t
scsp_place_sources_update(const scsp_place_listener_t *listener, scsp_place_source_t *sources, uint32_t count)
{
	scsp_sound_change_t changes[SCSP_SLOT_COUNT];
	scsp_sound_play_t plays[SCSP_SLOT_COUNT];
	uint8_t sends[SCSP_SLOT_COUNT];
	uint8_t changed[SCSP_SLOT_COUNT];
	uint32_t change_count = 0;

	if (listener == NULL || sources == NULL || count > SCSP_SLOT_COUNT) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}
	if (!scsp_sound_loaded()) {
		return SCSP_SOUND_ERROR_NOT_LOADED;
	}

	const uint32_t starts = __scsp_sound_starts();

	for (uint32_t i = 0; i < count; i++) {
		scsp_place_source_t * const source = &sources[i];
		scsp_place_state_t * const state = &source->state;

		if (!state->live) {
			continue;
		}
		if (state->starts != starts || source->slot >= SCSP_SLOT_COUNT ||
		    state->take != __scsp_sound_takes(source->slot)) {
			state->live = false;
			continue;
		}

		const scsp_sound_play_t own = { .oct = state->own_oct, .fns = state->own_fns, .level = state->own_level };
		scsp_sound_play_t * const play = &plays[i];

		sends[i] = scsp_place_source_get(listener, source, &own, play);

		const bool pitch = !state->sent || play->oct != state->oct || play->fns != state->fns;
		const bool place = !state->sent || play->level != state->level || play->pan != state->pan;

		if (pitch || place) {
			changed[change_count] = (uint8_t)i;
			changes[change_count++] = (scsp_sound_change_t) {
				.slot = source->slot, .pitch = pitch, .place = place,
				.oct = play->oct, .fns = play->fns, .level = play->level, .pan = play->pan
			};
		}
	}

	if (change_count != 0) {
		const int32_t error = scsp_sound_changes_set(changes, change_count);

		if (error != SCSP_SOUND_OK) {
			return error;
		}
		for (uint32_t i = 0; i < change_count; i++) {
			_sent(&sources[changed[i]].state, &plays[changed[i]]);
		}
	}

	if (!_sends(listener)) {
		return SCSP_SOUND_OK;
	}
	for (uint32_t i = 0; i < count; i++) {
		scsp_place_state_t * const state = &sources[i].state;

		if (!state->live || sends[i] == state->send) {
			continue;
		}

		const int32_t error = scsp_sound_dsp_send_set(sources[i].slot, listener->send_input, sends[i]);

		if (error != SCSP_SOUND_OK) {
			return error;
		}
		state->send = sends[i];
	}
	return SCSP_SOUND_OK;
}
