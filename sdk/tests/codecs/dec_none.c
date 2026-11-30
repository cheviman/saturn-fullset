/**
 *    Name:         dec_none.c
 *    Description:  The codecs test's decoder that decodes nothing (#50): its disc's size is what every disc has
 *                  besides its decoder, and what audio_codecs.py takes from each one's to say what the decoder takes.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include "decoder.h"

int
decoder_open(const uint8_t *data, uint32_t size, decoder_info_t *info)
{
	(void)data;
	(void)size;
	info->rate = 0;
	info->channels = 0;
	return 1;
}

uint32_t
decoder_read(int16_t *const out[DECODER_CHANNELS_MAX], uint32_t samples)
{
	(void)out;
	(void)samples;
	return 0;
}

void
decoder_close(void)
{
}
