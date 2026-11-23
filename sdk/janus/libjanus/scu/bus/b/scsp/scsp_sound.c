/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

/**
 *    Name:         scsp_sound.c
 *    Description:  The SH-2 side of Janus's sound driver (scsp.h): it loads the 68000 driver into sound
 *                  RAM, copies samples after it, and sends commands through the mailbox (scsp/sound.h).
 *    Version:      0.2.0
 *    Created:      23-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include <scsp.h>
#include <smpc/smc.h>
#include <scu/map.h>

// SCU User's Manual, Figure 1.5 ("Sound Region"): sound RAM is cache-through at 0x25A00000.
#define SOUND_RAM(x) (0x25A00000UL + (x))

// The driver's image, put there by saturn_add_sound_driver; 4-aligned, even size.
extern const uint8_t janus_sound_driver_m68k[];
extern const uint8_t janus_sound_driver_m68k_end[];

// ST-077-R2 p. 5 and p. 28-29: the common control register (SCSP(0x400)).
#define SCSP_COMMON_CONTROL 0x400
#define SCSP_MEM4MB (1 << 9)	// 1: sound RAM is 4 Mbit (p. 5).
#define SCSP_MVOL_MAX 0xF	// MVOL: the loudest (p. 28-29).

// ST-077-R2 p. 37: a 16-bit sample's SA must be even, so samples are aligned to 4 bytes.
#define SAMPLE_ALIGN 4

// 32 slots (ST-077-R2 p. 25, Figure 4.2).
#define SCSP_SLOT_COUNT 32

// ST-077-R2 p. 73-74: FNS is 10 bits (0 to 1023).
#define SCSP_SOUND_FNS_MAX 1023

// ST-077-R2 p. 86, Table 4.28: DIPAN is 5 bits (0 to 31).
#define SCSP_SOUND_PAN_MAX 31

// ST-077-R2 p. 37: SA is a 20-bit byte address; the low 16 bits go in SA_LO, the top 4 in SA_HI.
#define SCSP_SOUND_SA_LO_MASK 0xFFFF
#define SCSP_SOUND_SA_HI_SHIFT 16

// ST-077-R2 p. 73: OCT is a 4-bit two's complement.
#define SCSP_SOUND_OCT_MIN (-8)
#define SCSP_SOUND_OCT_MAX 7

// The DSP's microprogram: 128 steps of 64 bits at $800-$BFF (ST-077-R2 p. 32), as 512 words.
#define SCSP_DSP_MPRO 0x800
#define SCSP_DSP_MPRO_WORDS (128 * 4)

// The driver's end in the image is a big-endian long, read as two words, high first.
#define WORD_SHIFT 16
#define BYTE_SHIFT 8

// An entry is 16 words (0x20 bytes). The command uses the first 11 words (OP to PAN).
#define SCSP_SOUND_ENTRY_WORDS (SCSP_SOUND_ENTRY_SIZE / 2)
#define SCSP_SOUND_ENTRY_USED_WORDS 11

static uint32_t _next;

static int32_t
scsp_sound_queue_entry(uint16_t op, uint16_t slot, uint16_t flags, uint16_t sa_hi, uint16_t sa_lo,
    uint16_t lsa, uint16_t lea, int16_t oct, uint16_t fns, uint16_t level, uint16_t pan)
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

	volatile uint16_t *entry = (volatile uint16_t *)SOUND_RAM(SCSP_SOUND_MAILBOX + SCSP_SOUND_MB_QUEUE +
	    head * SCSP_SOUND_ENTRY_SIZE);

	// Fill all 16 words: the ones the command uses, 0 in the others.
	entry[SCSP_SOUND_E_OP / 2] = op;
	entry[SCSP_SOUND_E_SLOT / 2] = slot;
	entry[SCSP_SOUND_E_FLAGS / 2] = flags;
	entry[SCSP_SOUND_E_SA_HI / 2] = sa_hi;
	entry[SCSP_SOUND_E_SA_LO / 2] = sa_lo;
	entry[SCSP_SOUND_E_LSA / 2] = lsa;
	entry[SCSP_SOUND_E_LEA / 2] = lea;
	entry[SCSP_SOUND_E_OCT / 2] = (uint16_t)oct;
	entry[SCSP_SOUND_E_FNS / 2] = fns;
	entry[SCSP_SOUND_E_LEVEL / 2] = level;
	entry[SCSP_SOUND_E_PAN / 2] = pan;

	// The remaining words (after PAN) are zeroed.
	for (uint16_t i = SCSP_SOUND_ENTRY_USED_WORDS; i < SCSP_SOUND_ENTRY_WORDS; i++) {
		entry[i] = 0;
	}

	// Only then move HEAD on.
	mb[SCSP_SOUND_MB_HEAD / 2] = (head + 1) % SCSP_SOUND_QUEUE_LENGTH;

	return SCSP_SOUND_OK;
}

void
scsp_sound_init(void)
{
	// The 68000 stopped before its memory is written: the BIOS's driver must not run on half a copy.
	smpc_smc_sndoff_call();

	// The DSP doesn't stop with the 68000: it goes on running the program the BIOS left, and its ring buffer
	// is in sound RAM, where samples go. Measured (23-11-2026, BIOS 1.00a (U), the native emulator): the BIOS
	// leaves 100 steps of program and RBP at 0x30000, and between frames 400 and 600 65,375 bytes of
	// 0x30000-0x3FFFF changed; with the program cleared, none changed in 700 frames. It is cleared here, before
	// anything is loaded, and not by the driver: that would leave samples loaded with the 68000 stopped (or not
	// yet started) under the DSP's writes. A step of zeros writes nothing (its MWT is 0: the emulator's
	// _decodeDsp; ST-077-R2's text doesn't give the step's format).
	volatile uint16_t *const mpro = (volatile uint16_t *)SCSP(SCSP_DSP_MPRO);

	for (uint32_t i = 0; i < SCSP_DSP_MPRO_WORDS; i++) {
		mpro[i] = 0;
	}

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

int32_t
scsp_sound_sample_load(scsp_sound_sample_t *sample, const void *data, uint32_t length, bool pcm8b)
{
	if (_next == 0) {
		return SCSP_SOUND_ERROR_NOT_LOADED;
	}

	if (sample == NULL || data == NULL || length == 0) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	if (!pcm8b && ((uintptr_t)data & 1) != 0) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	// Compared in samples before the bytes are worked out: length * 2 wraps for a length past 2^31.
	const uint32_t free_bytes = scsp_sound_free_get();
	if (length > (pcm8b ? free_bytes : free_bytes / 2)) {
		return SCSP_SOUND_ERROR_NO_ROOM;
	}
	const uint32_t bytes = pcm8b ? length : length * 2;

	volatile uint16_t *dst = (volatile uint16_t *)SOUND_RAM(_next);

	if (pcm8b) {
		const uint8_t *src8 = (const uint8_t *)data;
		for (uint32_t i = 0; i < length; i += 2) {
			uint16_t word = (uint16_t)(src8[i] << BYTE_SHIFT);
			if (i + 1 < length) {
				word |= src8[i + 1];
			}
			dst[i / 2] = word;
		}
	} else {
		const uint16_t *src16 = (const uint16_t *)data;
		for (uint32_t i = 0; i < length; i++) {
			dst[i] = src16[i];
		}
	}

	sample->address = _next;
	sample->length = length;
	sample->pcm8b = pcm8b;

	_next += (bytes + (SAMPLE_ALIGN - 1)) & ~(SAMPLE_ALIGN - 1);

	return SCSP_SOUND_OK;
}

int32_t
scsp_sound_play(uint8_t slot, const scsp_sound_sample_t *sample, const scsp_sound_play_t *play)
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

	if (sample->length == 0 || sample->length > SCSP_SOUND_SAMPLES_MAX) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	if (play->loop && play->loop_start >= sample->length) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	uint16_t flags = 0;
	if (sample->pcm8b) {
		flags |= SCSP_SOUND_F_PCM8B;
	}
	if (play->loop) {
		flags |= SCSP_SOUND_F_LOOP;
	}

	uint16_t sa_hi = (uint16_t)(sample->address >> SCSP_SOUND_SA_HI_SHIFT);
	uint16_t sa_lo = (uint16_t)(sample->address & SCSP_SOUND_SA_LO_MASK);
	uint16_t lsa = play->loop ? play->loop_start : 0;
	uint16_t lea = (uint16_t)(sample->length - 1);

	return scsp_sound_queue_entry(SCSP_SOUND_OP_PLAY, slot, flags, sa_hi, sa_lo, lsa, lea,
	    play->oct, play->fns, play->level, play->pan);
}

int32_t
scsp_sound_stop(uint8_t slot)
{
	if (slot >= SCSP_SLOT_COUNT) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	return scsp_sound_queue_entry(SCSP_SOUND_OP_STOP, slot, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

int32_t
scsp_sound_level_set(uint8_t slot, uint8_t level, uint8_t pan)
{
	if (slot >= SCSP_SLOT_COUNT || pan > SCSP_SOUND_PAN_MAX) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	return scsp_sound_queue_entry(SCSP_SOUND_OP_LEVEL, slot, 0, 0, 0, 0, 0, 0, 0, level, pan);
}

int32_t
scsp_sound_cdda_level_set(uint8_t channel, uint8_t level, uint8_t pan)
{
	if (channel > SCSP_SOUND_CDDA_RIGHT || level > SCSP_SOUND_CDDA_LEVEL_MAX || pan > SCSP_SOUND_PAN_MAX) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	// EXTS0 carries the left, EXTS1 the right (scsp/sound.h); EFFECT takes EFSDL in LEVEL and EFPAN in PAN.
	const uint16_t slot = (channel == SCSP_SOUND_CDDA_LEFT) ? SCSP_SOUND_EXTS0_SLOT : SCSP_SOUND_EXTS1_SLOT;

	return scsp_sound_queue_entry(SCSP_SOUND_OP_EFFECT, slot, 0, 0, 0, 0, 0, 0, 0, level, pan);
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
