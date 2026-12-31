/**
 *    Name:         scsp_feed.c
 *    Description:  The SH-2 side of the sound driver's feeds (scsp.h, #17): a ring in sound RAM for each channel that
 *                  the program fills while the slots play it, and the two counters it shares with the driver.
 *    Version:      0.4.0
 *    Created:      30-11-2026
 *    Modified:     31-12-2026 (0.4.0: feeds of 8-bit samples, #1265);
 *                  30-12-2026 (0.3.0: blocks shorter than CA's 4096 samples, #1221);
 *                  26-12-2026 (0.2.0: the samples by the SCU's DMA, when the program asks, #1070)
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/cache.h>
#include <cpu/dual.h>
#include <cpu/intc.h>
#include <scsp.h>
#include <scu/dma.h>

#include "scsp-internal.h"

// 32 slots (ST-077-R2 p. 25, Figure 4.2); the pitch's and the pan's ranges (p. 73-74; p. 86, Table 4.28).
#define SLOT_COUNT		32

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

// $10's OCT, a 4-bit two's complement, and FNS, added to 1024 (ST-077-R2 p. 73).
#define OCT_SIGN		8
#define OCT_MASK		15
#define PITCH_ONE		1024
#define WORD_SIZE		2
#define LONG_SHIFT		16
#define LONG_MASK		3

/* The samples by the SCU's DMA (scsp_sound_feed_dma_set(), #1070).
 *
 * The level is 0: levels 1 and 2 are the V-blank-in's (the queue of vdp_dma_enqueue() and the VDP2's registers,
 * vdp_sync.c), whose handler waits for its level with the interrupts masked, and they go before level 0 (SCU User's
 * Manual, Figure 3.13's D0BK: "level 0 is interrupted by a higher level"). Level 0 is also vdp1_sync_put()'s and the
 * program's own, so a feed only takes it when it is unused, and never waits for it. */
#define DMA_LEVEL		0
// One indirect table: a transfer a channel and a block, so four blocks of a stereo sound; what is past it goes by the
// CPU. Sega's bulletin on the SCU (No. 25) asks for the table to begin on a multiple of the power of two that
// holds it: 128 for its 96 bytes.
#define DMA_XFERS		8
#define DMA_TABLE_ALIGN		128
// Fewer go by the CPU: 32 longwords, some 1,080 cycles of the master on the console (33.80 each, #117).
//? What a start costs there isn't measured, so neither is where the DMA begins to pay.
#define DMA_SAMPLES_MIN		64
// Work RAM-H, cached and cache-through: the address less the cache-through bit, by its bits from 25 up (scu/map.h).
// The SCU's DMA doesn't reach work RAM-L (Sega's bulletin on the SCU, No. 04), and the SH-2's own memory (the cache as
// RAM, C0000000H) isn't on its bus.
//? The A-bus (a cartridge's samples) it can read, but the CPU may not touch the A-bus or the B-bus meanwhile (No. 08), so
//? they go by the CPU too.
#define WORK_RAM_H_SHIFT	25
#define WORK_RAM_H		(0x06000000UL >> WORK_RAM_H_SHIFT)

_Static_assert(DMA_XFERS * sizeof(scu_dma_xfer_t) <= DMA_TABLE_ALIGN, "the table's boundary holds it");

static scu_dma_xfer_t _dma_table[DMA_XFERS] __aligned(DMA_TABLE_ALIGN) __uncached;
// A feed's transfer was started and hasn't been seen ended. One at a time, of all the feeds; past the cache, for the slave.
static volatile bool _dma_started __uncached;

static uint32_t
_part_address(const scsp_sound_feed_t *feed, uint32_t part)
{
	// A part of 8-bit samples is a ring of half the bytes: as one of 16-bit blocks of half the samples (#1265).
	const uint32_t samples = (uint32_t)feed->block_samples >> (feed->pcm8b ? 1 : 0);

	return feed->address + part * SCSP_SOUND_FEED_SHORT_PART_SIZE((uint32_t)feed->blocks, samples);
}

// The samples of the whole ring, and where its LEA is.
static uint32_t
_ring_samples(const scsp_sound_feed_t *feed)
{
	return (uint32_t)feed->blocks * feed->block_samples;
}

// Whether a block lasts long enough at a pitch for the driver to follow a short one (scsp/sound.h):
// SCSP_SOUND_FEED_BLOCK_PLAYS output samples by (1024 + FNS) / 1024 by 2^OCT fit in it.
static bool
_block_lasts(const scsp_sound_feed_t *feed, int8_t oct, uint16_t fns)
{
	const uint32_t played = SCSP_SOUND_FEED_BLOCK_PLAYS * (PITCH_ONE + fns);
	const uint32_t block = (uint32_t)feed->block_samples * PITCH_ONE;
	const int32_t octave = (int32_t)((oct + OCT_SIGN) & OCT_MASK) - OCT_SIGN;

	return (octave < 0) ? (played >> -octave) <= block : played <= (block >> octave);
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

// The SH-2 writes sound RAM by words and longwords only, never by bytes (ST-077-R2 3.1, caution (1), p. 19): a piece of
// 8-bit samples that begins or ends inside a word writes it whole.

// count bytes from a byte address. What is before the first in its word stays, read from sound RAM; what is after the
// last isn't written yet, and becomes silence.
void
__scsp_sound_copy8(uint32_t address, const uint8_t *samples, uint32_t count)
{
	if ((address & 1) != 0 && count != 0) {
		volatile uint16_t * const word = (volatile uint16_t *)SOUND_RAM(address - 1);

		*word = (uint16_t)((*word & 0xFF00) | *samples++);
		address++;
		count--;
	}
	if ((address & 2) != 0 && count >= 2) {
		*(volatile uint16_t *)SOUND_RAM(address) = (uint16_t)((samples[0] << 8) | samples[1]);
		samples += 2;
		address += 2;
		count -= 2;
	}

	volatile uint32_t *to = (volatile uint32_t *)SOUND_RAM(address);

	if (((uintptr_t)samples & 3) == 0) {
		const uint32_t *from = (const uint32_t *)(const void *)samples;

		for (uint32_t n = count / 4; n != 0; n--) {
			*to++ = *from++;
		}
		samples = (const uint8_t *)from;
	} else {
		for (uint32_t n = count / 4; n != 0; n--, samples += 4) {
			*to++ = ((uint32_t)samples[0] << 24) | ((uint32_t)samples[1] << 16) | ((uint32_t)samples[2] << 8) |
			    samples[3];
		}
	}

	volatile uint16_t *word = (volatile uint16_t *)to;

	if ((count & 2) != 0) {
		*word++ = (uint16_t)((samples[0] << 8) | samples[1]);
		samples += 2;
	}
	if ((count & 1) != 0) {
		*word = (uint16_t)(samples[0] << 8);
	}
}

// Whether a write may use the DMA: the master (an end's interrupt is its alone), with no interrupt masked, so not from a
// handler, which may have come in the middle of the program's own use of the level; and the level unused.
static bool
_dma_free(void)
{
	if (cpu_intc_mask_get() != 0 || cpu_dual_executor_get() != CPU_MASTER || scsp_sound_feed_dma_busy_get()) {
		return false;
	}
	return scu_dma_level_unused_get() == DMA_LEVEL;
}

// Puts samples in the table, from the first one on a longword's boundary to the last that fills one, and copies the
// others, one at each end at most, before the DMA starts. False when they aren't for the DMA: the caller copies them.
// The SCU moves longwords, and a start or an end off their boundary it moves in bytes (SCU User's Manual, Figure 2.1).
//? What it does on the console with one end off it and the other on it isn't measured: those go by the CPU.
static bool
_dma_add(uint32_t *xfers, uint32_t address, const int16_t *samples, uint32_t count)
{
	const uintptr_t from = (uintptr_t)samples;

	if (*xfers == DMA_XFERS || count < DMA_SAMPLES_MIN || ((address ^ from) & LONG_MASK) != 0 ||
	    ((from & ~CPU_CACHE_THROUGH) >> WORK_RAM_H_SHIFT) != WORK_RAM_H) {
		return false;
	}

	const uint32_t head = (address & WORD_SIZE) / WORD_SIZE;
	const uint32_t body = (count - head) & ~1UL;

	_copy(address, samples, head);
	_copy(address + (head + body) * WORD_SIZE, &samples[head + body], count - head - body);
	// The samples are in memory: the SH-2's cache writes through (SH7604 hardware manual 8.4.2, p. 219).
	_dma_table[*xfers] = (scu_dma_xfer_t) {
		.len = body * WORD_SIZE,
		.dst = SOUND_RAM(address + head * WORD_SIZE),
		.src = CPU_CACHE_THROUGH | (uint32_t)(uintptr_t)&samples[head]
	};
	(*xfers)++;
	return true;
}

// Starts the transfers, or copies them if a handler has taken the level since _dma_free(). Whether it started them.
static bool
_dma_start(uint32_t xfers)
{
	const uint32_t last = xfers - 1;

	const scu_dma_handle_t handle = {
		.dnw = CPU_CACHE_THROUGH | (uint32_t)(uintptr_t)_dma_table,
		.dnad = SCU_DMA_DNAD_RA | SCU_DMA_STRIDE_2_BYTES,
		.dnmd = SCU_DMA_DNMD_MOD
	};
	const uint32_t mask = cpu_intc_mask_get();

	_dma_table[last].src |= SCU_DMA_INDIRECT_TABLE_END;
	// No handler sees the transfer running and not told: one that stops a feed waits for it.
	cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);

	const bool start = !_dma_started && scu_dma_level_unused_get() == DMA_LEVEL;

	if (start) {
		scu_dma_config_start(DMA_LEVEL, &handle, NULL, NULL);
		_dma_started = true;
	}
	cpu_intc_mask_set(mask);
	if (!start) {
		_dma_table[last].src &= ~SCU_DMA_INDIRECT_TABLE_END;
		for (uint32_t i = 0; i < xfers; i++) {
			_copy(_dma_table[i].dst - SOUND_RAM(0), (const int16_t *)(uintptr_t)_dma_table[i].src, _dma_table[i].len / WORD_SIZE);
		}
	}
	return start;
}

// A feed's sound RAM, of 16 bits a sample or of 8 (#1265).
static inline __always_inline int32_t
_alloc(scsp_sound_feed_t *feed, uint8_t channels, uint8_t blocks, uint16_t samples, bool pcm8b)
{
	if (feed == NULL || channels < 1 || channels > SCSP_SOUND_FEED_CHANNELS_MAX ||
	    blocks < SCSP_SOUND_FEED_BLOCKS_MIN || blocks > SCSP_SOUND_FEED_BLOCKS_MAX ||
	    samples < SCSP_SOUND_FEED_BLOCK_MIN || samples > SCSP_SOUND_RING_BLOCK ||
	    samples % SCSP_SOUND_FEED_BLOCK_MIN != 0) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}
	// No sound RAM at all is free only before scsp_sound_init(), or when it's full to the last byte.
	if (scsp_sound_free_get() == 0) {
		return SCSP_SOUND_ERROR_NOT_LOADED;
	}

	const uint32_t address = __scsp_sound_take(channels *
	    SCSP_SOUND_FEED_SHORT_PART_SIZE((uint32_t)blocks, (uint32_t)samples >> (pcm8b ? 1 : 0)));

	if (address == 0) {
		return SCSP_SOUND_ERROR_NO_ROOM;
	}

	*feed = (scsp_sound_feed_t) {
		.address = address,
		.channels_max = channels,
		.blocks = blocks,
		.block_samples = samples,
		.pcm8b = pcm8b
	};
	// So the status of a part never opened isn't taken for a play's: no turn is 0.
	for (uint32_t part = 0; part < channels; part++) {
		*(volatile uint16_t *)SOUND_RAM(_part_address(feed, part) + SCSP_SOUND_FEED_S_TURN) = 0;
	}
	return SCSP_SOUND_OK;
}

int32_t
scsp_sound_feed_short_alloc(scsp_sound_feed_t *feed, uint8_t channels, uint8_t blocks, uint16_t samples)
{
	return _alloc(feed, channels, blocks, samples, false);
}

int32_t
scsp_sound_feed_alloc(scsp_sound_feed_t *feed, uint8_t channels, uint8_t blocks)
{
	return scsp_sound_feed_short_alloc(feed, channels, blocks, SCSP_SOUND_RING_BLOCK);
}

int32_t
scsp_sound_feed_pcm8_alloc(scsp_sound_feed_t *feed, uint8_t channels, uint8_t blocks)
{
	return _alloc(feed, channels, blocks, SCSP_SOUND_RING_BLOCK, true);
}

int32_t
scsp_sound_feed_open(scsp_sound_feed_t *feed, uint8_t slot, uint8_t channels)
{
	if (feed == NULL || feed->address == 0 || channels < 1 || channels > feed->channels_max ||
	    slot + channels > SLOT_COUNT) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	// The driver clears the ring: nothing of the play before may come after that.
	scsp_sound_feed_dma_wait();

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
	feed->dma_samples = 0;
	feed->turn++;
	if (feed->turn == 0) {
		feed->turn++;
	}

	for (uint32_t part = 0; part < channels; part++) {
		const uint32_t address = _part_address(feed, part);
		uint16_t e[ENTRY_WORDS] = { 0 };

		e[E(SCSP_SOUND_E_OP)] = SCSP_SOUND_OP_FEED_OPEN;
		e[E(SCSP_SOUND_E_SLOT)] = (uint16_t)(slot + part);
		e[E(SCSP_SOUND_E_FLAGS)] = feed->pcm8b ? SCSP_SOUND_F_PCM8B : 0;
		e[E(SCSP_SOUND_E_SA_HI)] = (uint16_t)(address >> ADDRESS_HI_SHIFT);
		e[E(SCSP_SOUND_E_SA_LO)] = (uint16_t)(address & ADDRESS_LO_MASK);
		e[E(SCSP_SOUND_E_FEED_BLOCKS)] = feed->blocks;
		e[E(SCSP_SOUND_E_FEED_TURN)] = feed->turn;
		e[E(SCSP_SOUND_E_FEED_SAMPLES)] = feed->block_samples;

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

	return (blocks > 0) ? (uint32_t)blocks * feed->block_samples - feed->offset : 0;
}

uint32_t
scsp_sound_feed_ahead_get(const scsp_sound_feed_t *feed)
{
	if (!feed->playing) {
		return (uint32_t)feed->block * feed->block_samples + feed->offset;
	}

	// From the end of the block the slot is in: what is left of that one isn't known.
	const int16_t blocks = (int16_t)(feed->block - _status(feed, 0, SCSP_SOUND_FEED_S_ENTERED) - 1);

	return (blocks >= 0) ? (uint32_t)blocks * feed->block_samples + feed->offset : 0;
}

uint16_t
scsp_sound_feed_entered_get(const scsp_sound_feed_t *feed)
{
	return _opened(feed) ? _status(feed, 0, SCSP_SOUND_FEED_S_ENTERED) : 0;
}

void
scsp_sound_feed_dma_set(scsp_sound_feed_t *feed, bool dma)
{
	feed->dma = dma;
}

bool
scsp_sound_feed_dma_busy_get(void)
{
	if (!_dma_started) {
		return false;
	}
	// DSTA alone tells: an end's interrupt can come late or not at all. With another's transfer on the level by now this
	// says yes until that one ends.
	if (scu_dma_level_busy(DMA_LEVEL) != 0) {
		return true;
	}
	// Janus's own flag of the level, for its next user.
	scu_dma_level_wait(DMA_LEVEL);
	_dma_started = false;
	return false;
}

void
scsp_sound_feed_dma_wait(void)
{
	while (scsp_sound_feed_dma_busy_get()) {
	}
}

// scsp_sound_feed_write() and _pcm8_write(), each with its width a constant. 8-bit samples go by the CPU.
static inline __always_inline uint32_t
_write(scsp_sound_feed_t *feed, const void * const *samples, uint32_t count, const bool pcm8b)
{
	const bool dma = !pcm8b && feed->dma && _dma_free();
	uint32_t dma_samples = 0;
	uint32_t xfers = 0;
	uint32_t done = 0;

	while (done < count) {
		// Looked at again for each block, so no more than a block's copy is written between two looks.
		const uint32_t room = scsp_sound_feed_room_get(feed);
		uint32_t run = feed->block_samples - feed->offset;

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
			const uint32_t at = (uint32_t)feed->ring_block * feed->block_samples + feed->offset;
			// The sample at LEA, which the slot plays into the ring's first (scsp/sound.h).
			const bool first = (feed->ring_block == 0 && feed->offset == 0);

			if (pcm8b) {
				const uint8_t * const from = (const uint8_t *)samples[part] + done;

				__scsp_sound_copy8(ring + at, from, run);
				if (first) {
					// Its word: the byte after it is nobody's.
					__scsp_sound_copy8(ring + _ring_samples(feed), from, 1);
				}
				continue;
			}

			const int16_t * const from = (const int16_t *)samples[part] + done;
			const uint32_t to = ring + at * WORD_SIZE;

			if (!dma || !_dma_add(&xfers, to, from, run)) {
				_copy(to, from, run);
			} else if (part == 0) {
				dma_samples += run;
			}
			if (first) {
				*(volatile int16_t *)SOUND_RAM(ring + _ring_samples(feed) * WORD_SIZE) = *from;
			}
		}
		feed->silent = false;
		done += run;
		feed->offset += run;
		if (feed->offset == feed->block_samples) {
			feed->offset = 0;
			feed->block++;
			feed->ring_block++;
			if (feed->ring_block == feed->blocks) {
				feed->ring_block = 0;
			}
		}
	}
	// The blocks written are the feed's own count, which the driver doesn't read: it clears a block only once the slot
	// has left it, and the slot is a whole block, 93 ms, behind the nearest one written here (scsp/sound.h). So nothing
	// has to be told at the transfer's end but the key on, which waits for it (scsp_sound_feed_start()).
	if (xfers != 0 && _dma_start(xfers)) {
		feed->dma_samples += dma_samples;
	}
	return done;
}

uint32_t
scsp_sound_feed_write(scsp_sound_feed_t *feed, const int16_t * const *samples, uint32_t count)
{
	return _write(feed, (const void * const *)samples, count, false);
}

uint32_t
scsp_sound_feed_pcm8_write(scsp_sound_feed_t *feed, const int8_t * const *samples, uint32_t count)
{
	return _write(feed, (const void * const *)samples, count, true);
}

int32_t
scsp_sound_feed_start(scsp_sound_feed_t *feed, const scsp_sound_play_t *play)
{
	if (feed == NULL || play == NULL || feed->playing || play->oct < SCSP_SOUND_OCT_MIN || play->oct > SCSP_SOUND_OCT_MAX ||
	    play->fns > SCSP_SOUND_FNS_MAX || play->pan > SCSP_SOUND_PAN_MAX ||
	    (feed->block_samples < SCSP_SOUND_RING_BLOCK && !_block_lasts(feed, play->oct, play->fns))) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}
	// What isn't written has to be clear before it's heard, and what is written, there.
	if (scsp_sound_feed_dma_busy_get() || !_opened(feed) || (int16_t)(_cleared(feed) - feed->blocks) < 0) {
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

	// After a stop the samples are the program's again, and sound RAM scsp_sound_init()'s.
	scsp_sound_feed_dma_wait();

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
