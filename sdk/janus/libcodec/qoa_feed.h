/**
 *    Name:         qoa_feed.h
 *    Description:  libcodec's own, not installed: QOA frames decoded into a feed of the sound driver, a piece at a time,
 *                  by the program's call or by a job (cpu/job.h). Where the frames come from is the client's: stream.c's
 *                  window of a QOA file, video_play.c's ring of a video's chunks.
 *    Version:      0.4.0
 *    Created:      22-12-2026 (taken out of stream.c, which had it since #17 and #951)
 *    Modified:     28-12-2026 (0.4.0: a job's even share, __qoa_feed_slices_job, #1122);
 *                  27-12-2026 (0.3.0: first, the samples left clear before a piece's, #1078);
 *                  24-12-2026 (0.2.0: a piece has the room its client gives it, #1026)
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_CODEC_QOA_FEED_H_
#define _JANUS_CODEC_QOA_FEED_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/job.h>
#include <scsp.h>

#include "qoa.h"

// The most slices of each channel decoded in one piece: 3,000 samples, less than a block of the feed. A client may give
// its pieces less room (qoa_feed_t's slices_max).
#define QOA_FEED_PIECE_SLICES	150

// The SH-2's cache line (SH7604 hardware manual 8.2, p. 212).
#define QOA_FEED_CACHE_LINE	16

// A piece being decoded, on whichever SH-2: what goes to the other CPU and comes back from it, and nothing else in
// its cache lines. The first channel's samples begin at samples[first], 0 or 1 (qoa_feed.c); the second's are after the
// first's slices * CODEC_QOA_SLICE_SAMPLES.
typedef struct qoa_feed_piece {
	codec_qoa_channel_t qoa[SCSP_SOUND_FEED_CHANNELS_MAX];
	uint16_t channels;
	uint16_t first;
	uint32_t slices;
	uint32_t count;
	int16_t samples[];
} __aligned(QOA_FEED_CACHE_LINE) qoa_feed_piece_t;

// The bytes of a piece with room for so many channels and slices of each, and the sample first may leave clear, to the
// end of its last cache line.
#define QOA_FEED_PIECE_SIZE(channels, slices) \
	((offsetof(qoa_feed_piece_t, samples) + (1 + (channels) * (slices) * CODEC_QOA_SLICE_SAMPLES) * sizeof(int16_t) + \
	QOA_FEED_CACHE_LINE - 1) & ~(size_t)(QOA_FEED_CACHE_LINE - 1))

// Where the frames come from.
typedef struct qoa_feed_source {
	// Opens the next frame: begins its channels into piece->qoa and sets piece->channels. Returns its samples, or 0
	// when there is no frame to open yet. The frame's bytes stay where they are until close is called.
	uint32_t (*open)(void *owner, qoa_feed_piece_t *piece);
	// The open frame is all decoded. May set skip, the samples of the next frames that aren't to be heard.
	void (*close)(void *owner);
} qoa_feed_source_t;

// The fields down to owner are the client's, set before __qoa_feed_reset().
typedef struct qoa_feed {
	scsp_sound_feed_t *feed;
	qoa_feed_piece_t *piece;
	// The slices of each channel piece has room for, QOA_FEED_PIECE_SLICES at most.
	uint32_t slices_max;
	// CPU_JOB_MASTER decodes in the call; CPU_JOB_SLAVE or CPU_JOB_CPUS by jobs.
	uint8_t workers;
	const qoa_feed_source_t *source;
	void *owner;

	// The open frame's samples still to be decoded, 0 with none open; the samples still to be decoded and not heard;
	// and how many of the piece's are in the feed already.
	uint32_t left;
	uint32_t skip;
	uint32_t done;
	cpu_job_id_t job;
	// The samples of each channel written into the feed since the reset.
	uint32_t written;
} qoa_feed_t;

// Nothing open, decoded or given out. The job of before must have been waited for (__qoa_feed_wait()).
void __qoa_feed_reset(qoa_feed_t *decoder);

// Decodes up to slices slices of each channel into the feed, or with a job: the piece that was being decoded goes to
// the feed, and another is given out. With 0, only what was decoded goes to the feed. While it decodes on the master,
// the drive's commands are looked for between two chunks (drive.h).
void __qoa_feed_decode(qoa_feed_t *decoder, uint32_t slices);

// Whether all that was decoded is in the feed, and no job is out.
bool __qoa_feed_idle(const qoa_feed_t *decoder);

// Waits for the job that is out, if one is. What it decoded is left where it is.
void __qoa_feed_wait(qoa_feed_t *decoder);

// The slices of each channel to decode in a call: what a sound at rate plays between two of updates calls a second,
// or twice that with more.
uint32_t __qoa_feed_slices(uint32_t rate, uint32_t updates, bool more);

// The slices of each channel a job decodes in a call for a sound at rate that keeps to one call's share: a frame's in
// equal parts, as many as whole calls play the frame at updates calls a second. A job can't go on into the next frame,
// so a share that doesn't divide the frame would leave each frame's end with a short call, and the sound behind.
uint32_t __qoa_feed_slices_job(uint32_t rate, uint32_t updates, bool more);

// The OCT and FNS that play rate at its own speed, into play.
void __qoa_feed_pitch(uint32_t rate, scsp_sound_play_t *play);

#endif /* _JANUS_CODEC_QOA_FEED_H_ */
