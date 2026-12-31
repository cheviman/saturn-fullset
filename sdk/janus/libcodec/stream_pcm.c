/**
 *    Name:         stream_pcm.c
 *    Description:  A stream of samples with nothing to decode (#1265): see stream.h. stream.c does the rest, as for QOA.
 *                  Here are the file's header, the samples from the window into the feed, and how far ahead the drive
 *                  reads for them.
 *    Version:      0.1.0
 *    Created:      31-12-2026
 *    Modified:     31-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>

#include "pcm_file.h"
#include "stream_private.h"

// The CD block's sectors (ST-040-R4-051795, the buffer's 200 blocks).
#define CD_BLOCK_SECTORS	200
// The sectors read ahead into the CD block: this much of the sound, at least what a QOA sound has and at most what two
// sounds and another read fit in the block; and it's asked to read again at half.
#define AHEAD_SECONDS		4
#define AHEAD_LEAST		CODEC_STREAM_SECTORS_AHEAD
#define AHEAD_MOST		((CD_BLOCK_SECTORS - CODEC_STREAM_READ_SECTORS) / CODEC_STREAM_SOUNDS)
// The sectors one update takes, unless the program says: twice what plays between two updates, at least a QOA sound's
// two and at most the 8 the default window holds.
#define TAKES_LEAST		2
#define TAKES_MOST		CODEC_STREAM_WINDOW_SECTORS

static uint32_t
_clamp(uint32_t value, uint32_t least, uint32_t most)
{
	return (value < least) ? least : ((value > most) ? most : value);
}

// The file's bytes by its header, the header's sector among them, with info, bits and level filled; 0 when the header
// isn't such a file's, and UINT32_MAX when it is and says what can't be. stream.c's, weak there.
uint32_t
__codec_stream_pcm_info(const void *head, codec_stream_file_t *file)
{
	const uint8_t * const bytes = head;
	// Big-endian, as the SH-2 reads a longword.
	const uint32_t * const words = head;

	_Static_assert(PCM_FILE_FIELDS_SIZE <= CODEC_QOA_FILE_HEADER_SIZE + CODEC_QOA_FRAME_HEADER_SIZE,
	    "stream.c's first bytes of a file hold the fields");
	_Static_assert(PCM_FILE_SECTOR_SIZE == SECTOR_SIZE, "a header is a sector");

	if (words[PCM_FILE_MAGIC_AT / sizeof(uint32_t)] != PCM_FILE_MAGIC) {
		return 0;
	}

	const uint32_t bits = bytes[PCM_FILE_BITS_AT];
	const uint32_t channels = bytes[PCM_FILE_CHANNELS_AT];
	const uint32_t samples = words[PCM_FILE_SAMPLES_AT / sizeof(uint32_t)];

	// A file of the disc has fewer than 2^29 bytes, so no more samples than that.
	if (bytes[PCM_FILE_VERSION_AT] != PCM_FILE_VERSION || (bits != 8 && bits != 16) || channels < 1 ||
	    channels > SCSP_SOUND_FEED_CHANNELS_MAX || samples == 0 || samples >= (1UL << 28)) {
		return UINT32_MAX;
	}
	file->info.channels = channels;
	file->info.rate = words[PCM_FILE_RATE_AT / sizeof(uint32_t)];
	file->info.samples = samples;
	file->bits = (uint8_t)bits;
	file->level = bytes[PCM_FILE_LEVEL_AT];

	const uint32_t unit = SECTOR_SIZE / (bits / 8);

	return (1 + ((samples - 1) / unit + 1) * channels) * SECTOR_SIZE;
}

static void
_begin(sound_t *s)
{
	// The sound's sectors a second, rounded up.
	const uint32_t second = (s->file.info.channels * s->file.info.rate * s->config.pcm->bytes + SECTOR_MASK) /
	    SECTOR_SIZE;

	s->drive.ahead_max = _clamp(AHEAD_SECONDS * second, AHEAD_LEAST, AHEAD_MOST);
	s->drive.low = s->drive.ahead_max / 2;
	// For which of two gets the drive first: its bytes, in the measure stream.c gives a QOA sound, whose frame of a
	// channel is so many bytes for so many samples.
	s->drive.weight = (uint32_t)(((uint64_t)(s->file.info.channels * s->file.info.rate * s->config.pcm->bytes) *
	    CODEC_QOA_FRAME_SAMPLES) / CODEC_QOA_FRAME_SIZE(1));
	if (s->takes_by_rate) {
		s->config.update_sectors = (uint8_t)_clamp((2 * second + s->config.updates - 1) / s->config.updates,
		    TAKES_LEAST, TAKES_MOST);
	}
}

// The window's units, each a sector of each channel, into the feed: what there is of them and fits. A unit is where it
// was read, the channels one after the other, and never reaches the window's end: the window is a power of two of
// sectors and the sequence's units begin at multiples of their own size in it.
static void
_feed(sound_t *s)
{
	const struct codec_stream_pcm * const pcm = s->config.pcm;
	const uint32_t size = s->file.info.channels * SECTOR_SIZE;

	while (!s->decoder.ended && (int32_t)(s->decoder.put - s->decoder.get) >= (int32_t)size) {
		const uint32_t left = s->file.info.samples - s->decoder.frame * s->unit;
		const uint32_t count = (left < s->unit) ? left : s->unit;

		// A start's or a loop's samples that aren't heard are only passed over.
		if (s->pcm_at == 0) {
			s->pcm_at = s->qoa.skip;
			s->qoa.skip = 0;
		}

		const uint8_t * const from = &s->window[s->decoder.get & (s->window_size - 1)] + s->pcm_at * pcm->bytes;
		const uint32_t written = pcm->write(&s->feed, from, count - s->pcm_at);

		s->pcm_at += written;
		s->qoa.written += written;
		if (s->pcm_at < count) {
			return;
		}

		s->pcm_at = 0;
		s->decoder.get += size;
		s->decoder.frame++;
		if (s->decoder.frame < s->frames) {
			continue;
		}
		if (!s->loop) {
			s->decoder.ended = true;
			return;
		}
		// The sequence goes on at the next sector, the loop's unit's first.
		s->decoder.frame = s->loop_frame;
		s->qoa.skip = s->loop_skip;
		s->stats.loops++;
	}
}

// The other channel's samples are a sector on from the first's.
static uint32_t
_write8(scsp_sound_feed_t *feed, const uint8_t *left, uint32_t count)
{
	const int8_t * const samples[SCSP_SOUND_FEED_CHANNELS_MAX] = {
		(const int8_t *)left,
		(const int8_t *)(left + SECTOR_SIZE)
	};

	return scsp_sound_feed_pcm8_write(feed, samples, count);
}

static uint32_t
_write16(scsp_sound_feed_t *feed, const uint8_t *left, uint32_t count)
{
	const int16_t * const samples[SCSP_SOUND_FEED_CHANNELS_MAX] = {
		(const int16_t *)(const void *)left,
		(const int16_t *)(const void *)(left + SECTOR_SIZE)
	};

	return scsp_sound_feed_write(feed, samples, count);
}

const struct codec_stream_pcm codec_stream_pcm8 = {
	.bytes = 1,
	.alloc = scsp_sound_feed_pcm8_alloc,
	.write = _write8,
	.feed = _feed,
	.begin = _begin
};

const struct codec_stream_pcm codec_stream_pcm16 = {
	.bytes = 2,
	.alloc = scsp_sound_feed_alloc,
	.write = _write16,
	.feed = _feed,
	.begin = _begin
};
