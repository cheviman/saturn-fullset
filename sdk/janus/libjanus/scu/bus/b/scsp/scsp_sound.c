/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

/**
 *    Name:         scsp_sound.c
 *    Description:  The SH-2 side of Janus's sound driver (scsp.h): it loads the 68000 driver into sound
 *                  RAM, copies samples after it (a long one with its ring, #175), and sends commands through
 *                  the mailbox (scsp/sound.h); a song's image (scsp/song.h, #107) loads as a sample does.
 *    Version:      0.8.0
 *    Created:      23-11-2026
 *    Modified:     28-12-2026 (0.8.0: scsp_sound_sample_ring_take, #1130);
 *                  26-12-2026 (0.7.0: scsp_sound_play_together, #1064);
 *                  24-12-2026 (0.6.0: scsp_sound_sample_take and scsp_sound_sample_write, #1020);
 *                  24-12-2026 (0.5.0: scsp_sound_pitch_set and scsp_sound_changes_set, #999);
 *                  22-12-2026 (0.4.4: the DSP's program cleared by scsp_dsp_stop(), scsp_dsp.c, #973);
 *                  02-12-2026 (#388: scsp_sound_loaded)
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include <scsp.h>
#include <smpc/smc.h>
#include <scu/map.h>

#include "scsp-internal.h"

// The driver's image, put there by saturn_add_sound_driver; 4-aligned, even size.
extern const uint8_t janus_sound_driver_m68k[];
extern const uint8_t janus_sound_driver_m68k_end[];

// ST-077-R2 p. 5 and p. 28-29: the common control register (SCSP(0x400)).
#define SCSP_COMMON_CONTROL 0x400
#define SCSP_MEM4MB (1 << 9)	// 1: sound RAM is 4 Mbit (p. 5).
#define SCSP_MVOL_MAX 0xF	// MVOL: the loudest (p. 28-29).

// ST-077-R2 p. 37: a 16-bit sample's SA must be even, so samples are aligned to 4 bytes.
#define SAMPLE_ALIGN 4

// ST-077-R2 p. 37: SA is a 20-bit byte address; the low 16 bits go in SA_LO, the top 4 in SA_HI.
#define SCSP_SOUND_SA_LO_MASK 0xFFFF
#define SCSP_SOUND_SA_HI_SHIFT 16

// ST-077-R2 p. 73: OCT is a 4-bit two's complement.
#define SCSP_SOUND_OCT_MASK 0xF
#define SCSP_SOUND_OCT_SHIFT 11

// CHANGE's level word: DIPAN over TL (scsp/sound.h).
#define SCSP_SOUND_C_PAN_SHIFT 8

// The driver's end in the image is a big-endian long, read as two words, high first.
#define WORD_SHIFT 16
#define BYTE_SHIFT 8

// An entry is 16 words (0x20 bytes).
#define SCSP_SOUND_ENTRY_WORDS (SCSP_SOUND_ENTRY_SIZE / 2)

// A word of an entry, by its byte offset in scsp/sound.h.
#define E(off) ((off) / 2)

// A word of a song's header, by its byte offset in scsp/song.h; a long is two, high first.
#define H(off) ((off) / 2)

static uint32_t _next;

// What scsp_sound_init() tells first (scsp.h, #409).
static scsp_sound_init_hook_t _init_hook = NULL;

void
scsp_sound_init_hook_set(scsp_sound_init_hook_t hook)
{
	_init_hook = hook;
}

// How many times scsp_sound_init() was called (__scsp_sound_starts()).
static volatile uint32_t _starts;

uint32_t
__scsp_sound_starts(void)
{
	return _starts;
}

// How many sounds each slot was given to (__scsp_sound_takes()).
static uint16_t _takes[SCSP_SLOT_COUNT];

uint16_t
__scsp_sound_takes(uint8_t slot)
{
	return _takes[slot];
}

// An entry is being written (scsp_sound_queueing()).
static volatile bool _queueing;

bool
scsp_sound_queueing(void)
{
	return _queueing;
}

// Copies an entry's 16 words into its place in the queue, without moving HEAD.
static inline void __always_inline
_entry_copy(uint16_t index, const uint16_t *words)
{
	volatile uint16_t *entry = (volatile uint16_t *)SOUND_RAM(SCSP_SOUND_MAILBOX + SCSP_SOUND_MB_QUEUE +
	    index * SCSP_SOUND_ENTRY_SIZE);

	// All 16 words: the driver reads only the ones its command names, and a stale word stays out of the entry.
	for (uint16_t i = 0; i < SCSP_SOUND_ENTRY_WORDS; i++) {
		entry[i] = words[i];
	}
}

// Writes one entry and moves HEAD on.
static int32_t
_entry_write(const uint16_t *words)
{
	if (_next == 0) {
		return SCSP_SOUND_ERROR_NOT_LOADED;
	}

	volatile uint16_t *mb = (volatile uint16_t *)SOUND_RAM(SCSP_SOUND_MAILBOX);
	uint16_t head = mb[SCSP_SOUND_MB_HEAD / 2];
	uint16_t tail = mb[SCSP_SOUND_MB_TAIL / 2];

	// Reduce head modulo the length first: a read at the length or more is invalid.
	head %= SCSP_SOUND_QUEUE_LENGTH;

	if ((head + 1) % SCSP_SOUND_QUEUE_LENGTH == tail) {
		return SCSP_SOUND_ERROR_QUEUE_FULL;
	}

	_entry_copy(head, words);

	// Only then move HEAD on.
	mb[SCSP_SOUND_MB_HEAD / 2] = (head + 1) % SCSP_SOUND_QUEUE_LENGTH;

	return SCSP_SOUND_OK;
}

// Queues one entry: its 16 words as the command gives them, 0 in the words it doesn't use.
static int32_t
scsp_sound_queue_entry(const uint16_t *words)
{
	// Several in one call (scsp_sound_changes_set()) hold it from the first to the last.
	const bool held = _queueing;

	_queueing = true;

	const int32_t result = _entry_write(words);
	const uint16_t op = words[E(SCSP_SOUND_E_OP)];

	if (result == SCSP_SOUND_OK && (op == SCSP_SOUND_OP_PLAY || op == SCSP_SOUND_OP_STREAM ||
	    op == SCSP_SOUND_OP_FEED_OPEN)) {
		_takes[words[E(SCSP_SOUND_E_SLOT)]]++;
	}
	_queueing = held;
	return result;
}

int32_t
__scsp_sound_queue(const uint16_t *words)
{
	return scsp_sound_queue_entry(words);
}

uint32_t
__scsp_sound_take(uint32_t bytes)
{
	if (bytes > scsp_sound_free_get()) {
		return 0;
	}

	const uint32_t address = _next;

	_next += bytes;
	return address;
}

void
scsp_sound_init(void)
{
	// What keeps sound RAM of its own lets it go while the driver it plays with still runs (#409): a feed would
	// otherwise go on writing its ring over the samples loaded after this. Taken off first, so it's told once.
	if (_init_hook != NULL) {
		const scsp_sound_init_hook_t hook = _init_hook;

		_init_hook = NULL;
		hook();
	}

	// Before the sound RAM is anyone else's: an update in an interrupt handler looks at it (scsp_pcm.c).
	_starts++;

	// The 68000 stopped before its memory is written: the BIOS's driver must not run on half a copy.
	smpc_smc_sndoff_call();

	// The DSP goes on with the 68000 stopped, and the BIOS's program writes its ring buffer over the samples
	// (scsp_dsp.c has the measure). It is stopped here, before anything is loaded, and not by the driver: that
	// would leave samples loaded with the 68000 stopped (or not yet started) under the DSP's writes.
	scsp_dsp_stop();

	*(volatile uint16_t *)SCSP(SCSP_COMMON_CONTROL) = SCSP_MEM4MB | SCSP_MVOL_MAX;

	const uint8_t *src = janus_sound_driver_m68k;
	const uint8_t *end = janus_sound_driver_m68k_end;
	volatile uint16_t *dst = (volatile uint16_t *)SOUND_RAM(0);
	uint32_t size = (uint32_t)(end - src);

	for (uint32_t i = 0; i < size / 2; i++) {
		dst[i] = (uint16_t)(src[2 * i] << BYTE_SHIFT | src[2 * i + 1]);
	}

	// Read the long at SCSP_SOUND_MB_DRIVER_END from the image (big endian: high word first).
	uint16_t driver_end_hi = (uint16_t)(src[SCSP_SOUND_MAILBOX + SCSP_SOUND_MB_DRIVER_END] << BYTE_SHIFT |
	    src[SCSP_SOUND_MAILBOX + SCSP_SOUND_MB_DRIVER_END + 1]);
	uint16_t driver_end_lo = (uint16_t)(src[SCSP_SOUND_MAILBOX + SCSP_SOUND_MB_DRIVER_END + 2] << BYTE_SHIFT |
	    src[SCSP_SOUND_MAILBOX + SCSP_SOUND_MB_DRIVER_END + 3]);
	uint32_t driver_end = ((uint32_t)driver_end_hi << WORD_SHIFT) | driver_end_lo;

	// Round up to SAMPLE_ALIGN.
	_next = (driver_end + (SAMPLE_ALIGN - 1)) & ~(SAMPLE_ALIGN - 1);

	smpc_smc_sndon_call();
}

uint32_t
scsp_sound_free_get(void)
{
	if (_next == 0) {
		return 0;
	}
	return SCSP_SOUND_RAM_SIZE - _next;
}

// Whether data can hold samples of the width: 16-bit ones are read as words.
static bool
_data_right(const void *data, bool pcm8b)
{
	return data != NULL && (pcm8b || ((uintptr_t)data & 1) == 0);
}

// The sound RAM a long sample's ring of this width takes.
static uint32_t
_ring_room(bool pcm8b)
{
	const uint32_t bytes = pcm8b ? SCSP_SOUND_RING_SAMPLES : SCSP_SOUND_RING_SAMPLES * 2;

	return (bytes + (SAMPLE_ALIGN - 1)) & ~(SAMPLE_ALIGN - 1);
}

int32_t
scsp_sound_sample_take(scsp_sound_sample_t *sample, uint32_t length, bool pcm8b)
{
	if (_next == 0) {
		return SCSP_SOUND_ERROR_NOT_LOADED;
	}

	if (sample == NULL || length == 0) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	// Compared in samples before the bytes are worked out: length * 2 wraps for a length past 2^31.
	const uint32_t free_bytes = scsp_sound_free_get();
	if (length > (pcm8b ? free_bytes : free_bytes / 2)) {
		return SCSP_SOUND_ERROR_NO_ROOM;
	}
	const uint32_t bytes = pcm8b ? length : length * 2;

	// A sample longer than a slot reaches takes its ring right after it (scsp.h, #175). free_bytes is a multiple
	// of SAMPLE_ALIGN (so is _next), so the sample's room, bytes rounded up, fits in it.
	const uint32_t sample_room = (bytes + (SAMPLE_ALIGN - 1)) & ~(SAMPLE_ALIGN - 1);
	uint32_t ring_room = 0;
	if (length > SCSP_SOUND_SAMPLES_MAX) {
		ring_room = _ring_room(pcm8b);
		if (ring_room > free_bytes - sample_room) {
			return SCSP_SOUND_ERROR_NO_ROOM;
		}
	}

	sample->address = _next;
	sample->length = length;
	sample->pcm8b = pcm8b;
	// The driver fills the ring when the sample plays: nothing to copy into it now.
	sample->ring = (ring_room != 0) ? _next + sample_room : 0;

	_next += sample_room + ring_room;

	return SCSP_SOUND_OK;
}

// Whether the sample's room is in the sound RAM taken since the driver was loaded: one scsp_sound_init() forgot, or
// that no call here filled, may lie over the driver or in the room of the next sample.
static bool
_room_taken(const scsp_sound_sample_t *sample)
{
	if (sample->address == 0 || sample->address >= _next || (sample->address & 1) != 0) {
		return false;
	}

	const uint32_t bytes = _next - sample->address;

	return sample->length <= (sample->pcm8b ? bytes : bytes / 2);
}

int32_t
scsp_sound_sample_write(const scsp_sound_sample_t *sample, uint32_t offset, const void *data, uint32_t length)
{
	if (_next == 0) {
		return SCSP_SOUND_ERROR_NOT_LOADED;
	}

	if (sample == NULL || length == 0 || !_data_right(data, sample->pcm8b) || !_room_taken(sample)) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	// Taken from the length and not added to offset, which could wrap.
	if (offset > sample->length || length > sample->length - offset) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	if (!sample->pcm8b) {
		volatile uint16_t *dst16 = (volatile uint16_t *)SOUND_RAM(sample->address) + offset;
		const uint16_t *src16 = (const uint16_t *)data;

		for (uint32_t i = 0; i < length; i++) {
			dst16[i] = src16[i];
		}
		return SCSP_SOUND_OK;
	}

	// The main CPU can't access sound RAM by bytes, only by words (ST-077-R2 3.1, caution (1), p. 19). So a piece
	// that begins or ends inside a word writes that word whole, with the byte that isn't its own as it was, read
	// from sound RAM: the piece beside it may be there already.
	const uint8_t *src8 = (const uint8_t *)data;
	volatile uint16_t *dst = (volatile uint16_t *)SOUND_RAM(sample->address) + offset / 2;
	uint32_t i = 0;

	if ((offset & 1) != 0) {
		*dst = (uint16_t)((*dst & 0xFF00) | src8[0]);
		dst++;
		i = 1;
	}
	for (; i + 1 < length; i += 2) {
		*dst++ = (uint16_t)(src8[i] << BYTE_SHIFT | src8[i + 1]);
	}
	if (i < length) {
		// Past the sample's own end there is no piece: 0, whatever was in sound RAM.
		const uint16_t beside = (offset + length < sample->length) ? (*dst & 0x00FF) : 0;

		*dst = (uint16_t)(src8[i] << BYTE_SHIFT | beside);
	}

	return SCSP_SOUND_OK;
}

int32_t
scsp_sound_sample_load(scsp_sound_sample_t *sample, const void *data, uint32_t length, bool pcm8b)
{
	if (_next == 0) {
		return SCSP_SOUND_ERROR_NOT_LOADED;
	}

	// Before the room is taken: a load that fails takes none.
	if (!_data_right(data, pcm8b)) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	const int32_t result = scsp_sound_sample_take(sample, length, pcm8b);

	return (result == SCSP_SOUND_OK) ? scsp_sound_sample_write(sample, 0, data, length) : result;
}

int32_t
scsp_sound_sample_ring_take(scsp_sound_sample_t *other, const scsp_sound_sample_t *sample)
{
	if (_next == 0) {
		return SCSP_SOUND_ERROR_NOT_LOADED;
	}

	// A short sample needs no ring: it plays from its own place, on as many slots as asked.
	if (other == NULL || sample == NULL || sample->length <= SCSP_SOUND_SAMPLES_MAX || sample->ring == 0 ||
	    !_room_taken(sample)) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	const uint32_t ring = __scsp_sound_take(_ring_room(sample->pcm8b));

	if (ring == 0) {
		return SCSP_SOUND_ERROR_NO_ROOM;
	}

	// The driver tells streams apart by their ring (stream_prepare(), sdk/sound/driver.c): nothing else differs.
	*other = *sample;
	other->ring = ring;

	return SCSP_SOUND_OK;
}

// The entry of sample's play on slot, PLAY or STREAM by the sample's length: its 16 words into e, or the error of an
// argument, and then e isn't written.
static int32_t
_play_entry(uint16_t *e, uint8_t slot, const scsp_sound_sample_t *sample, const scsp_sound_play_t *play)
{
	if (slot >= SCSP_SLOT_COUNT || sample == NULL || play == NULL) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	if (play->oct < SCSP_SOUND_OCT_MIN || play->oct > SCSP_SOUND_OCT_MAX) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	if (play->fns > SCSP_SOUND_FNS_MAX) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	if (play->pan > SCSP_SOUND_PAN_MAX) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	if (sample->length == 0) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	// A sample longer than a slot reaches plays through its ring: one without a ring wasn't loaded as one.
	const bool stream = (sample->length > SCSP_SOUND_SAMPLES_MAX);
	if (stream && sample->ring == 0) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	if (play->loop && play->loop_start >= sample->length) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	// A long sample's loop from its last sample has no length: the last sample is the loop's first again, so
	// nothing is left between them for the ring to go round (the driver refuses it too, sdk/sound/driver.c).
	if (stream && play->loop && play->loop_start >= sample->length - 1) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	uint16_t flags = 0;
	if (sample->pcm8b) {
		flags |= SCSP_SOUND_F_PCM8B;
	}
	if (play->loop) {
		flags |= SCSP_SOUND_F_LOOP;
	}

	const uint32_t loop_start = play->loop ? play->loop_start : 0;

	for (uint32_t i = 0; i < SCSP_SOUND_ENTRY_WORDS; i++) {
		e[i] = 0;
	}

	e[E(SCSP_SOUND_E_OP)] = stream ? SCSP_SOUND_OP_STREAM : SCSP_SOUND_OP_PLAY;
	e[E(SCSP_SOUND_E_SLOT)] = slot;
	e[E(SCSP_SOUND_E_FLAGS)] = flags;
	e[E(SCSP_SOUND_E_SA_HI)] = (uint16_t)(sample->address >> SCSP_SOUND_SA_HI_SHIFT);
	e[E(SCSP_SOUND_E_SA_LO)] = (uint16_t)(sample->address & SCSP_SOUND_SA_LO_MASK);
	e[E(SCSP_SOUND_E_LSA)] = (uint16_t)(loop_start & SCSP_SOUND_SA_LO_MASK);
	e[E(SCSP_SOUND_E_OCT)] = (uint16_t)play->oct;
	e[E(SCSP_SOUND_E_FNS)] = play->fns;
	e[E(SCSP_SOUND_E_LEVEL)] = play->level;
	e[E(SCSP_SOUND_E_PAN)] = play->pan;

	if (stream) {
		e[E(SCSP_SOUND_E_LENGTH_HI)] = (uint16_t)(sample->length >> SCSP_SOUND_SA_HI_SHIFT);
		e[E(SCSP_SOUND_E_LENGTH_LO)] = (uint16_t)(sample->length & SCSP_SOUND_SA_LO_MASK);
		e[E(SCSP_SOUND_E_LOOP_HI)] = (uint16_t)(loop_start >> SCSP_SOUND_SA_HI_SHIFT);
		e[E(SCSP_SOUND_E_RING_HI)] = (uint16_t)(sample->ring >> SCSP_SOUND_SA_HI_SHIFT);
		e[E(SCSP_SOUND_E_RING_LO)] = (uint16_t)(sample->ring & SCSP_SOUND_SA_LO_MASK);
	} else {
		e[E(SCSP_SOUND_E_LEA)] = (uint16_t)(sample->length - 1);
	}

	return SCSP_SOUND_OK;
}

int32_t
scsp_sound_play(uint8_t slot, const scsp_sound_sample_t *sample, const scsp_sound_play_t *play)
{
	uint16_t e[SCSP_SOUND_ENTRY_WORDS];
	const int32_t result = _play_entry(e, slot, sample, play);

	return (result == SCSP_SOUND_OK) ? scsp_sound_queue_entry(e) : result;
}

// Queues a command of an opcode, a slot, a level and a pan: STOP, LEVEL and EFFECT.
static int32_t
scsp_sound_queue_slot(uint16_t op, uint16_t slot, uint16_t level, uint16_t pan)
{
	uint16_t e[SCSP_SOUND_ENTRY_WORDS] = { 0 };

	e[E(SCSP_SOUND_E_OP)] = op;
	e[E(SCSP_SOUND_E_SLOT)] = slot;
	e[E(SCSP_SOUND_E_LEVEL)] = level;
	e[E(SCSP_SOUND_E_PAN)] = pan;

	return scsp_sound_queue_entry(e);
}

int32_t
scsp_sound_stop(uint8_t slot)
{
	if (slot >= SCSP_SLOT_COUNT) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	return scsp_sound_queue_slot(SCSP_SOUND_OP_STOP, slot, 0, 0);
}

int32_t
scsp_sound_level_set(uint8_t slot, uint8_t level, uint8_t pan)
{
	if (slot >= SCSP_SLOT_COUNT || pan > SCSP_SOUND_PAN_MAX) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	return scsp_sound_queue_slot(SCSP_SOUND_OP_LEVEL, slot, level, pan);
}

// The commands the queue has room for now. The driver only takes them off, so there is never less.
static uint32_t
scsp_sound_queue_room(void)
{
	volatile uint16_t *mb = (volatile uint16_t *)SOUND_RAM(SCSP_SOUND_MAILBOX);
	const uint32_t head = mb[SCSP_SOUND_MB_HEAD / 2] % SCSP_SOUND_QUEUE_LENGTH;
	const uint32_t tail = mb[SCSP_SOUND_MB_TAIL / 2];

	return (tail + SCSP_SOUND_QUEUE_LENGTH - 1 - head) % SCSP_SOUND_QUEUE_LENGTH;
}

// Whether part i of a group can go with the ones before it: a slot plays one sample, and a long sample, whose ring the
// driver fills for one slot, plays on one.
static bool
_part_right(const scsp_sound_part_t *parts, uint32_t i)
{
	const scsp_sound_sample_t * const sample = parts[i].sample;

	for (uint32_t j = 0; j < i; j++) {
		if (parts[j].slot == parts[i].slot) {
			return false;
		}
		if (sample->length > SCSP_SOUND_SAMPLES_MAX && parts[j].sample->length > SCSP_SOUND_SAMPLES_MAX &&
		    parts[j].sample->ring == sample->ring) {
			return false;
		}
	}
	return true;
}

int32_t
scsp_sound_play_together(const scsp_sound_part_t *parts, uint32_t count)
{
	uint16_t e[SCSP_SOUND_ENTRY_WORDS];

	if (_next == 0) {
		return SCSP_SOUND_ERROR_NOT_LOADED;
	}

	if (parts == NULL || count == 0 || count > SCSP_SOUND_TOGETHER_MAX) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	for (uint32_t i = 0; i < count; i++) {
		const int32_t error = _play_entry(e, parts[i].slot, parts[i].sample, &parts[i].play);

		if (error != SCSP_SOUND_OK) {
			return error;
		}
		if (!_part_right(parts, i)) {
			return SCSP_SOUND_ERROR_ARGUMENT;
		}
	}

	const bool held = _queueing;

	_queueing = true;

	// A HOLD for each part, and the START.
	if (count + 1 > scsp_sound_queue_room()) {
		_queueing = held;
		return SCSP_SOUND_ERROR_QUEUE_FULL;
	}

	volatile uint16_t *mb = (volatile uint16_t *)SOUND_RAM(SCSP_SOUND_MAILBOX);
	uint32_t head = mb[SCSP_SOUND_MB_HEAD / 2] % SCSP_SOUND_QUEUE_LENGTH;

	for (uint32_t i = 0; i < count; i++) {
		(void)_play_entry(e, parts[i].slot, parts[i].sample, &parts[i].play);
		e[E(SCSP_SOUND_E_OP)] = (e[E(SCSP_SOUND_E_OP)] == SCSP_SOUND_OP_STREAM) ? SCSP_SOUND_OP_HOLD_STREAM :
		    SCSP_SOUND_OP_HOLD;
		_entry_copy((uint16_t)head, e);
		head = (head + 1) % SCSP_SOUND_QUEUE_LENGTH;
		_takes[parts[i].slot]++;
	}

	for (uint32_t i = 0; i < SCSP_SOUND_ENTRY_WORDS; i++) {
		e[i] = 0;
	}
	e[E(SCSP_SOUND_E_OP)] = SCSP_SOUND_OP_START;
	_entry_copy((uint16_t)head, e);

	// HEAD once, past the whole group: the driver takes it in one go, with nothing of its own between (scsp/sound.h).
	mb[SCSP_SOUND_MB_HEAD / 2] = (uint16_t)((head + 1) % SCSP_SOUND_QUEUE_LENGTH);

	_queueing = held;
	return SCSP_SOUND_OK;
}

int32_t
scsp_sound_pitch_set(uint8_t slot, int8_t oct, uint16_t fns)
{
	const scsp_sound_change_t change = { .slot = slot, .pitch = true, .oct = oct, .fns = fns };

	return scsp_sound_changes_set(&change, 1);
}

int32_t
scsp_sound_changes_set(const scsp_sound_change_t *changes, uint32_t count)
{
	if (_next == 0) {
		return SCSP_SOUND_ERROR_NOT_LOADED;
	}

	if (changes == NULL || count == 0) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	for (uint32_t i = 0; i < count; i++) {
		const scsp_sound_change_t * const change = &changes[i];

		if (change->slot >= SCSP_SLOT_COUNT || (!change->pitch && !change->place)) {
			return SCSP_SOUND_ERROR_ARGUMENT;
		}

		if (change->pitch && (change->oct < SCSP_SOUND_OCT_MIN || change->oct > SCSP_SOUND_OCT_MAX ||
		    change->fns > SCSP_SOUND_FNS_MAX)) {
			return SCSP_SOUND_ERROR_ARGUMENT;
		}

		if (change->place && change->pan > SCSP_SOUND_PAN_MAX) {
			return SCSP_SOUND_ERROR_ARGUMENT;
		}
	}

	// All or none: half a chord bent would be heard. A handler that asks scsp_sound_queueing() takes none of the room
	// counted here until the last one is in.
	_queueing = true;

	if (count > SCSP_SOUND_CHANGES_MAX * scsp_sound_queue_room()) {
		_queueing = false;
		return SCSP_SOUND_ERROR_QUEUE_FULL;
	}

	for (uint32_t i = 0; i < count; i += SCSP_SOUND_CHANGES_MAX) {
		const uint32_t left = count - i;
		const uint32_t some = (left < SCSP_SOUND_CHANGES_MAX) ? left : SCSP_SOUND_CHANGES_MAX;
		uint16_t e[SCSP_SOUND_ENTRY_WORDS] = { 0 };

		e[E(SCSP_SOUND_E_OP)] = SCSP_SOUND_OP_CHANGE;
		e[E(SCSP_SOUND_E_CHANGES)] = (uint16_t)some;

		for (uint32_t j = 0; j < some; j++) {
			const scsp_sound_change_t * const change = &changes[i + j];
			uint16_t * const c = &e[E(SCSP_SOUND_E_CHANGES_AT + (j * SCSP_SOUND_CHANGE_SIZE))];

			c[E(SCSP_SOUND_C_SLOT)] = change->slot | (change->pitch ? SCSP_SOUND_CHANGE_PITCH : 0) |
			    (change->place ? SCSP_SOUND_CHANGE_LEVEL : 0);
			c[E(SCSP_SOUND_C_PITCH)] =
			    (uint16_t)((((uint16_t)change->oct & SCSP_SOUND_OCT_MASK) << SCSP_SOUND_OCT_SHIFT) | change->fns);
			c[E(SCSP_SOUND_C_LEVEL)] = (uint16_t)((change->pan << SCSP_SOUND_C_PAN_SHIFT) | change->level);
		}

		const int32_t error = scsp_sound_queue_entry(e);

		if (error != SCSP_SOUND_OK) {
			_queueing = false;
			return error;
		}
	}

	_queueing = false;
	return SCSP_SOUND_OK;
}

int32_t
scsp_sound_cdda_level_set(uint8_t channel, uint8_t level, uint8_t pan)
{
	if (channel > SCSP_SOUND_CDDA_RIGHT || level > SCSP_SOUND_CDDA_LEVEL_MAX || pan > SCSP_SOUND_PAN_MAX) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	// EXTS0 carries the left, EXTS1 the right (scsp/sound.h); EFFECT takes EFSDL in LEVEL and EFPAN in PAN.
	const uint16_t slot = (channel == SCSP_SOUND_CDDA_LEFT) ? SCSP_SOUND_EXTS0_SLOT : SCSP_SOUND_EXTS1_SLOT;

	return scsp_sound_queue_slot(SCSP_SOUND_OP_EFFECT, slot, level, pan);
}

uint16_t
scsp_sound_done_get(void)
{
	volatile uint16_t *mb = (volatile uint16_t *)SOUND_RAM(SCSP_SOUND_MAILBOX);
	return mb[SCSP_SOUND_MB_DONE / 2];
}

void
scsp_sound_sync(void)
{
	if (_next == 0) {
		return;
	}

	// Waits until the driver has taken every queued command off the queue.
	// It never returns if the 68000 doesn't run.
	volatile uint16_t *mb = (volatile uint16_t *)SOUND_RAM(SCSP_SOUND_MAILBOX);
	uint16_t head = mb[SCSP_SOUND_MB_HEAD / 2] % SCSP_SOUND_QUEUE_LENGTH;
	uint16_t tail = mb[SCSP_SOUND_MB_TAIL / 2];

	while (tail != head) {
		tail = mb[SCSP_SOUND_MB_TAIL / 2];
	}
}

// A long of a song image's header (scsp/song.h): two big-endian words, high first.
static uint32_t
scsp_sound_song_long(const uint16_t *header, uint32_t off)
{
	return ((uint32_t)header[H(off)] << WORD_SHIFT) | header[H(off) + 1];
}

int32_t
scsp_sound_song_load(scsp_sound_song_t *song, const void *image, uint32_t size)
{
	if (_next == 0) {
		return SCSP_SOUND_ERROR_NOT_LOADED;
	}

	// The image is read and copied in words: satasset writes it 4-aligned, its fields big-endian as the SH-2 reads
	// them.
	if (song == NULL || image == NULL || ((uintptr_t)image & 1) != 0 || size < SCSP_SONG_HEADER_SIZE ||
	    (size & 1) != 0) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	const uint16_t *header = (const uint16_t *)image;
	const uint16_t voices = header[H(SCSP_SONG_H_VOICES)];
	const uint16_t tracks = header[H(SCSP_SONG_H_TRACKS)];

	if (header[H(SCSP_SONG_H_MAGIC)] != SCSP_SONG_MAGIC || header[H(SCSP_SONG_H_FORMAT)] != SCSP_SONG_FORMAT ||
	    scsp_sound_song_long(header, SCSP_SONG_H_SIZE) != size || voices == 0 || voices > SCSP_SONG_VOICES_MAX ||
	    tracks == 0 || tracks > SCSP_SONG_TRACKS_MAX) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	if (size > scsp_sound_free_get()) {
		return SCSP_SOUND_ERROR_NO_ROOM;
	}

	volatile uint16_t *dst = (volatile uint16_t *)SOUND_RAM(_next);
	for (uint32_t i = 0; i < size / 2; i++) {
		dst[i] = header[i];
	}

	song->address = _next;
	song->size = size;
	song->voices = voices;
	song->tracks = tracks;

	_next += (size + (SAMPLE_ALIGN - 1)) & ~(SAMPLE_ALIGN - 1);

	return SCSP_SOUND_OK;
}

int32_t
scsp_sound_song_play(const scsp_sound_song_t *song, uint8_t first_slot, bool loop)
{
	if (song == NULL || song->voices == 0 || first_slot + song->voices > SCSP_SLOT_COUNT) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	uint16_t e[SCSP_SOUND_ENTRY_WORDS] = { 0 };

	e[E(SCSP_SOUND_E_OP)] = SCSP_SOUND_OP_SONG_PLAY;
	e[E(SCSP_SOUND_E_SLOT)] = first_slot;
	e[E(SCSP_SOUND_E_FLAGS)] = loop ? SCSP_SOUND_F_LOOP : 0;
	e[E(SCSP_SOUND_E_SA_HI)] = (uint16_t)(song->address >> SCSP_SOUND_SA_HI_SHIFT);
	e[E(SCSP_SOUND_E_SA_LO)] = (uint16_t)(song->address & SCSP_SOUND_SA_LO_MASK);

	const int32_t result = scsp_sound_queue_entry(e);

	for (uint32_t i = 0; result == SCSP_SOUND_OK && i < song->voices; i++) {
		_takes[first_slot + i]++;
	}
	return result;
}

int32_t
scsp_sound_song_stop(void)
{
	return scsp_sound_queue_slot(SCSP_SOUND_OP_SONG_STOP, 0, 0, 0);
}

int32_t
scsp_sound_song_tempo_set(uint16_t tempo)
{
	if (tempo == 0) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	uint16_t e[SCSP_SOUND_ENTRY_WORDS] = { 0 };

	e[E(SCSP_SOUND_E_OP)] = SCSP_SOUND_OP_SONG_TEMPO;
	e[E(SCSP_SOUND_E_TEMPO)] = tempo;

	return scsp_sound_queue_entry(e);
}

int32_t
scsp_sound_song_tracks_set(uint32_t off)
{
	uint16_t e[SCSP_SOUND_ENTRY_WORDS] = { 0 };

	e[E(SCSP_SOUND_E_OP)] = SCSP_SOUND_OP_SONG_TRACKS;
	e[E(SCSP_SOUND_E_TRACKS_HI)] = (uint16_t)(off >> WORD_SHIFT);
	e[E(SCSP_SOUND_E_TRACKS_LO)] = (uint16_t)off;

	return scsp_sound_queue_entry(e);
}

// _next is past the driver from scsp_sound_init() on, never 0 then: what tells a full sound RAM (free 0) from one with
// no driver (#388).
bool
scsp_sound_loaded(void)
{
	return (_next != 0);
}
