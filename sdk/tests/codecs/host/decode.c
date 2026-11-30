/**
 *    Name:         decode.c
 *    Description:  The codecs test's host half (#50): decodes a file with the decoder this program links (dec_*.c,
 *                  the disc's own), writes the samples as a 16-bit WAV, and prints their hash, which the disc's must
 *                  be, and the heap the decoder took here.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Usage: decode_<decoder> <input> <output.wav>
 *    Prints "<rate> <channels> <samples> <hash, 8 hex digits> <heap bytes>". Exit: 0, 1 it can't be decoded, 2 usage.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "alloc.h"
#include "audio.h"
#include "codecs_test.h"
#include "decoder.h"

static int16_t _left[CODECS_PIECE];
static int16_t _right[CODECS_PIECE];

int
main(int argc, char **argv)
{
	if (argc != 3) {
		fprintf(stderr, "usage: decode <input> <output.wav>\n");
		return 2;
	}

	FILE * const f = fopen(argv[1], "rb");
	if (f == NULL || fseek(f, 0, SEEK_END) != 0) {
		fprintf(stderr, "decode: %s: cannot read\n", argv[1]);
		return 1;
	}
	const long size = ftell(f);
	// Aligned as the disc's: malloc's is enough for a longword.
	uint8_t * const data = malloc((size_t)size + 1);
	if (data == NULL || fseek(f, 0, SEEK_SET) != 0 || fread(data, 1, (size_t)size, f) != (size_t)size) {
		fprintf(stderr, "decode: %s: cannot read\n", argv[1]);
		return 1;
	}
	fclose(f);

	decoder_info_t info = { 0, 0 };
	codecs_alloc_peak_clear();
	if (decoder_open(data, (uint32_t)size, &info) != 0) {
		fprintf(stderr, "decode: %s: not a file this decoder takes\n", argv[1]);
		return 1;
	}

	int16_t * const out[DECODER_CHANNELS_MAX] = { _left, _right };
	int16_t *samples = NULL;
	size_t count = 0;
	size_t room = 0;
	uint32_t hash = CODECS_FNV_OFFSET;

	for (;;) {
		const uint32_t got = decoder_read(out, CODECS_PIECE);
		if (got == 0) {
			break;
		}
		if (count + got * info.channels > room) {
			room = room * 2 + CODECS_PIECE * DECODER_CHANNELS_MAX;
			int16_t * const grown = realloc(samples, room * sizeof(*samples));
			if (grown == NULL) {
				fprintf(stderr, "decode: out of memory\n");
				return 1;
			}
			samples = grown;
		}
		for (uint32_t i = 0; i < got; i++) {
			for (uint32_t c = 0; c < info.channels; c++) {
				const uint16_t s = (uint16_t)out[c][i];

				samples[count++] = out[c][i];
				hash = (uint32_t)((hash ^ (s >> 8)) * CODECS_FNV_PRIME);
				hash = (uint32_t)((hash ^ (s & 0xFF)) * CODECS_FNV_PRIME);
			}
		}
	}
	const size_t heap = codecs_alloc_peak_get();
	decoder_close();

	if (count == 0 || audio_wav_write(argv[2], samples, (unsigned long)(count / info.channels), info.channels, info.rate) != 0) {
		fprintf(stderr, "decode: %s: nothing decoded, or %s can't be written\n", argv[1], argv[2]);
		return 1;
	}
	printf("%lu %lu %lu %08lX %lu\n", (unsigned long)info.rate, (unsigned long)info.channels,
		(unsigned long)(count / info.channels), (unsigned long)hash, (unsigned long)heap);
	free(samples);
	free(data);
	return 0;
}
