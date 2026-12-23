/**
 *    Name:         scsp_feed.c
 *    Description:  The SH-2 side of the sound driver's feeds (scsp.h, #17): a ring in sound RAM for each channel that
 *                  the program fills while the slots play it, and the two counters it shares with the driver.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <scsp.h>

#include "scsp-internal.h"

// 32 slots (ST-077-R2 p. 25, Figure 4.2); the pitch's and the pan's ranges (p. 73-74; p. 86, Table 4.28).
#define SLOT_COUNT		32
#define OCT_MIN			(-8)
#define OCT_MAX			7
#define FNS_MAX			1023
#define PAN_MAX			31

// SA is a 20-bit byte address in two words (ST-077-R2 p. 37).
#define ADDRESS_LO_MASK		0xFFFF
#define ADDRESS_HI_SHIFT	16

#define ENTRY_WORDS		(SCSP_SOUND_ENTRY_SIZE / 2)
// A word of an entry, by its byte offset in scsp/sound.h.
#define E(off)			((off) / 2)

// The blocks the writer keeps clear of the slot: the one it is in and the next (scsp/sound.h). After a delay, the
// first block it writes is one more ahead when the ring has that many clear. Without it there can be almost no time to
// write that block whole before the slot comes too near again, and the sound stops twice: measured on
// sdk/tests/audio_stream's late disc, with 3,600 samples of 4,096 between the two.
#define BLOCKS_CLEAR_OF_SLOT	2
#define BLOCKS_AFTER_DELAY	3

#define BLOCK			SCSP_SOUND_RING_BLOCK
#define WORD_SIZE		2
#define LONG_SHIFT		16

static uint32_t
_part_address(const scsp_sound_feed_t *feed, uint32_t part)
{
	return feed->address + part * SCSP_SOUND_FEED_PART_SIZE((uint32_t)feed->blocks);
}

// A word of a part's status, which the driver writes.
static uint16_t
_status(const scsp_sound_feed_t *feed, uint32_t part, uint32_t word)
{
	return *(volatile uint16_t *)SOUND_RAM(_part_address(feed, part) + word);
}

// Whether the driver has opened every part for this play: until then the counters are another one's.
static bool
_opened(const scsp_sound_feed_t *feed)
{
	if (!feed->open) {
		return false;
	}
	for (uint32_t part = 0; part < feed->channels; part++) {
		if (_status(feed, part, SCSP_SOUND_FEED_S_TURN) != feed->turn) {
			return false;
		}
	}
	return true;
}

// The blocks cleared in every part, less than a whole turn of 65536 from feed->block either way.
static uint16_t
_cleared(const scsp_sound_feed_t *feed)
{
	uint16_t cleared = _status(feed, 0, SCSP_SOUND_FEED_S_CLEARED);

	for (uint32_t part = 1; part < feed->channels; part++) {
		const uint16_t other = _status(feed, part, SCSP_SOUND_FEED_S_CLEARED);

		if ((int16_t)(other - cleared) < 0) {
			cleared = other;
		}
	}
	return cleared;
}

// When the slots have come too near what is to be written next, that place is moved to the first block that is far
// enough ahead. What is skipped was cleared, and nobody wrote in it (or only its start), so it's heard as silence.
// Nothing of the sound is lost or heard twice: it goes on after the silence.
static void
_late_skip(scsp_sound_feed_t *feed)
{
	if (!feed->playing) {
		return;
	}

	const uint16_t entered = _status(feed, 0, SCSP_SOUND_FEED_S_ENTERED);

	if ((int16_t)(entered + BLOCKS_CLEAR_OF_SLOT - feed->block) <= 0) {
		return;
	}

	// Of the ring's blocks, the slot's and the one that may be being cleared aren't clear.
	const uint16_t ahead = (feed->blocks - 2 < BLOCKS_AFTER_DELAY) ? feed->blocks - 2 : BLOCKS_AFTER_DELAY;
	const uint16_t skipped = (uint16_t)(entered + ahead - feed->block);

	if (!feed->silent) {
		// With nothing written since the last time, it's the same silence that goes on.
		feed->underruns++;
		feed->silent = true;
	}
	feed->silent_blocks += skipped;
	feed->block += skipped;
	feed->ring_block = (uint16_t)((feed->ring_block + skipped) % feed->blocks);
	feed->offset = 0;
}

// Copies samples into sound RAM two at a time: on the console a longword written there takes 33.80 cycles and a word
// 18.54 (docs/decisions.md, #117).
static void
_copy(uint32_t address, const int16_t *samples, uint32_t count)
{
	if ((address & WORD_SIZE) != 0 && count != 0) {
		*(volatile int16_t *)SOUND_RAM(address) = *samples++;
		address += WORD_SIZE;
		count--;
	}

	volatile uint32_t *to = (volatile uint32_t *)SOUND_RAM(address);

	if (((uintptr_t)samples & WORD_SIZE) == 0) {
		const uint32_t *from = (const uint32_t *)(const void *)samples;

		for (uint32_t n = count / 2; n != 0; n--) {
			*to++ = *from++;
		}
	} else {
		const uint16_t *from = (const uint16_t *)samples;

		for (uint32_t n = count / 2; n != 0; n--) {
			*to++ = ((uint32_t)from[0] << LONG_SHIFT) | from[1];
			from += 2;
		}
	}
	if ((count & 1) != 0) {
		*(volatile int16_t *)to = samples[count - 1];
	}
}

int32_t
scsp_sound_feed_alloc(scsp_sound_feed_t *feed, uint8_t channels, uint8_t blocks)
{
	if (feed == NULL || channels < 1 || channels > SCSP_SOUND_FEED_CHANNELS_MAX ||
	    blocks < SCSP_SOUND_FEED_BLOCKS_MIN || blocks > SCSP_SOUND_FEED_BLOCKS_MAX) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}
	// No sound RAM at all is free only before scsp_sound_init(), or when it's full to the last byte.
	if (scsp_sound_free_get() == 0) {
		return SCSP_SOUND_ERROR_NOT_LOADED;
	}

	const uint32_t address = __scsp_sound_take(channels * SCSP_SOUND_FEED_PART_SIZE((uint32_t)blocks));

	if (address == 0) {
		return SCSP_SOUND_ERROR_NO_ROOM;
	}

	*feed = (scsp_sound_feed_t) {
		.address = address,
		.channels_max = channels,
		.blocks = blocks
	};
	// So the status of a part never opened isn't taken for a play's: no turn is 0.
	for (uint32_t part = 0; part < channels; part++) {
		*(volatile uint16_t *)SOUND_RAM(_part_address(feed, part) + SCSP_SOUND_FEED_S_TURN) = 0;
	}
	return SCSP_SOUND_OK;
}

int32_t
scsp_sound_feed_open(scsp_sound_feed_t *feed, uint8_t slot, uint8_t channels)
{
	if (feed == NULL || feed->address == 0 || channels < 1 || channels > feed->channels_max ||
	    slot + channels > SLOT_COUNT) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	feed->slot = slot;
	feed->channels = channels;
	feed->open = false;
	feed->playing = false;
	feed->block = 0;
	feed->ring_block = 0;
	feed->offset = 0;
	feed->silent = false;
	feed->underruns = 0;
	feed->silent_blocks = 0;
	feed->turn++;
	if (feed->turn == 0) {
		feed->turn++;
	}

	for (uint32_t part = 0; part < channels; part++) {
		const uint32_t address = _part_address(feed, part);
		uint16_t e[ENTRY_WORDS] = { 0 };

		e[E(SCSP_SOUND_E_OP)] = SCSP_SOUND_OP_FEED_OPEN;
		e[E(SCSP_SOUND_E_SLOT)] = (uint16_t)(slot + part);
		e[E(SCSP_SOUND_E_SA_HI)] = (uint16_t)(address >> ADDRESS_HI_SHIFT);
		e[E(SCSP_SOUND_E_SA_LO)] = (uint16_t)(address & ADDRESS_LO_MASK);
		e[E(SCSP_SOUND_E_FEED_BLOCKS)] = feed->blocks;
		e[E(SCSP_SOUND_E_FEED_TURN)] = feed->turn;

		const int32_t result = __scsp_sound_queue(e);

		if (result != SCSP_SOUND_OK) {
			return result;
		}
	}
	feed->open = true;
	return SCSP_SOUND_OK;
}

uint32_t
scsp_sound_feed_room_get(scsp_sound_feed_t *feed)
{
	if (!_opened(feed)) {
		return 0;
	}
	_late_skip(feed);

	const int16_t blocks = (int16_t)(_cleared(feed) - feed->block);

	return (blocks > 0) ? (uint32_t)blocks * BLOCK - feed->offset : 0;
}

uint32_t
scsp_sound_feed_ahead_get(const scsp_sound_feed_t *feed)
{
	if (!feed->playing) {
		return (uint32_t)feed->block * BLOCK + feed->offset;
	}

	// From the end of the block the slot is in: what is left of that one isn't known.
	const int16_t blocks = (int16_t)(feed->block - _status(feed, 0, SCSP_SOUND_FEED_S_ENTERED) - 1);

	return (blocks >= 0) ? (uint32_t)blocks * BLOCK + feed->offset : 0;
}

uint16_t
scsp_sound_feed_entered_get(const scsp_sound_feed_t *feed)
{
	return _opened(feed) ? _status(feed, 0, SCSP_SOUND_FEED_S_ENTERED) : 0;
}

uint32_t
scsp_sound_feed_write(scsp_sound_feed_t *feed, const int16_t * const *samples, uint32_t count)
{
	uint32_t done = 0;

	while (done < count) {
		// Looked at again for each block, so no more than a block's copy is written between two looks.
		const uint32_t room = scsp_sound_feed_room_get(feed);
		uint32_t run = BLOCK - feed->offset;

		if (run > count - done) {
			run = count - done;
		}
		if (run > room) {
			run = room;
		}
		if (run == 0) {
			break;
		}

		for (uint32_t part = 0; part < feed->channels; part++) {
			const uint32_t ring = _part_address(feed, part) + SCSP_SOUND_FEED_RING;

			_copy(ring + ((uint32_t)feed->ring_block * BLOCK + feed->offset) * WORD_SIZE, samples[part] + done, run);
			if (feed->ring_block == 0 && feed->offset == 0) {
				// The sample at LEA, which the slot plays into the ring's first (scsp/sound.h).
				*(volatile int16_t *)SOUND_RAM(ring + SCSP_SOUND_FEED_LEA((uint32_t)feed->blocks) * WORD_SIZE) =
				    samples[part][done];
			}
		}
		feed->silent = false;
		done += run;
		feed->offset += run;
		if (feed->offset == BLOCK) {
			feed->offset = 0;
			feed->block++;
			feed->ring_block++;
			if (feed->ring_block == feed->blocks) {
				feed->ring_block = 0;
			}
		}
	}
	return done;
}

int32_t
scsp_sound_feed_start(scsp_sound_feed_t *feed, const scsp_sound_play_t *play)
{
	if (feed == NULL || play == NULL || feed->playing || play->oct < OCT_MIN || play->oct > OCT_MAX ||
	    play->fns > FNS_MAX || play->pan > PAN_MAX) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}
	// What isn't written has to be clear before it's heard.
	if (!_opened(feed) || (int16_t)(_cleared(feed) - feed->blocks) < 0) {
		return SCSP_SOUND_ERROR_NOT_READY;
	}

	uint16_t e[ENTRY_WORDS] = { 0 };

	e[E(SCSP_SOUND_E_OP)] = SCSP_SOUND_OP_FEED_START;
	e[E(SCSP_SOUND_E_SLOT)] = feed->slot;
	e[E(SCSP_SOUND_E_FEED_SLOTS)] = feed->channels;
	e[E(SCSP_SOUND_E_OCT)] = (uint16_t)play->oct;
	e[E(SCSP_SOUND_E_FNS)] = play->fns;
	e[E(SCSP_SOUND_E_LEVEL)] = play->level;
	e[E(SCSP_SOUND_E_PAN)] = (feed->channels == 1) ? play->pan : SCSP_SOUND_FEED_PAN_LEFT;
	e[E(SCSP_SOUND_E_FEED_PAN_2)] = SCSP_SOUND_FEED_PAN_RIGHT;

	const int32_t result = __scsp_sound_queue(e);

	if (result == SCSP_SOUND_OK) {
		feed->playing = true;
	}
	return result;
}

bool
scsp_sound_feed_played_get(const scsp_sound_feed_t *feed)
{
	if (!feed->playing) {
		return false;
	}

	// The last block with something in it: the one being written, or the one before when nothing is in that one.
	const uint16_t last = (feed->offset != 0) ? feed->block : (uint16_t)(feed->block - 1);

	return (int16_t)(_status(feed, 0, SCSP_SOUND_FEED_S_ENTERED) - last) > 0;
}

int32_t
scsp_sound_feed_stop(scsp_sound_feed_t *feed)
{
	if (feed == NULL || feed->channels == 0) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	for (uint32_t part = 0; part < feed->channels; part++) {
		const int32_t result = scsp_sound_stop((uint8_t)(feed->slot + part));

		if (result != SCSP_SOUND_OK) {
			return result;
		}
	}
	feed->open = false;
	feed->playing = false;
	return SCSP_SOUND_OK;
}
