/**
 *    Name:         scsp_sound_dsp.c
 *    Description:  What a DSP program needs of the sound driver (scsp/dsp.h, #1019): room for its ring buffer in the sound
 *                  RAM the driver leaves, and the slots' sends and the outputs' returns, through the mailbox
 *    Version:      0.1.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>
#include <stdint.h>

#include <scsp.h>
#include <scsp/dsp.h>

#include "scsp-internal.h"

/* __scsp_sound_take()'s step. */
#define TAKE_ALIGN		4

#define ENTRY_WORDS		(SCSP_SOUND_ENTRY_SIZE / sizeof(uint16_t))

int32_t
scsp_sound_dsp_ring_take(uint32_t *ring, uint8_t rbl, uint32_t tables)
{
	if (!scsp_sound_loaded()) {
		return SCSP_SOUND_ERROR_NOT_LOADED;
	}
	if ((ring == NULL) || (rbl > SCSP_RBL_MAX)) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	const uint32_t free_bytes = scsp_sound_free_get();
	const uint32_t first = SCSP_SOUND_RAM_SIZE - free_bytes;
	const uint32_t skipped = -first & SCSP_RBP_ALIGN_MASK;
	const uint32_t ring_bytes = SCSP_RING_BUFFER_BYTES(rbl);

	/* tables is compared before it is rounded or added, which could wrap; free_bytes is a multiple of 4. */
	if ((free_bytes < (skipped + ring_bytes)) || (tables > (free_bytes - skipped - ring_bytes))) {
		return SCSP_SOUND_ERROR_NO_ROOM;
	}

	const uint32_t table_bytes = (tables + (TAKE_ALIGN - 1)) & ~(uint32_t)(TAKE_ALIGN - 1);

	*ring = __scsp_sound_take(skipped + ring_bytes + table_bytes) + skipped;

	volatile uint16_t * const table = (volatile uint16_t *)SOUND_RAM(*ring + ring_bytes);

	for (uint32_t i = 0; i < (table_bytes / sizeof(uint16_t)); i++) {
		table[i] = 0;
	}
	return SCSP_SOUND_OK;
}

static int32_t
_entry_queue(uint16_t op, uint16_t slot, uint16_t level, uint16_t pan)
{
	uint16_t words[ENTRY_WORDS] = { 0 };

	words[SCSP_SOUND_E_OP / sizeof(uint16_t)] = op;
	words[SCSP_SOUND_E_SLOT / sizeof(uint16_t)] = slot;
	words[SCSP_SOUND_E_LEVEL / sizeof(uint16_t)] = level;
	words[SCSP_SOUND_E_PAN / sizeof(uint16_t)] = pan;
	return __scsp_sound_queue(words);
}

int32_t
scsp_sound_dsp_send_set(uint8_t slot, uint8_t input, uint8_t level)
{
	if ((slot >= SCSP_SLOT_COUNT) || (input >= SCSP_DSP_CHANNELS) || (level > SCSP_DSP_LEVEL_MAX)) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}
	return _entry_queue(SCSP_SOUND_OP_SEND, slot, level, input);
}

int32_t
scsp_sound_dsp_return_set(uint8_t output, uint8_t level, uint8_t pan)
{
	if ((output >= SCSP_DSP_CHANNELS) || (level > SCSP_DSP_LEVEL_MAX) || (pan > SCSP_SOUND_PAN_MAX)) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}
	return _entry_queue(SCSP_SOUND_OP_EFFECT, output, level, pan);
}
