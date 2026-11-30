/**
 *    Name:         decoder.h
 *    Description:  What the codecs test asks of a decoder (#50): a whole file in memory, decoded a piece at a time
 *                  into 16-bit samples, each channel apart, as two SCSP slots play them. dec_*.c are the candidates;
 *                  each disc (main.c), and each host program (host/decode.c), links one.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CODECS_DECODER_H
#define CODECS_DECODER_H

#include <stdint.h>

#define DECODER_CHANNELS_MAX	2

typedef struct {
	uint32_t rate;
	uint32_t channels;
} decoder_info_t;

// Returns 0, or anything else when the file is not one it decodes.
int decoder_open(const uint8_t *data, uint32_t size, decoder_info_t *info);
// Decodes samples of each channel, or the ones left when they are fewer. Returns them; 0 at the end.
uint32_t decoder_read(int16_t *const out[DECODER_CHANNELS_MAX], uint32_t samples);
void decoder_close(void);

#endif
