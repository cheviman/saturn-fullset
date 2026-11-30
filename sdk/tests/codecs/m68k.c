/**
 *    Name:         m68k.c
 *    Description:  The codecs disc's 68000 program (#50): decodes the QOA file the SH-2 left in sound RAM with
 *                  libcodec's decoder, each time it is told to, and answers (codecs_test.h's mailbox).
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>
#include <stdint.h>

#include "codecs_test.h"
#include "decoder.h"

void start(void) __attribute__((noreturn));

// GCC refuses an access through a constant pointer below 4 KB (sdk/sound/driver.c): the mailbox is reached by the
// symbol vectors.sx puts there. Volatile: the SH-2 writes it too.
extern volatile uint32_t mailbox[CODECS_MAILBOX_WORDS];

static int16_t _out[DECODER_CHANNELS_MAX][CODECS_PIECE];

// GCC makes memcpy calls of loops and structs, and this program has no C library.
void *
memcpy(void *to, const void *from, size_t size)
{
	uint8_t *d = to;
	const uint8_t *s = from;

	while (size-- != 0) {
		*d++ = *s++;
		__asm__ volatile ("" : : : "memory");
	}
	return to;
}

static uint32_t
_hash(uint32_t hash, uint32_t channels, uint32_t samples)
{
	for (uint32_t i = 0; i < samples; i++) {
		for (uint32_t c = 0; c < channels; c++) {
			const uint16_t s = (uint16_t)_out[c][i];

			hash = (hash ^ (s >> 8)) * CODECS_FNV_PRIME;
			hash = (hash ^ (s & 0xFF)) * CODECS_FNV_PRIME;
		}
	}
	return hash;
}

static void
_decode(uint32_t command)
{
	int16_t * const out[DECODER_CHANNELS_MAX] = { _out[0], _out[1] };
	decoder_info_t info;
	uint32_t samples = 0;
	uint32_t hash = CODECS_FNV_OFFSET;
	uint32_t got;

	mailbox[CODECS_M_SAMPLES] = 0;
	if (decoder_open((const uint8_t *)mailbox[CODECS_M_FILE], mailbox[CODECS_M_SIZE], &info) != 0) {
		return;
	}
	while ((got = decoder_read(out, CODECS_PIECE)) != 0) {
		samples += got;
		if (command == CODECS_COMMAND_HASH) {
			hash = _hash(hash, info.channels, got);
		}
	}
	mailbox[CODECS_M_SAMPLES] = samples;
	mailbox[CODECS_M_HASH] = hash;
}

// From the reset vector, with the stack pointer loaded. Every variable is set before it is read, so .bss needs no
// clearing.
void
start(void)
{
	uint32_t answered = 0;

	for (;;) {
		const uint32_t number = mailbox[CODECS_M_NUMBER];

		if (number != answered) {
			_decode(mailbox[CODECS_M_COMMAND]);
			answered = number;
			mailbox[CODECS_M_ANSWER] = answered;
		}
	}
}
