/**
 *    Name:         dec_qoa.c
 *    Description:  The codecs test's QOA (#50): libcodec's decoder (sdk/janus/libcodec/qoa.h).
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include "decoder.h"
#include "qoa.h"

static const uint8_t *_frame;
static uint32_t _left;
static uint32_t _channels;
static codec_qoa_channel_t _qoa[DECODER_CHANNELS_MAX];

static int
_frame_next(void)
{
	int32_t size = CODEC_QOA_ERROR;

	if (_left == 0) {
		return 1;
	}
	for (uint32_t c = 0; c < _channels; c++) {
		size = codec_qoa_frame_begin(&_qoa[c], _frame, _left, c);
		if (size == CODEC_QOA_ERROR) {
			return 1;
		}
	}
	_frame += size;
	_left -= (uint32_t)size;
	return 0;
}

int
decoder_open(const uint8_t *data, uint32_t size, decoder_info_t *info)
{
	codec_qoa_info_t qoa;
	const int32_t first = codec_qoa_info_get(data, size, &qoa);

	if (first == CODEC_QOA_ERROR || qoa.channels > DECODER_CHANNELS_MAX) {
		return 1;
	}
	info->rate = qoa.rate;
	info->channels = qoa.channels;
	_channels = qoa.channels;
	_frame = data + first;
	_left = size - (uint32_t)first;
	return _frame_next();
}

// samples is a whole number of slices: main.c and host/decode.c ask for CODECS_PIECE, which is.
uint32_t
decoder_read(int16_t *const out[DECODER_CHANNELS_MAX], uint32_t samples)
{
	uint32_t done = 0;

	while (done < samples) {
		uint32_t got = 0;

		for (uint32_t c = 0; c < _channels; c++) {
			got = codec_qoa_slices_decode(&_qoa[c], out[c] + done, (samples - done) / CODEC_QOA_SLICE_SAMPLES);
		}
		done += got;
		if (got == 0 && _frame_next() != 0) {
			break;
		}
	}
	return done;
}

void
decoder_close(void)
{
}
