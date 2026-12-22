/**
 *    Name:         encode.h
 *    Description:  satvideo's encoder (#50): frames in RGB and QOA frames into the file codec/video.h describes.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATVIDEO_ENCODE_H
#define SATVIDEO_ENCODE_H

#include <stdint.h>

// What the encoder is asked for.
typedef struct {
	unsigned width, height;		// multiples of 16 and of 8
	unsigned format;		// CODEC_VIDEO_PALETTE_256 or CODEC_VIDEO_RGB555
	unsigned rate_num, rate_den;	// frames a second
	unsigned long bytes_a_second;	// the picture's, which each chunk is held to
	unsigned chunk_frames;		// the most frames a chunk holds
	unsigned key_frames;		// the most frames from one key frame to the next
	unsigned passes;		// 2: the codebooks are trained again on the blocks the first pass coded with them
} VideoSettings;

// The sound: QOA frames one after another, without the file's header.
typedef struct {
	unsigned channels;		// 0: no sound
	uint32_t rate;
	uint32_t samples;		// of each channel
	const uint8_t *frames;
	unsigned long size;
} VideoSound;

// What the encoder did, for its report.
typedef struct {
	unsigned long frames, chunks, keys;
	unsigned long picture_bytes;	// the file less its sound
	unsigned long sound_bytes;
	unsigned long blocks[4];	// by type: same, motion, one, four
	unsigned long book_bytes;	// of codebooks and palettes
	unsigned long largest_chunk;	// its bytes
} VideoStats;

// Encodes count frames of width x height x 3 bytes (R, G, B), and the sound, into a file in memory that the caller
// frees. Returns 0, or 1 with the reason on stderr.
int video_encode(const uint8_t *rgb, unsigned long count, const VideoSound *sound, const VideoSettings *settings,
	uint8_t **file, unsigned long *file_size, VideoStats *stats);

#endif
