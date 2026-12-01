/**
 *    Name:         walk.c
 *    Description:  The QOA frames test's walk over a file (#369), the same for the disc and the host.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include "qoa.h"
#include "qoa_frames_test.h"

#define CHANNELS_MAX	2

static int16_t _samples[CHANNELS_MAX][CODEC_QOA_FRAME_SAMPLES];

static uint32_t
_hash_sample(uint32_t hash, int16_t sample)
{
	const uint16_t s = (uint16_t)sample;

	hash = (uint32_t)((hash ^ (uint32_t)(s >> 8)) * QOAF_FNV_PRIME);
	return (uint32_t)((hash ^ (uint32_t)(s & 0xFF)) * QOAF_FNV_PRIME);
}

void
walk(const uint8_t *file, uint32_t size, uint32_t *words)
{
	codec_qoa_info_t info;
	uint32_t hash = QOAF_FNV_OFFSET;
	uint32_t frames = 0;
	uint32_t samples = 0;
	uint32_t error = 0;
	const int32_t first = codec_qoa_info_get(file, size, &info);

	if (first == CODEC_QOA_ERROR || info.channels > CHANNELS_MAX) {
		error = 1;
	} else {
		uint32_t at = (uint32_t)first;

		while (at < size) {
			int32_t frame_size = CODEC_QOA_ERROR;
			uint32_t count = 0;

			for (uint32_t c = 0; c < info.channels; c++) {
				codec_qoa_channel_t channel;

				frame_size = codec_qoa_frame_begin(&channel, file + at, size - at, c);
				if (frame_size == CODEC_QOA_ERROR) {
					break;
				}
				count = codec_qoa_slices_decode(&channel, _samples[c], CODEC_QOA_FRAME_SLICES);
			}
			if (frame_size == CODEC_QOA_ERROR) {
				error = 1;
				break;
			}
			for (uint32_t i = 0; i < count; i++) {
				for (uint32_t c = 0; c < info.channels; c++) {
					hash = _hash_sample(hash, _samples[c][i]);
				}
			}
			frames++;
			samples += count;
			at += (uint32_t)frame_size;
		}
	}

	words[QOAF_C_FRAMES] = frames;
	words[QOAF_C_SAMPLES] = samples;
	words[QOAF_C_HASH] = hash;
	words[QOAF_C_ERROR] = error;
}
