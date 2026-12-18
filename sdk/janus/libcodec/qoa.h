/**
 *    Name:         qoa.h
 *    Description:  QOA's decoder (#50): the sound satasset's qoa format encodes, into the 16-bit samples an SCSP
 *                  slot plays, a channel at a time.
 *    Version:      0.1.3
 *    Created:      30-11-2026
 *    Modified:     18-12-2026 (0.1.3: an example for every function, #44);
 *                  13-12-2026 (0.1.2: a doc comment for every public name, #44);
 *                  30-11-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief QOA's decoder (#50): the sound satasset's qoa format encodes, into the 16-bit samples an SCSP slot plays, a
 * channel at a time.
 */

#ifndef _JANUS_CODEC_QOA_H_
#define _JANUS_CODEC_QOA_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// How it works. QOA ("the Quite OK Audio format", qoaformat.org, its specification) is a file header and frames.
// A frame holds up to 5120 samples of each channel and starts with each channel's predictor, so a frame is decoded
// with nothing from the one before: a sound can be read from the disc a frame at a time, and looped or entered at
// any frame. After the predictors come the slices, 64 bits for 20 samples of one channel, the channels in turn.
//
// A channel's samples depend on nothing of the other's. Each channel has its own codec_qoa_channel_t and its own
// output, the way a stereo sound is played, with a slot for each channel: the two can be decoded by the two SH-2 at
// once, each a job of the job system (cpu/job.h) with its struct in the job's argument block. And a frame can be
// decoded in pieces of any number of slices, as a game frame needs them.
//
// The decoder is integers only, allocates nothing, and compiles for any CPU: the SH-2, the SCSP's 68000, and the
// PC, where satasset checks every file it writes with it.

/// @brief A slice's samples, what codec_qoa_slices_decode counts in.
#define CODEC_QOA_SLICE_SAMPLES		20
/// @brief The slices of each channel in a frame, and the samples: the last frame of a sound may have fewer.
#define CODEC_QOA_FRAME_SLICES		256
/** The samples a frame holds for each channel: CODEC_QOA_FRAME_SLICES slices of CODEC_QOA_SLICE_SAMPLES. */
#define CODEC_QOA_FRAME_SAMPLES		(CODEC_QOA_FRAME_SLICES * CODEC_QOA_SLICE_SAMPLES)
/// @brief The file's header, and each part of a frame, in bytes.
#define CODEC_QOA_FILE_HEADER_SIZE	8
/** The frame's header, in bytes: 8. */
#define CODEC_QOA_FRAME_HEADER_SIZE	8
/** One channel's predictor at the start of a frame, in bytes: 16. */
#define CODEC_QOA_PREDICTOR_SIZE	16
/** One slice of a channel, in bytes: 8. */
#define CODEC_QOA_SLICE_SIZE		8
/// @brief What a frame's address must be a multiple of: the SH-2 and the 68000 read its longwords whole.
#define CODEC_QOA_ALIGN			4
/// @brief A whole frame's bytes: where the next one starts, and the room one read from the disc needs.
#define CODEC_QOA_FRAME_SIZE(channels) \
	(CODEC_QOA_FRAME_HEADER_SIZE + \
	(channels) * (CODEC_QOA_PREDICTOR_SIZE + CODEC_QOA_FRAME_SLICES * CODEC_QOA_SLICE_SIZE))

/// @brief The samples and the weights the predictor works from.
#define CODEC_QOA_PREDICTOR_LENGTH	4

/// @brief What the calls answer when the bytes are not a QOA file's.
#define CODEC_QOA_ERROR			(-1)

/// @brief A sound, from its file's header and its first frame's.
typedef struct codec_qoa_info {
	/// Each channel's samples.
	uint32_t samples;
	/// The rate they play at, in Hz.
	uint32_t rate;
	/** The sound's channels, read from the first frame. */
	uint32_t channels;
} codec_qoa_info_t;

/// @brief A channel being decoded: filled by codec_qoa_frame_begin, kept by codec_qoa_slices_decode. The decoder's
/// own.
typedef struct codec_qoa_channel {
	/// The last samples decoded, the oldest first, and the weight of each.
	int32_t history[CODEC_QOA_PREDICTOR_LENGTH];
	/** The weight of each of the last four decoded samples, oldest first. */
	int32_t weights[CODEC_QOA_PREDICTOR_LENGTH];
	/// The channel's next slice, the bytes from each one to the one after it, and the samples left in the frame.
	const uint8_t *slice;
	/** The bytes from each slice to the one after it, for reading the frame's channels in turn. */
	uint32_t stride;
	/** The samples left to decode in the frame. */
	uint32_t samples;
} codec_qoa_channel_t;

/// @brief Reads a file's header, and its first frame's for the rate and the channels.
///
/// @param file The file, 4-byte aligned: at least its first CODEC_QOA_FILE_HEADER_SIZE + CODEC_QOA_FRAME_HEADER_SIZE
/// bytes, in size bytes of memory.
/// @returns Where its first frame starts, in bytes, or CODEC_QOA_ERROR: not a QOA file, or one whose length its
/// header doesn't give (the format's streaming form, which satasset doesn't write).
///
/// @param size The bytes of memory at file, at least CODEC_QOA_FILE_HEADER_SIZE + CODEC_QOA_FRAME_HEADER_SIZE.
/// @param info Where the samples, rate and channels go.
///
/// ### Example
/// @code{.c}
/// extern const uint32_t sound_data[];	// the QOA file loaded from the disc (4-byte aligned)
/// extern const uint32_t sound_size;
/// codec_qoa_info_t info;
/// int32_t frame = codec_qoa_info_get(sound_data, sound_size, &info);
/// if (frame != CODEC_QOA_ERROR) {
/// 	uint32_t channels = info.channels;
/// }
/// @endcode
int32_t codec_qoa_info_get(const void *file, uint32_t size, codec_qoa_info_t *info);

/// @brief Starts decoding a channel of a frame.
///
/// @param frame The frame, 4-byte aligned: the file's first, or where the one before it ends.
/// @param size The bytes from frame to the end of what is in memory: the whole frame must be.
/// @param channel The channel, from 0: the left one, then the right.
/// @returns The frame's bytes, how far the next one is: a multiple of CODEC_QOA_ALIGN, so a file read from the disc
/// can't lead to a frame the CPU can't read (a QOA frame's own parts are multiples of 8). Or CODEC_QOA_ERROR: not a
/// frame, less than a whole one, one whose size isn't a multiple of CODEC_QOA_ALIGN (#369), or one without that
/// channel.
///
/// @param qoa Where the channel's predictor, slice pointer, stride and remaining samples go.
///
/// ### Example
/// @code{.c}
/// extern const uint32_t sound_data[];	// the QOA file loaded from the disc (4-byte aligned)
/// extern const uint32_t sound_size;
/// codec_qoa_info_t info;
/// codec_qoa_channel_t left;
/// int32_t frame = codec_qoa_info_get(sound_data, sound_size, &info);
/// if (frame != CODEC_QOA_ERROR) {
/// 	const uint8_t *first = (const uint8_t *)sound_data + frame;
/// 	int32_t next = codec_qoa_frame_begin(&left, first, sound_size - frame, 0);
/// }
/// @endcode
int32_t codec_qoa_frame_begin(codec_qoa_channel_t *qoa, const void *frame, uint32_t size, uint32_t channel);

/// @brief Decodes the channel's next slices, or the ones left in the frame when they are fewer.
///
/// @param out Where the samples go, 2-byte aligned, one after another: CODEC_QOA_SLICE_SAMPLES for each slice. They
/// are written one at a time: for sound RAM, the SH-2 decodes into work RAM and a DMA moves the samples.
/// @returns The samples written: 0 once the frame is done. A sound's last slice may have fewer than 20.
///
/// @param qoa The channel, with its position in the frame.
/// @param slices The slices to decode, each CODEC_QOA_SLICE_SAMPLES samples.
///
/// ### Example
/// @code{.c}
/// static int16_t samples[4 * CODEC_QOA_SLICE_SAMPLES];
/// codec_qoa_channel_t left;	// begun with codec_qoa_frame_begin()
/// uint32_t written;
/// while ((written = codec_qoa_slices_decode(&left, samples, 4)) != 0) {
/// 	// written samples of the channel are in samples
/// }
/// @endcode
uint32_t codec_qoa_slices_decode(codec_qoa_channel_t *qoa, int16_t *out, uint32_t slices);

#ifdef __cplusplus
}
#endif

#endif /* !_JANUS_CODEC_QOA_H_ */
