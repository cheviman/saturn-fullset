/**
 *    Name:         scsp_pcm.c
 *    Description:  A sound played from the program's memory through a feed (scsp.h, #935): an update a frame copies its
 *                  next samples to sound RAM
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The update may run in an interrupt handler, over the program's own calls: a play fills everything before its state
 *    says it plays, a stop changes the state before anything else, and the update queues a command only when the program
 *    isn't in the middle of one (scsp_sound_queueing()).
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <scsp.h>
#include <cpu/cache.h>

#include "scsp-internal.h"

/* The blocks written before the slot starts: a feed takes a block only when it is clear of the slot's and of the one
 * after (scsp_feed.c). A shorter sound starts with all of it written. */
#define START_BLOCKS		3
/* The samples copied in an update: before the start, a block; then twice what the highest rate without an octave up,
 * 44100 samples a second, plays in one of 60 updates a second, or more with an octave up. */
#define START_SAMPLES		SCSP_SOUND_RING_BLOCK
#define UPDATE_SAMPLES		1536
/* 8-bit samples, and 16-bit ones at an odd address, are made here before they go. */
#define PIECE_SAMPLES		256

enum {
	STATE_STOPPED,
	/* The feed is open, and its ring being cleared or written. */
	STATE_STARTING,
	STATE_PLAYING,
	/* It has ended: the slots' stop waits for the queue. */
	STATE_ENDING
};

/* The sample of a channel, big-endian bytes. Read past the cache: a program's DMA may have just put them there, and the
 * CPU's own writes are in memory already (the SH-2's cache is write-through). */
static int16_t
_sample(const scsp_sound_pcm_t *pcm, uint32_t channel, uint32_t index)
{
	const uint8_t * const from =
	    (const uint8_t *)((uintptr_t)pcm->data.samples[channel] | CPU_CACHE_THROUGH);

	if (pcm->data.pcm8b) {
		return (int16_t)((uint16_t)from[index] << 8);
	}
	return (int16_t)(((uint16_t)from[2 * index] << 8) | from[(2 * index) + 1]);
}

/* Copies up to so many samples, as many as the ring takes. */
static void
_write(scsp_sound_pcm_t *pcm, uint32_t count)
{
	const uint32_t channels = pcm->feed.channels;
	bool straight = !pcm->data.pcm8b;

	if (count > pcm->data.count - pcm->at) {
		count = pcm->data.count - pcm->at;
	}
	for (uint32_t i = 0; i < channels; i++) {
		straight = straight && ((uintptr_t)pcm->data.samples[i] & 1) == 0;
	}

	const int16_t *samples[SCSP_SOUND_FEED_CHANNELS_MAX];

	if (straight) {
		for (uint32_t i = 0; i < channels; i++) {
			samples[i] = (const int16_t *)((uintptr_t)pcm->data.samples[i] | CPU_CACHE_THROUGH) + pcm->at;
		}
		pcm->at += scsp_sound_feed_write(&pcm->feed, samples, count);
		return;
	}

	int16_t piece[SCSP_SOUND_FEED_CHANNELS_MAX][PIECE_SAMPLES];

	while (count != 0) {
		const uint32_t some = (count < PIECE_SAMPLES) ? count : PIECE_SAMPLES;

		for (uint32_t i = 0; i < channels; i++) {
			for (uint32_t k = 0; k < some; k++) {
				piece[i][k] = _sample(pcm, i, pcm->at + k);
			}
			samples[i] = piece[i];
		}

		const uint32_t written = scsp_sound_feed_write(&pcm->feed, samples, some);

		pcm->at += written;
		if (written != some) {
			return;
		}
		count -= some;
	}
}

/* The feed's sound RAM is this driver start's: scsp_sound_init() gives it to whoever comes next. */
static bool
_allocated(const scsp_sound_pcm_t *pcm)
{
	return pcm->feed.address != 0 && pcm->starts == __scsp_sound_starts();
}

/* The feed's slots are its own since it was opened: the driver takes a slot from a feed for any sound given to it. */
static bool
_slots_own(const scsp_sound_pcm_t *pcm)
{
	bool own = true;

	for (uint32_t i = 0; i < pcm->feed.channels; i++) {
		own = own && pcm->takes[i] == __scsp_sound_takes((uint8_t)(pcm->feed.slot + i));
	}
	return own;
}

static int32_t
_open(scsp_sound_pcm_t *pcm, uint8_t slot, uint8_t channels)
{
	const int32_t result = scsp_sound_feed_open(&pcm->feed, slot, channels);

	for (uint32_t i = 0; result == SCSP_SOUND_OK && i < channels; i++) {
		pcm->takes[i] = __scsp_sound_takes((uint8_t)(slot + i));
	}
	return result;
}

/* Stops the slots, and has the driver clear the ring for the next sound: with 16 bits and one channel that takes it some
 * 100 ms, which the next one doesn't wait then. Without room in the queue for that, the next play asks it. */
static int32_t
_stop(scsp_sound_pcm_t *pcm)
{
	const uint8_t channels = pcm->feed.channels;

	if (!_slots_own(pcm)) {
		pcm->ready = 0;
		return SCSP_SOUND_OK;
	}

	const int32_t result = scsp_sound_feed_stop(&pcm->feed);

	if (result == SCSP_SOUND_OK) {
		pcm->ready = (_open(pcm, pcm->feed.slot, channels) == SCSP_SOUND_OK) ? channels : 0;
	}
	return result;
}

int32_t
scsp_sound_pcm_play(scsp_sound_pcm_t *pcm, uint8_t slot, uint8_t channels, const scsp_sound_pcm_data_t *data,
    const scsp_sound_play_t *play)
{
	int32_t result;

	if (pcm == NULL || data == NULL || play == NULL || channels < 1 || channels > SCSP_SOUND_FEED_CHANNELS_MAX) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	const bool allocated = _allocated(pcm);

	if (allocated && pcm->state != STATE_STOPPED) {
		result = scsp_sound_pcm_stop(pcm);
		if (result != SCSP_SOUND_OK) {
			return result;
		}
	}
	pcm->state = STATE_STOPPED;
	if (!allocated) {
		pcm->ready = 0;
		result = scsp_sound_feed_alloc(&pcm->feed, SCSP_SOUND_FEED_CHANNELS_MAX, SCSP_SOUND_FEED_BLOCKS_MIN);
		if (result != SCSP_SOUND_OK) {
			pcm->feed.address = 0;
			return result;
		}
		pcm->starts = __scsp_sound_starts();
	}

	/* The ring its last sound left, being cleared since then, if it is for the same slots. */
	if (pcm->ready != channels || pcm->feed.slot != slot || !_slots_own(pcm)) {
		result = _open(pcm, slot, channels);
		if (result != SCSP_SOUND_OK) {
			return result;
		}
	}
	pcm->ready = 0;
	pcm->data = *data;
	pcm->play = *play;
	pcm->at = 0;
	pcm->state = STATE_STARTING;
	return SCSP_SOUND_OK;
}

void
scsp_sound_pcm_update(scsp_sound_pcm_t *pcm)
{
	if (pcm->state == STATE_STOPPED) {
		return;
	}
	if (!_allocated(pcm) || !_slots_own(pcm)) {
		pcm->state = STATE_STOPPED;
		return;
	}

	if (pcm->state == STATE_STARTING) {
		_write(pcm, START_SAMPLES);
		if (pcm->at < pcm->data.count &&
		    scsp_sound_feed_ahead_get(&pcm->feed) < START_BLOCKS * SCSP_SOUND_RING_BLOCK) {
			return;
		}
		if (pcm->data.count == 0) {
			pcm->state = STATE_ENDING;
		} else if (!scsp_sound_queueing() && scsp_sound_feed_start(&pcm->feed, &pcm->play) == SCSP_SOUND_OK) {
			pcm->state = STATE_PLAYING;
		}
	} else if (pcm->state == STATE_PLAYING) {
		_write(pcm, (pcm->play.oct <= 0) ? UPDATE_SAMPLES : ((uint32_t)UPDATE_SAMPLES << pcm->play.oct));
		if (pcm->at == pcm->data.count && scsp_sound_feed_played_get(&pcm->feed)) {
			pcm->state = STATE_ENDING;
		}
	}
	if (pcm->state == STATE_ENDING && !scsp_sound_queueing() && _stop(pcm) == SCSP_SOUND_OK) {
		pcm->state = STATE_STOPPED;
	}
}

bool
scsp_sound_pcm_playing(const scsp_sound_pcm_t *pcm)
{
	return pcm->state != STATE_STOPPED && _allocated(pcm) && _slots_own(pcm);
}

int32_t
scsp_sound_pcm_stop(scsp_sound_pcm_t *pcm)
{
	if (!scsp_sound_pcm_playing(pcm)) {
		return SCSP_SOUND_OK;
	}

	const uint8_t state = pcm->state;

	pcm->state = STATE_STOPPED;

	const int32_t result = _stop(pcm);

	if (result != SCSP_SOUND_OK) {
		pcm->state = state;
	}
	return result;
}

int32_t
scsp_sound_pcm_change(scsp_sound_pcm_t *pcm, const scsp_sound_play_t *play)
{
	if (play == NULL || play->oct < SCSP_SOUND_OCT_MIN || play->oct > SCSP_SOUND_OCT_MAX ||
	    play->fns > SCSP_SOUND_FNS_MAX || play->pan > SCSP_SOUND_PAN_MAX) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}
	if (!scsp_sound_pcm_playing(pcm)) {
		return SCSP_SOUND_OK;
	}

	/* The start takes these when it hasn't gone out yet, and the commands after it are the same values. */
	pcm->play = *play;
	for (uint32_t i = 0; i < pcm->feed.channels; i++) {
		const uint8_t slot = (uint8_t)(pcm->feed.slot + i);
		const uint8_t pan = (pcm->feed.channels == 1) ? play->pan :
		    ((i == 0) ? SCSP_SOUND_FEED_PAN_LEFT : SCSP_SOUND_FEED_PAN_RIGHT);
		int32_t result = scsp_sound_level_set(slot, play->level, pan);

		if (result == SCSP_SOUND_OK) {
			result = scsp_sound_pitch_set(slot, play->oct, play->fns);
		}
		if (result != SCSP_SOUND_OK) {
			return result;
		}
	}
	return SCSP_SOUND_OK;
}
