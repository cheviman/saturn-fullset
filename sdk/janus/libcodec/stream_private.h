/**
 *    Name:         stream_private.h
 *    Description:  libcodec's own, not installed: a stream's sound, which stream.c plays and stream_pcm.c feeds when the
 *                  file holds samples with nothing to decode (#1265).
 *    Version:      0.1.0
 *    Created:      31-12-2026 (sound_t taken out of stream.c)
 *    Modified:     31-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_CODEC_STREAM_PRIVATE_H_
#define _JANUS_CODEC_STREAM_PRIVATE_H_

#include <stdbool.h>
#include <stdint.h>

#include <cd-block/read.h>
#include <fs/cd/cdfs.h>

#include "drive.h"
#include "qoa_feed.h"
#include "stream.h"

#define SECTOR_SIZE		CDFS_SECTOR_SIZE
#define SECTOR_MASK		(SECTOR_SIZE - 1)

// A read's pieces queued at once: a buffer's end, and the file's, each split a fill in two.
#define PIECES			2

// A sound: its configuration and feed, what plays, and the drive's and the decoding's sides of it.
typedef struct sound {
	codec_stream_config_t config;
	scsp_sound_feed_t feed;
	codec_stream_state_t state;
	// While it's paused, the sample it goes on from.
	uint32_t place;
	// The stream's figures; the drive's are in drive.stats (codec_stream_sound_stats_get()).
	codec_stream_stats_t stats;
	uint8_t partition;
	drive_client_t drive;

	// What plays: the file's shape, and how it plays. A unit is what the sequence goes by: a QOA frame, or a sector of
	// each channel's samples. frames is the file's units and unit the samples of a channel in one.
	codec_stream_file_t file;
	scsp_sound_play_t play;
	uint32_t start;
	bool loop;
	uint32_t frames;
	uint32_t sectors;
	uint32_t unit;
	uint32_t loop_frame;
	uint32_t loop_skip;
	// Samples with nothing to decode: the ones of the unit at get that are behind, heard or skipped (stream_pcm.c);
	// and whether the sectors an update takes are by the sound's rate, the program having said none.
	uint32_t pcm_at;
	bool takes_by_rate;

	// The decoding's side. put and get are positions in the sequence, in bytes, as far as each has got: the window
	// holds what is between them. frame is the unit at get.
	struct {
		uint32_t put;
		uint32_t get;
		uint32_t frame;
		uint32_t tries;
		bool ended;
	} decoder;
	// written and skip are both formats': samples into the feed, and samples still not to be heard.
	qoa_feed_t qoa;

	// The window, its bytes, and room after it for what a frame that reaches its end goes on with at its start; and
	// each window slot's record of the transfer that filled it (SLOT_*_SHIFT), for the first bad header (#821).
	uint8_t *window;
	uint32_t window_size;
	uint32_t *slot_info;

	// With the drive shared (#1224): whether the window is the program's buffer and reads of the queue fill it; the
	// reads, the oldest at head, and how many; the file's sector the next one begins with, or DRIVE_SECTOR_NONE; the
	// sectors asked for and not yet in the window; whether it goes on asking until the buffer is full, and whether it
	// has been full once; and the fails in a row, and the updates the oldest read has had nothing of.
	bool shared;
	struct {
		cd_read_t read[PIECES];
		uint32_t accounted[PIECES];
		uint8_t head;
		uint8_t count;
		uint32_t next;
		uint32_t asked;
		uint32_t mark;
		bool filling;
		bool filled;
		uint32_t tries;
		uint32_t waited;
	} reads;
} sound_t;

// What a program's codec_stream_config_t's pcm points at: what a stream of samples does in its own way. All of it is in
// stream_pcm.c, so a program that names neither carries none of it.
struct codec_stream_pcm {
	// A sample's bytes, 1 or 2.
	uint8_t bytes;
	// The feed's sound RAM, and the samples into it.
	int32_t (*alloc)(scsp_sound_feed_t *feed, uint8_t channels, uint8_t blocks);
	uint32_t (*write)(scsp_sound_feed_t *feed, const uint8_t *left, uint32_t count);
	// The samples of the window into the feed, what there is and fits.
	void (*feed)(sound_t *s);
	// A sequence begins: how much the drive reads ahead and an update takes, by the sound's rate.
	void (*begin)(sound_t *s);
};

#endif /* !_JANUS_CODEC_STREAM_PRIVATE_H_ */
