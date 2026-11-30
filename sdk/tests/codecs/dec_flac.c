/**
 *    Name:         dec_flac.c
 *    Description:  The codecs test's FLAC (#50), the lossless reference: dr_flac (public domain or MIT-0), as it is.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include "decoder.h"

#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#include "dr_flac.h"

#define PIECE_FRAMES 1024

static drflac *_flac;
static int16_t _piece[PIECE_FRAMES * DECODER_CHANNELS_MAX];

int
decoder_open(const uint8_t *data, uint32_t size, decoder_info_t *info)
{
	_flac = drflac_open_memory(data, size, NULL);
	if (_flac == NULL) {
		return 1;
	}
	info->rate = _flac->sampleRate;
	info->channels = _flac->channels;
	return (_flac->channels > DECODER_CHANNELS_MAX) ? 1 : 0;
}

uint32_t
decoder_read(int16_t *const out[DECODER_CHANNELS_MAX], uint32_t samples)
{
	const uint32_t channels = _flac->channels;
	uint32_t done = 0;

	while (done < samples) {
		const uint32_t ask = (samples - done < PIECE_FRAMES) ? samples - done : PIECE_FRAMES;
		const uint32_t frames = (uint32_t)drflac_read_pcm_frames_s16(_flac, ask, _piece);

		if (frames == 0) {
			break;
		}
		for (uint32_t c = 0; c < channels; c++) {
			const int16_t *from = &_piece[c];
			int16_t *to = out[c] + done;

			for (uint32_t i = 0; i < frames; i++) {
				*to++ = *from;
				from += channels;
			}
		}
		done += frames;
	}
	return done;
}

void
decoder_close(void)
{
	drflac_close(_flac);
	_flac = NULL;
}
