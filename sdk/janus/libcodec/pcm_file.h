/**
 *    Name:         pcm_file.h
 *    Description:  libcodec's own, not installed: the file of a stream of samples with nothing to decode (#1265), as
 *                  satasset writes it and stream_pcm.c reads it. Numbers only, the same for the host's compiler.
 *
 *                  A sector of header and then the samples, each channel's in sectors of its own, the two of a stereo
 *                  sound in turn: the left's first 2,048 bytes, the right's, the left's next, and so on. So a sector
 *                  from the disc goes into its channel's ring as it is. The last sector of each channel is filled up
 *                  with zeros. Samples are two's complement, 8 bits (the SCSP's PCM8B) or 16, big-endian.
 *    Version:      0.1.0
 *    Created:      31-12-2026
 *    Modified:     31-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_CODEC_PCM_FILE_H_
#define _JANUS_CODEC_PCM_FILE_H_

// The header's fields, by their byte offset; the numbers of more than a byte are big-endian. What isn't listed is 0.
#define PCM_FILE_MAGIC_AT	0	// 4 bytes, PCM_FILE_MAGIC
#define PCM_FILE_VERSION_AT	4	// a byte, PCM_FILE_VERSION
#define PCM_FILE_BITS_AT	5	// a byte: a sample's bits, 8 or 16
#define PCM_FILE_CHANNELS_AT	6	// a byte: 1 or 2
#define PCM_FILE_LEVEL_AT	7	// a byte: the slot's TL that takes the samples back to the source's level
#define PCM_FILE_RATE_AT	8	// 4 bytes: in Hz
#define PCM_FILE_SAMPLES_AT	12	// 4 bytes: a channel's
#define PCM_FILE_FIELDS_SIZE	16

// "JPCM" as the SH-2 reads it: no QOA file begins so ("qoaf").
#define PCM_FILE_MAGIC		0x4A50434DUL
#define PCM_FILE_VERSION	1
// The header's sector, and the samples' first byte.
#define PCM_FILE_SECTOR_SIZE	2048

#endif /* !_JANUS_CODEC_PCM_FILE_H_ */
