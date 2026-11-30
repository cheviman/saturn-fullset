/**
 *    Name:         dec_vorbis.c
 *    Description:  The codecs test's Vorbis (#50): Tremor, Xiph's integer decoder, through its file API on a file in
 *                  memory. //? Its lowmem branch (89a7534, 2019) takes less RAM for more CPU: built the same way it
 *                  crashes on a 64-bit PC and never ends its first clip on the native, and why wasn't looked for.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>
#include <string.h>

#include "ivorbiscodec.h"
#include "ivorbisfile.h"

#include "decoder.h"

// What ov_read is asked for at once, in bytes: a block's worth of stereo.
#define PIECE_SIZE 4096

static const uint8_t *_data;
static uint32_t _size;
static uint32_t _at;
static OggVorbis_File _file;
static uint32_t _channels;
static int16_t _piece[PIECE_SIZE / sizeof(int16_t)];

static size_t
_read(void *to, size_t size, size_t count, void *source)
{
	const size_t left = (_size - _at) / size;

	(void)source;
	if (count > left) {
		count = left;
	}
	memcpy(to, _data + _at, size * count);
	_at += (uint32_t)(size * count);
	return count;
}

int
decoder_open(const uint8_t *data, uint32_t size, decoder_info_t *info)
{
	// No seek and no tell: the file is read once from its start, as a stream from the disc is.
	const ov_callbacks callbacks = { _read, NULL, NULL, NULL };

	_data = data;
	_size = size;
	_at = 0;
	if (ov_open_callbacks(&_size, &_file, NULL, 0, callbacks) != 0) {
		return 1;
	}

	const vorbis_info * const vorbis = ov_info(&_file, -1);

	info->rate = (uint32_t)vorbis->rate;
	info->channels = (uint32_t)vorbis->channels;
	_channels = info->channels;
	return (_channels > DECODER_CHANNELS_MAX) ? 1 : 0;
}

uint32_t
decoder_read(int16_t *const out[DECODER_CHANNELS_MAX], uint32_t samples)
{
	uint32_t done = 0;

	while (done < samples) {
		uint32_t bytes = (samples - done) * _channels * (uint32_t)sizeof(int16_t);
		int section = 0;

		if (bytes > PIECE_SIZE) {
			bytes = PIECE_SIZE;
		}

		const long got = ov_read(&_file, (char *)_piece, (int)bytes, &section);

		if (got <= 0) {
			break;
		}

		const uint32_t frames = (uint32_t)got / (_channels * (uint32_t)sizeof(int16_t));

		for (uint32_t c = 0; c < _channels; c++) {
			const int16_t *from = &_piece[c];
			int16_t *to = out[c] + done;

			for (uint32_t i = 0; i < frames; i++) {
				*to++ = *from;
				from += _channels;
			}
		}
		done += frames;
	}
	return done;
}

void
decoder_close(void)
{
	ov_clear(&_file);
}
