/**
 *    Name:         stream.c
 *    Description:  Streamed sound (#17): see stream.h. The windows in work RAM, the decoding and the feeds, from one
 *                  call a turn of the program's loop. The drive's reads, and the other reads while a sound plays, are
 *                  drive.c's, which the video player reads with too (#400).
 *    Version:      0.12.0
 *    Created:      30-11-2026
 *    Modified:     29-12-2026 (0.12.0: a sound given a buffer to read ahead into reads by cd-block/read.h, and the
 *                  program's reads go on while it plays, codec_stream_config_t's shared, #1224);
 *                  28-12-2026 (0.11.0: how much one update may do, codec_stream_config_t's update_sectors and one_share,
 *                  #1122);
 *                  26-12-2026 (0.10.0: the samples by the SCU's DMA, codec_stream_config_t's dma, #1070);
 *                  26-12-2026 (0.9.0: a sound begins at any sample, says where it is and pauses, #1046);
 *                  25-12-2026 (0.8.1: stereo in a window of 4 sectors makes up each frame's wait, #1026);
 *                  24-12-2026 (0.8.0: a sound changed for another with no silence, codec_stream_change, #1029;
 *                  0.7.0: each sound's buffers are the program's choice, CODEC_STREAM_BUFFERS, #1026);
 *                  22-12-2026 (0.6.0: the decoding into a feed moved to qoa_feed.c, the same behaviour, #400);
 *                  22-12-2026 (0.5.0: the drive's side moved to drive.c, the same behaviour; a play is refused while a
 *                  video plays, #400);
 *                  22-12-2026 (0.4.0: two sounds at a time, #487; an update sends its CD commands before decoding and
 *                  reads their answers after, #951);
 *                  20-12-2026 (0.3.0: a play is refused while a background read is queued, #682);
 *                  16-12-2026 (0.2.4: the flags HIRQ has before each sector's transfer, #821);
 *                  15-12-2026 (0.2.3: the WAITs that came after the data, and where the first bad header was; 0.2.2: a
 *                  transfer the block answers WAIT is asked again; 0.2.1: read_again counted by its reason, and the
 *                  last failed transfer, #821);
 *                  01-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A sound's sectors in the order they are played make a sequence: the file's from its first to its last, then,
 *    with a loop, from the one with loop_start's frame to the last again, over and over. drive.c asks the drive for it
 *    and takes it from the CD block, a sector at a time, into the window: the part of the sequence in work RAM, where
 *    the frames are found by the same order. qoa_feed.c decodes them into the sound's feed. drive.c's commands are
 *    posted, and their answers read between two chunks of the decoding (drive.h).
 *
 *    A sound with a buffer of the program's (codec_stream_config_t's shared, #1224) has no client of drive.c's: its
 *    window is that buffer, and what fills it are reads of cd-block/read.h's queue, ahead of the program's own, asked
 *    for when what is ahead comes down to a mark and until the buffer is full (_refill()). So one engine sends every
 *    command to the CD block. The sequence, the window's positions and the decoding are the same as with a client.
 */

#include <errno.h>
#include <stddef.h>
#include <string.h>

#include <cd-block/read.h>
#include <fs/cd/cdfs.h>

#include "drive.h"
#include "qoa_feed.h"
#include "stream.h"

#define SECTOR_SIZE		CDFS_SECTOR_SIZE
#define SECTOR_MASK		(SECTOR_SIZE - 1)
#define CHANNELS_MAX		SCSP_SOUND_FEED_CHANNELS_MAX
#define BLOCK_SAMPLES		SCSP_SOUND_RING_BLOCK

// The sectors an update takes from the CD block for a sound at most unless config's update_sectors says one, about 1 ms
// each: 44.1 kHz stereo needs 0.9 an update at CODEC_STREAM_UPDATES_MIN.
#define UPDATE_SECTORS		2
// The times a frame that isn't the expected one is read again from the disc.
#define FRAME_TRIES		3
// A window slot's record (slot_info, codec_stream_stats_t's bad_slot): the file's sector in its low 16 bits, the
// WAITs its transfer had before it went through, and how many of those came after the data.
#define SLOT_WAITS_SHIFT	16
#define SLOT_ENDS_SHIFT		24
#define SLOT_FIELD_MASK		0xFFUL
// bad_where's two halves: the loops so far in the upper 16 bits, the frame in the lower.
#define WHERE_LOOPS_SHIFT	16
// The file's sector in a window slot's record, and a frame's number in bad_where: 16 bits each.
#define COUNT_MASK		0xFFFFUL

// The feed has had a delay when it has this much room: the next pieces are twice as large. A window with no room for a
// second frame beside the one being decoded (stereo in 4 sectors, CODEC_STREAM_BUFFERS()) leaves an update or two of each
// frame with nothing to decode, and pieces of what plays between two updates never make that up: the feed went on a block
// short, and a stall it has the time for ran it out (#1026). There one block of room is a delay already.
#define BEHIND_SAMPLES		(2 * BLOCK_SAMPLES)
#define BEHIND_SAMPLES_SMALL	BLOCK_SAMPLES
// What is decoded before the sound starts: half the feed, and at least the two blocks its slots need clear of the
// writer (scsp/sound.h) and one more to write in.
#define START_BLOCKS_MIN	3

// A sound's reads when the program shares the drive with it (#1224). Overridden by sdk/tests/audio_stream's control,
// which takes the sound's priority away.
#ifndef CODEC_STREAM_SHARED_PRIORITY
#define CODEC_STREAM_SHARED_PRIORITY	__CD_READ_PRIORITY_STREAM
#endif
// The time of its sound a buffer's mark leaves ahead when the program says none: what a read of the program's under
// way has left to go, its range of CD_READ_RANGE_SECTORS or so (0.4 s at 2x, more where the windows are short), and a
// seek there (0.7 s the longest one measured, drive.c's SEEK_MOST_MS), with room to spare. The feed's decoded samples
// are on top. //? Not measured on the console.
#define MARK_MS			2000
// A read's pieces queued at once: a buffer's end, and the file's, each split a fill in two.
#define PIECES			2

// The frame header's first longword is the channels and the rate, and its second the samples and the bytes (qoa.c).
#define HEADER_CHANNELS_SHIFT	24
#define HEADER_SAMPLES_SHIFT	16

// The SCSP plays a slot at 44.1 kHz times 2^OCT times (1024 + FNS) / 1024, with OCT from -8 to 7 (ST-077-R2 p. 73).
#define SCSP_RATE		44100
#define RATE_MIN		((SCSP_RATE + 255) / 256)
#define PAN_MAX			31
#define SLOT_COUNT		32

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

	// What plays: the file's shape, and how it plays.
	codec_stream_file_t file;
	scsp_sound_play_t play;
	uint32_t start;
	bool loop;
	uint32_t frames;
	uint32_t sectors;
	uint32_t loop_frame;
	uint32_t loop_skip;

	// The decoding's side. put and get are positions in the sequence, in bytes, as far as each has got: the window
	// holds what is between them. frame is the one at get.
	struct {
		uint32_t put;
		uint32_t get;
		uint32_t frame;
		uint32_t tries;
		bool ended;
	} decoder;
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

// Each sound's buffers, for any configuration. The second's are only in a program that calls codec_stream_sound_init():
// each is a section of its own, and --gc-sections drops what nothing refers to. A program's CODEC_STREAM_BUFFERS()
// (stream.h) is taken for the weak one of its sound, whose buffers the linker drops then (#1026).
#define DEFAULT_BUFFERS(sound) \
	__CODEC_STREAM_BUFFERS_DEFINE(__weak, sound, CHANNELS_MAX, CODEC_STREAM_WINDOW_SECTORS, CODEC_STREAM_UPDATES_MIN)

DEFAULT_BUFFERS(0);
DEFAULT_BUFFERS(1);

// stream.h's sizes, which can't name what isn't installed.
_Static_assert(__CODEC_STREAM_LINE == QOA_FEED_CACHE_LINE, "stream.h has the cache line");
_Static_assert(__CODEC_STREAM_SLICES_MAX == QOA_FEED_PIECE_SLICES, "stream.h has the piece's slices");
_Static_assert(__CODEC_STREAM_PIECE_SIZE(1, 74) == QOA_FEED_PIECE_SIZE(1, 74) &&
    __CODEC_STREAM_PIECE_SIZE(CHANNELS_MAX, QOA_FEED_PIECE_SLICES) ==
    QOA_FEED_PIECE_SIZE(CHANNELS_MAX, QOA_FEED_PIECE_SLICES), "stream.h has the piece's size");
_Static_assert(__CODEC_STREAM_SECTOR_SIZE == SECTOR_SIZE, "stream.h has the sector's size");
_Static_assert((CODEC_STREAM_WINDOW_SECTORS & (CODEC_STREAM_WINDOW_SECTORS - 1)) == 0,
    "a position in the window is its low bits");
_Static_assert(CODEC_STREAM_SECTORS_AHEAD > CODEC_STREAM_SECTORS_LOW, "a range has at least a sector");
_Static_assert(CODEC_STREAM_SOUNDS == 2, "a buffer for each sound");
_Static_assert(CODEC_STREAM_SOUNDS == DRIVE_CLIENTS, "a client of the drive for each sound");
_Static_assert(CODEC_STREAM_SOUNDS * CODEC_STREAM_SECTORS_AHEAD + CODEC_STREAM_READ_SECTORS <= 200,
    "the sounds' sectors and another read's fit the CD block's 200");

static sound_t _sounds[CODEC_STREAM_SOUNDS] = {
	{ .partition = CODEC_STREAM_PARTITION },
	{ .partition = CODEC_STREAM_PARTITION_SECOND }
};

static void _work(void);
static void _keep(void);
static uint32_t _frame_open(void *owner, qoa_feed_piece_t *piece);
static void _frame_close(void *owner);

static const drive_owner_t _stream = { .work = _work, .service = codec_stream_update };
static const qoa_feed_source_t _source = { .open = _frame_open, .close = _frame_close };

static bool
_active(const sound_t *s)
{
	return s->state == CODEC_STREAM_STARTING || s->state == CODEC_STREAM_PLAYING;
}

static bool
_any_active(void)
{
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		if (_active(&_sounds[i])) {
			return true;
		}
	}
	return false;
}

// ---------- The file's shape ----------

static uint32_t
_frames(const codec_qoa_info_t *info)
{
	return (info->samples - 1) / CODEC_QOA_FRAME_SAMPLES + 1;
}

static uint32_t
_frame_samples(const codec_qoa_info_t *info, uint32_t frame)
{
	const uint32_t left = info->samples - frame * CODEC_QOA_FRAME_SAMPLES;

	return (left < CODEC_QOA_FRAME_SAMPLES) ? left : CODEC_QOA_FRAME_SAMPLES;
}

static uint32_t
_frame_size(const codec_qoa_info_t *info, uint32_t frame)
{
	const uint32_t slices = (_frame_samples(info, frame) + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES;

	return CODEC_QOA_FRAME_HEADER_SIZE +
	    info->channels * (CODEC_QOA_PREDICTOR_SIZE + slices * CODEC_QOA_SLICE_SIZE);
}

// Where a frame is in the file, and so where the file ends: where the frame after its last would be.
static uint32_t
_frame_offset(const codec_qoa_info_t *info, uint32_t frame)
{
	return CODEC_QOA_FILE_HEADER_SIZE + frame * CODEC_QOA_FRAME_SIZE(info->channels);
}

static uint32_t
_file_size(const codec_qoa_info_t *info)
{
	const uint32_t last = _frames(info) - 1;

	return _frame_offset(info, last) + _frame_size(info, last);
}

// The sector after this one in the sequence.
static uint32_t
_sector_next(const sound_t *s, uint32_t sector)
{
	if (sector + 1 < s->sectors) {
		return sector + 1;
	}
	return s->loop ? _frame_offset(&s->file.info, s->loop_frame) / SECTOR_SIZE : DRIVE_SECTOR_NONE;
}

// ---------- The drive's client ----------

static uint32_t
_client_next(const drive_client_t *client, uint32_t sector)
{
	return _sector_next(client->owner, sector);
}

// The window's next sector, when it has room: its oldest sector is the one get is in.
static uint8_t *
_client_room(const drive_client_t *client)
{
	const sound_t * const s = client->owner;

	if (s->decoder.put - (s->decoder.get & ~(uint32_t)SECTOR_MASK) > s->window_size - SECTOR_SIZE) {
		return NULL;
	}
	return &s->window[s->decoder.put & (s->window_size - 1)];
}

static void
_client_taken(drive_client_t *client, uint32_t sector, uint32_t waits, uint32_t ends)
{
	sound_t * const s = client->owner;
	const uint32_t slot = (s->decoder.put & (s->window_size - 1)) / SECTOR_SIZE;

	s->slot_info[slot] = (sector & COUNT_MASK) | (waits << SLOT_WAITS_SHIFT) |
	    ((ends & SLOT_FIELD_MASK) << SLOT_ENDS_SHIFT);
	s->decoder.put += SECTOR_SIZE;
}

static uint32_t
_client_underruns(const drive_client_t *client)
{
	const sound_t * const s = client->owner;

	return s->feed.underruns;
}

// Where the window begins for a sequence that starts at an offset of the file: nothing in it, and get at the offset's
// byte of its sector.
static void
_window_begin(sound_t *s, uint32_t offset)
{
	s->decoder.put = 0;
	s->decoder.get = offset & SECTOR_MASK;
}

// ---------- The shared drive's reads ----------

// The sectors of the window not yet decoded from, the one get is in among them.
static uint32_t
_sectors_ahead(const sound_t *s)
{
	return (s->decoder.put - (s->decoder.get & ~(uint32_t)SECTOR_MASK)) / SECTOR_SIZE;
}

// What has come of the reads, into the window: the oldest read's sectors first, for the next one begins after its end.
// A failed one is asked for again from what it left, FRAME_TRIES times in a row, and then the sound fails.
static void
_reads_take(sound_t *s)
{
	while (s->reads.count != 0) {
		const uint32_t at = s->reads.head;
		cd_read_t * const read = &s->reads.read[at];
		// The state before the bytes: a read that ends between the two is taken whole the next time.
		const cd_read_state_t state = read->state;
		const uint32_t came = (read->bytes - s->reads.accounted[at]) / SECTOR_SIZE;

		if (came != 0) {
			s->reads.accounted[at] += came * SECTOR_SIZE;
			s->decoder.put += came * SECTOR_SIZE;
			s->reads.asked -= came;
			s->stats.sectors += came;
			s->reads.tries = 0;
			s->reads.waited = 0;
		}
		if (state == CD_READ_STATE_QUEUED || state == CD_READ_STATE_READING) {
			return;
		}

		cd_read_release(read);
		if (state != CD_READ_STATE_DONE || s->reads.accounted[at] != read->length) {
			// Asked again from the sector after the last that came, what was queued after it too.
			const uint32_t sector = (uint32_t)(read->fad - s->file.fad) + s->reads.accounted[at] / SECTOR_SIZE;

			for (uint32_t i = 0; i < PIECES; i++) {
				cd_read_release(&s->reads.read[i]);
			}
			s->reads.count = 0;
			s->reads.asked = 0;
			s->reads.next = sector;
			s->stats.read_again++;
			if (++s->reads.tries > FRAME_TRIES) {
				codec_stream_sound_stop((uint32_t)(s - _sounds));
				s->state = CODEC_STREAM_FAILED;
			}
			return;
		}
		s->reads.head = (uint8_t)((at + 1) % PIECES);
		s->reads.count--;
	}
}

// One more read of the sequence's next sectors, up to the buffer's end and the file's: whether there was one to ask.
static bool
_read_ask(sound_t *s, bool urgent)
{
	const uint32_t window = s->window_size / SECTOR_SIZE;
	const uint32_t used = _sectors_ahead(s) + s->reads.asked;

	if (s->reads.count == PIECES || s->reads.next == DRIVE_SECTOR_NONE || used >= window) {
		return false;
	}

	const uint32_t slot = (s->decoder.put / SECTOR_SIZE + s->reads.asked) % window;
	const uint32_t to_wrap = window - slot;
	const uint32_t to_end = s->sectors - s->reads.next;
	uint32_t count = window - used;

	count = (count < to_wrap) ? count : to_wrap;
	count = (count < to_end) ? count : to_end;

	const uint32_t at = (s->reads.head + s->reads.count) % PIECES;
	cd_read_t * const read = &s->reads.read[at];

	*read = (cd_read_t) {
		.fad = s->file.fad + s->reads.next,
		.length = count * SECTOR_SIZE,
		.buffer = &s->window[slot * SECTOR_SIZE],
		.priority = CODEC_STREAM_SHARED_PRIORITY,
		.cut = urgent
	};
	if (cd_read_start(read) != CD_READ_OK) {
		return false;
	}
	s->reads.accounted[at] = 0;
	s->reads.count++;
	s->reads.asked += count;
	s->stats.refills++;

	// The sequence goes on: to the loop's sector after the file's last one.
	s->reads.next = (count < to_end) ? s->reads.next + count :
	    _sector_next(s, s->reads.next + count - 1);
	return true;
}

// Takes what has come and, when what is ahead is down to the mark, fills the buffer. At the mark's half, or with the
// sound not begun, the read goes at once and not at the end of the range the drive is reading.
static void
_refill(sound_t *s)
{
	_reads_take(s);
	if (!_active(s)) {
		return;
	}

	const uint32_t ahead = _sectors_ahead(s);
	const bool urgent = s->state == CODEC_STREAM_STARTING || ahead <= s->reads.mark / 2;

	if (s->reads.count != 0) {
		s->reads.waited++;
		if (s->reads.waited > s->stats.refill_wait_max) {
			s->stats.refill_wait_max = s->reads.waited;
		}
		if (urgent) {
			s->reads.read[s->reads.head].cut = true;
		}
	}
	if (ahead <= s->reads.mark) {
		s->reads.filling = true;
	}
	while (s->reads.filling && _read_ask(s, urgent)) {
	}
	if (s->reads.filling && ahead + s->reads.asked >= s->window_size / SECTOR_SIZE) {
		s->reads.filling = false;
		s->reads.filled = true;
	}
}

// The reads are taken back, and the buffer is the program's again.
static void
_reads_stop(sound_t *s)
{
	for (uint32_t i = 0; i < PIECES; i++) {
		cd_read_release(&s->reads.read[i]);
	}
	s->reads.head = 0;
	s->reads.count = 0;
	s->reads.asked = 0;
}

// What a program shares the drive with goes on while the program waits for a read, and in its long work (#394).
static void
_keep(void)
{
	codec_stream_update();
}

// Whether a shared sound plays: the drive is this stream's from the others' players, and the reads keep it going.
static void
_shared_hooks(void)
{
	bool shared = false;

	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		shared = shared || (_active(&_sounds[i]) && _sounds[i].shared);
	}
	__drive_shared_set(shared ? &_stream : NULL);
	__cd_read_keeper_set(shared ? _keep : NULL);
	cd_block_service_hook_set(shared ? _keep : NULL);
}

// ---------- The decoding ----------

// The frame at get, if all of it is in the window: opens it. One that isn't the frame the file must have there is read
// again some times, since it may have been read wrong, and then the sound fails.
static uint32_t
_frame_open(void *owner, qoa_feed_piece_t *piece)
{
	sound_t * const s = owner;
	const codec_qoa_info_t * const info = &s->file.info;
	const uint32_t size = _frame_size(info, s->decoder.frame);
	const uint32_t samples = _frame_samples(info, s->decoder.frame);

	if (s->decoder.ended || (int32_t)(s->decoder.put - s->decoder.get) < (int32_t)size) {
		return 0;
	}

	const uint32_t at = s->decoder.get & (s->window_size - 1);

	if (at + size > s->window_size) {
		(void)memcpy(&s->window[s->window_size], s->window, at + size - s->window_size);
	}

	// Every offset of a frame is a multiple of 8 (qoa.h's sizes), and the window starts on a cache line.
	const uint32_t * const header = (const uint32_t *)(const void *)&s->window[at];
	bool good = header[0] == ((info->channels << HEADER_CHANNELS_SHIFT) | info->rate) &&
	    header[1] == ((samples << HEADER_SAMPLES_SHIFT) | size);

	for (uint32_t c = 0; good && c < info->channels; c++) {
		good = codec_qoa_frame_begin(&piece->qoa[c], header, size, c) == (int32_t)size;
	}
	if (good) {
		s->decoder.tries = 0;
		piece->channels = info->channels;
		return samples;
	}

	s->stats.again_frame++;
	if (s->stats.bad_header[0] == 0 && s->stats.bad_header[1] == 0) {
		const uint32_t slot = at / SECTOR_SIZE;
		const uint32_t sectors = s->window_size / SECTOR_SIZE;
		const uint32_t * const head = (const uint32_t *)(const void *)&s->window[slot * SECTOR_SIZE];

		s->stats.bad_header[0] = header[0];
		s->stats.bad_header[1] = header[1];
		s->stats.bad_where = (s->stats.loops << WHERE_LOOPS_SHIFT) | (s->decoder.frame & COUNT_MASK);
		s->stats.bad_get = s->decoder.get;
		// A shared sound's sectors come through cd-block/read.h, which keeps no figures of each: its buffer may
		// have more slots than slot_info.
		if (!s->shared) {
			s->stats.bad_slot = s->slot_info[slot];
			s->stats.bad_slot_before = s->slot_info[(slot + sectors - 1) % sectors];
		}
		s->stats.bad_slot_head[0] = head[0];
		s->stats.bad_slot_head[1] = head[1];
	}
	s->decoder.tries++;
	if (s->decoder.tries > FRAME_TRIES) {
		codec_stream_sound_stop((uint32_t)(s - _sounds));
		s->state = CODEC_STREAM_FAILED;
		return 0;
	}
	s->stats.read_again++;

	const uint32_t offset = _frame_offset(info, s->decoder.frame);

	if (s->shared) {
		_reads_stop(s);
		_window_begin(s, offset);
		s->reads.next = offset / SECTOR_SIZE;
		s->reads.filling = true;
		return 0;
	}
	// A sector of the old sequence on its way ends first, and nothing more of it is taken this update.
	__drive_client_hold(&s->drive);
	_window_begin(s, offset);
	__drive_client_seek(&s->drive, offset / SECTOR_SIZE);
	return 0;
}

// The open frame is all decoded: goes on to the next one, which after the last is the loop's.
static void
_frame_close(void *owner)
{
	sound_t * const s = owner;

	s->decoder.get += _frame_size(&s->file.info, s->decoder.frame);
	s->decoder.frame++;
	if (s->decoder.frame < s->frames) {
		return;
	}
	if (!s->loop) {
		s->decoder.ended = true;
		return;
	}

	// The sequence goes on at the next sector, the one with the loop's frame.
	const uint32_t offset = _frame_offset(&s->file.info, s->loop_frame);

	s->decoder.get = ((s->decoder.get + SECTOR_MASK) & ~(uint32_t)SECTOR_MASK) + (offset & SECTOR_MASK);
	s->decoder.frame = s->loop_frame;
	s->qoa.skip = s->loop_skip;
	s->stats.loops++;
}

// The slices of each channel to decode now: what the sound plays between two updates, or twice that when it's behind
// or hasn't started. A job isn't the master's time, so it's always the larger, unless config's one_share keeps it to
// one update's (#1122).
static uint32_t
_slices_wanted(sound_t *s)
{
	const bool small = 2 * _frame_size(&s->file.info, 0) > s->window_size - SECTOR_SIZE;
	const bool job = s->config.workers != CPU_JOB_MASTER;
	const bool more = s->state == CODEC_STREAM_STARTING || (job && !s->config.one_share) ||
	    scsp_sound_feed_room_get(&s->feed) >= (small ? BEHIND_SAMPLES_SMALL : BEHIND_SAMPLES);

	if (job && s->config.one_share) {
		return __qoa_feed_slices_job(s->file.info.rate, s->config.updates, more);
	}
	return __qoa_feed_slices(s->file.info.rate, s->config.updates, more);
}

// Whether all of the sound is in the feed.
static bool
_all_written(const sound_t *s)
{
	return s->decoder.ended && __qoa_feed_idle(&s->qoa);
}

// The file's sample that is this many after start in what plays.
static uint32_t
_sample_at(const sound_t *s, uint32_t count)
{
	const uint32_t samples = s->file.info.samples;
	const uint32_t left = samples - s->start;

	if (count < left) {
		return s->start + count;
	}
	if (!s->loop) {
		return samples;
	}

	const uint32_t loop_start = s->loop_frame * CODEC_QOA_FRAME_SAMPLES + s->loop_skip;

	return loop_start + (count - left) % (samples - loop_start);
}

// The sample at the start of the block the slots are in: the driver says no more than the block.
static uint32_t
_heard(const sound_t *s)
{
	if (s->state != CODEC_STREAM_PLAYING) {
		return s->start;
	}

	const int16_t blocks = (int16_t)(s->feed.block - scsp_sound_feed_entered_get(&s->feed));
	const uint32_t ahead = (blocks >= 0) ? (uint32_t)blocks * BLOCK_SAMPLES + s->feed.offset : 0;

	// After a change, what is ahead begins with the old sound's.
	return _sample_at(s, (s->qoa.written > ahead) ? s->qoa.written - ahead : 0);
}

// Keeps the least there was ahead, looked at before more is put there.
static void
_least(sound_t *s)
{
	if (s->state != CODEC_STREAM_PLAYING || s->decoder.ended) {
		return;
	}

	const uint32_t ahead = scsp_sound_feed_ahead_get(&s->feed);

	if (ahead < s->stats.samples_ahead_min) {
		s->stats.samples_ahead_min = ahead;
	}
	if (s->shared) {
		if (s->reads.filled && s->reads.next != DRIVE_SECTOR_NONE && _sectors_ahead(s) < s->stats.sectors_ahead_min) {
			s->stats.sectors_ahead_min = _sectors_ahead(s);
		}
	} else if (s->drive.reads.filled && s->drive.reads.request != DRIVE_SECTOR_NONE &&
	    s->drive.reads.buffered < s->stats.sectors_ahead_min) {
		s->stats.sectors_ahead_min = s->drive.reads.buffered;
	}
}

// The sounds go on: their commands to the CD block go first, the decoding meanwhile, and the answers after (#951).
// Once all of a sound is in the feed, the feed isn't asked for room: it would take the slots' coming to the end for a
// delay. While something else has the drive, the sounds go on with what is in the CD block, and no more.
static void
_work(void)
{
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		if (_active(s)) {
			_least(s);
			if (s->shared) {
				_refill(s);
			} else {
				s->drive.reads.takes = s->config.update_sectors;
			}
		}
	}
	__drive_step(false);
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		if (_active(s) && !_all_written(s)) {
			__qoa_feed_decode(&s->qoa, _slices_wanted(s));
		}
	}
	__drive_finish();
	__drive_take_allow(true);
}

// ---------- The calls ----------

// scsp_sound_init() takes the feeds' sound RAM back (scsp_sound_init_hook_set(), #409): what plays stops while the
// driver still runs, and a play answers CODEC_STREAM_ERROR_SOUND until the sound is initialized again.
static void
_sound_lost(void)
{
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		codec_stream_sound_stop(i);
		_sounds[i].feed.address = 0;
	}
}

static int32_t
_init(uint32_t sound, const codec_stream_config_t *config, const struct __codec_stream_buffers *buffers)
{
	sound_t * const s = &_sounds[sound];

	if (config == NULL || config->channels < 1 || config->channels > buffers->channels ||
	    config->slot + config->channels > SLOT_COUNT || config->blocks < SCSP_SOUND_FEED_BLOCKS_MIN ||
	    config->blocks > SCSP_SOUND_FEED_BLOCKS_MAX || config->updates < CODEC_STREAM_UPDATES_MIN ||
	    config->updates > CODEC_STREAM_UPDATES_MAX || (config->workers & CPU_JOB_CPUS) == 0 ||
	    (config->workers & ~CPU_JOB_CPUS) != 0 || config->update_sectors > UPDATE_SECTORS ||
	    __CODEC_STREAM_SLICES(config->updates) > buffers->slices) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}
	if (config->shared != NULL && (config->shared_sectors < CODEC_STREAM_SHARED_SECTORS_MIN ||
	    config->shared_sectors > CODEC_STREAM_SHARED_SECTORS_MAX ||
	    (config->shared_sectors & (config->shared_sectors - 1)) != 0 ||
	    ((uintptr_t)config->shared & (__CODEC_STREAM_LINE - 1)) != 0)) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}
	// The other sound's slots are its own.
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		const sound_t * const other = &_sounds[i];

		if (other != s && other->feed.address != 0 && config->slot < other->config.slot + other->config.channels &&
		    other->config.slot < config->slot + config->channels) {
			return CODEC_STREAM_ERROR_ARGUMENT;
		}
	}

	codec_stream_sound_stop(sound);
	s->state = CODEC_STREAM_STOPPED;
	// The feed taken since the last scsp_sound_init() is used again, as long as it has this shape: sound RAM isn't
	// given back but all at once, by scsp_sound_init(), so each call taking more of it ran out after a few (#409).
	if (s->feed.address != 0) {
		if (config->channels != s->feed.channels_max || config->blocks != s->feed.blocks) {
			return CODEC_STREAM_ERROR_SOUND;
		}
	} else if (scsp_sound_feed_alloc(&s->feed, config->channels, config->blocks) != SCSP_SOUND_OK) {
		s->feed.address = 0;
		return CODEC_STREAM_ERROR_SOUND;
	}
	scsp_sound_feed_dma_set(&s->feed, config->dma);
	__drive_sound_lost_add(_sound_lost);
	s->config = *config;
	if (s->config.update_sectors == 0) {
		s->config.update_sectors = UPDATE_SECTORS;
	}
	s->shared = config->shared != NULL;
	s->window = s->shared ? config->shared : buffers->window;
	s->window_size = (uint32_t)(s->shared ? config->shared_sectors : buffers->sectors) * SECTOR_SIZE;
	s->slot_info = buffers->slot_info;
	s->qoa = (qoa_feed_t) {
		.feed = &s->feed,
		.piece = buffers->piece,
		.slices_max = buffers->slices,
		.workers = config->workers,
		.source = &_source,
		.owner = s
	};
	if (config->workers != CPU_JOB_MASTER && !cpu_jobs_started()) {
		cpu_jobs_init();
	}
	return CODEC_STREAM_OK;
}

int32_t
codec_stream_init(const codec_stream_config_t *config)
{
	return _init(0, config, &__codec_stream_buffers_0);
}

int32_t
codec_stream_sound_init(uint32_t sound, const codec_stream_config_t *config)
{
	if (sound >= CODEC_STREAM_SOUNDS) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}
	if (sound == 0) {
		return codec_stream_init(config);
	}
	return _init(sound, config, &__codec_stream_buffers_1);
}

int32_t
codec_stream_file_open(const char *path, codec_stream_file_t *file)
{
	// Enough for the file's header and its first frame's; aligned for the transfer and the longwords.
	uint32_t head[(CODEC_QOA_FILE_HEADER_SIZE + CODEC_QOA_FRAME_HEADER_SIZE) / sizeof(uint32_t)];
	cdfs_path_entry_t entry;
	const int found = cdfs_path_find(path, &entry);

	if (found != 0 || entry.type != CDFS_ENTRY_TYPE_FILE) {
		return (found == -EIO) ? CODEC_STREAM_ERROR_READ : CODEC_STREAM_ERROR_NOT_FOUND;
	}
	if (entry.size < sizeof(head)) {
		return CODEC_STREAM_ERROR_FORMAT;
	}
	if (cd_block_sectors_read(entry.starting_fad, head, sizeof(head)) != 0) {
		return CODEC_STREAM_ERROR_READ;
	}
	if (codec_qoa_info_get(head, sizeof(head), &file->info) == CODEC_QOA_ERROR ||
	    file->info.channels > CHANNELS_MAX || file->info.rate < RATE_MIN || file->info.rate > SCSP_RATE ||
	    _file_size(&file->info) > entry.size) {
		return CODEC_STREAM_ERROR_FORMAT;
	}
	file->fad = entry.starting_fad;
	return CODEC_STREAM_OK;
}

int32_t
codec_stream_play(const codec_stream_file_t *file, const codec_stream_play_t *play)
{
	return codec_stream_sound_play(0, file, play);
}

// Whether a sound can play a file this way: CODEC_STREAM_OK, or why not.
static int32_t
_playable(const sound_t *s, const codec_stream_file_t *file, const codec_stream_play_t *play)
{
	if (s->feed.address == 0) {
		return CODEC_STREAM_ERROR_SOUND;
	}
	if (file == NULL || play == NULL || file->info.samples == 0 || file->info.channels < 1 ||
	    file->info.channels > s->config.channels || file->info.rate < RATE_MIN || file->info.rate > SCSP_RATE ||
	    play->pan > PAN_MAX || play->start >= file->info.samples) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}
	if (play->loop && (play->loop_start >= file->info.samples ||
	    file->info.samples - play->loop_start < CODEC_QOA_FRAME_SAMPLES)) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}
	// The drive is the background reads' while one is queued (cd-block/read.h, #682), and a video's while it plays
	// (video_play.h): refused, not cut. A sound with a buffer of its own shares it with the reads (#1224); the two ways
	// of reading don't go together, so the other sound has to be of the same one.
	if ((!s->shared && cd_read_busy()) || __drive_busy(&_stream)) {
		return CODEC_STREAM_ERROR_BUSY;
	}
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		const sound_t * const other = &_sounds[i];

		if (other != s && _active(other) && other->shared != s->shared) {
			return CODEC_STREAM_ERROR_BUSY;
		}
	}
	return CODEC_STREAM_OK;
}

// The file's sequence from play's start: its shape, the figures, the decoding and the drive's side from their
// start. What the feed has isn't touched.
static void
_sequence_begin(sound_t *s, const codec_stream_file_t *file, const codec_stream_play_t *play)
{
	s->file = *file;
	s->start = play->start;
	s->loop = play->loop;
	s->frames = _frames(&file->info);
	s->sectors = (_file_size(&file->info) + SECTOR_MASK) / SECTOR_SIZE;
	s->loop_frame = play->loop ? play->loop_start / CODEC_QOA_FRAME_SAMPLES : 0;
	s->loop_skip = play->loop ? play->loop_start % CODEC_QOA_FRAME_SAMPLES : 0;

	(void)memset(&s->stats, 0, sizeof(s->stats));
	if (!s->shared) {
		(void)memset(s->slot_info, 0, (s->window_size / SECTOR_SIZE) * sizeof(s->slot_info[0]));
	}
	s->stats.samples_ahead_min = UINT32_MAX;
	s->stats.sectors_ahead_min = UINT32_MAX;
	(void)memset(&s->decoder, 0, sizeof(s->decoder));
	__qoa_feed_reset(&s->qoa);
	// As at a loop: the frame with start's sample is decoded from its first one, and what is before start isn't heard.
	s->decoder.frame = play->start / CODEC_QOA_FRAME_SAMPLES;
	s->qoa.skip = play->start % CODEC_QOA_FRAME_SAMPLES;

	const uint32_t offset = _frame_offset(&file->info, s->decoder.frame);

	_window_begin(s, offset);
	if (s->shared) {
		// The mark leaves a frame at least, which lies in so many sectors however it falls, and less than the buffer.
		const uint32_t sectors = s->window_size / SECTOR_SIZE;
		const uint32_t frame = CODEC_QOA_FRAME_SIZE(file->info.channels) / SECTOR_SIZE + 2;
		uint32_t mark = s->config.shared_mark;

		if (mark == 0) {
			const uint32_t second = (uint32_t)(((uint64_t)CODEC_QOA_FRAME_SIZE(file->info.channels) * file->info.rate) /
			    CODEC_QOA_FRAME_SAMPLES);

			mark = (uint32_t)(((uint64_t)second * MARK_MS / 1000) / SECTOR_SIZE) + 1;
			mark = (mark < sectors / 2) ? mark : sectors / 2;
		}
		mark = (mark > frame) ? mark : frame;
		mark = (mark < sectors - 1) ? mark : sectors - 1;

		(void)memset(&s->reads, 0, sizeof(s->reads));
		(void)memset(&s->drive.stats, 0, sizeof(s->drive.stats));
		s->reads.mark = mark;
		s->reads.next = offset / SECTOR_SIZE;
		s->reads.filling = true;
		_shared_hooks();
		_refill(s);
		return;
	}
	(void)__drive_client_set(&_stream, (uint32_t)(s - _sounds), &s->drive);
	s->drive.owner = s;
	s->drive.partition = s->partition;
	s->drive.ahead_max = CODEC_STREAM_SECTORS_AHEAD;
	s->drive.low = CODEC_STREAM_SECTORS_LOW;
	s->drive.fad = file->fad;
	s->drive.file_sectors = s->sectors;
	s->drive.weight = (uint32_t)file->info.channels * file->info.rate;
	s->drive.next = _client_next;
	s->drive.room = _client_room;
	s->drive.taken = _client_taken;
	s->drive.underruns = _client_underruns;
	__drive_client_start(&s->drive, offset / SECTOR_SIZE);
}

int32_t
codec_stream_sound_play(uint32_t sound, const codec_stream_file_t *file, const codec_stream_play_t *play)
{
	if (sound >= CODEC_STREAM_SOUNDS) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}

	sound_t * const s = &_sounds[sound];
	const int32_t refused = _playable(s, file, play);

	if (refused != CODEC_STREAM_OK) {
		return refused;
	}

	codec_stream_sound_stop(sound);

	s->play = (scsp_sound_play_t) { .level = play->level, .pan = play->pan };
	__qoa_feed_pitch(file->info.rate, &s->play);

	// The driver takes its commands at once: with the queue full, it's a moment until there is room.
	for (uint32_t i = 0; scsp_sound_feed_open(&s->feed, s->config.slot, (uint8_t)file->info.channels) != SCSP_SOUND_OK;
	    i++) {
		if (i != 0) {
			return CODEC_STREAM_ERROR_SOUND;
		}
		scsp_sound_sync();
	}

	s->state = CODEC_STREAM_STARTING;
	_sequence_begin(s, file, play);
	return CODEC_STREAM_OK;
}

int32_t
codec_stream_change(const codec_stream_file_t *file, const codec_stream_play_t *play)
{
	return codec_stream_sound_change(0, file, play);
}

// The slots go on through the ring: only what comes into the feed next is another file's, from the sample after the
// last one written (#1029).
int32_t
codec_stream_sound_change(uint32_t sound, const codec_stream_file_t *file, const codec_stream_play_t *play)
{
	if (sound >= CODEC_STREAM_SOUNDS) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}

	sound_t * const s = &_sounds[sound];

	// Nothing is heard yet, or any more: there is nothing to go on from.
	if (s->state != CODEC_STREAM_PLAYING) {
		return codec_stream_sound_play(sound, file, play);
	}

	const int32_t refused = _playable(s, file, play);

	if (refused != CODEC_STREAM_OK) {
		return refused;
	}
	// The feed's parts and the slots' pitch are the ones it plays with.
	if (file->info.channels != s->file.info.channels || file->info.rate != s->file.info.rate) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}

	// As codec_stream_sound_stop(), but the feed: a piece decoded and not written yet is left out.
	if (s->shared) {
		__qoa_feed_wait(&s->qoa);
		_reads_stop(s);
	} else {
		__drive_client_hold(&s->drive);
		__qoa_feed_wait(&s->qoa);
		__drive_client_stop(&s->drive);
	}
	_sequence_begin(s, file, play);
	return CODEC_STREAM_OK;
}

void
codec_stream_stop(void)
{
	codec_stream_sound_stop(0);
}

void
codec_stream_sound_stop(uint32_t sound)
{
	if (sound >= CODEC_STREAM_SOUNDS) {
		return;
	}

	sound_t * const s = &_sounds[sound];

	if (!_active(s)) {
		// A paused one has nothing of the drive's nor of the driver's: only its place, which it loses.
		if (s->state == CODEC_STREAM_PAUSED) {
			s->state = CODEC_STREAM_STOPPED;
		}
		return;
	}

	// A sector on its way ends first, and nothing more is asked for this sound.
	if (!s->shared) {
		__drive_client_hold(&s->drive);
	}
	__qoa_feed_wait(&s->qoa);
	// As in codec_stream_sound_play().
	while (scsp_sound_feed_stop(&s->feed) == SCSP_SOUND_ERROR_QUEUE_FULL) {
		scsp_sound_sync();
	}
	s->state = CODEC_STREAM_STOPPED;
	if (s->shared) {
		_reads_stop(s);
		_shared_hooks();
	} else {
		__drive_client_stop(&s->drive);
	}
}

int32_t
codec_stream_pause(bool pause)
{
	return codec_stream_sound_pause(0, pause);
}

// The driver has no way to key a slot on in the middle of its ring, so the sound is stopped and played again from its
// place (#1046).
int32_t
codec_stream_sound_pause(uint32_t sound, bool pause)
{
	if (sound >= CODEC_STREAM_SOUNDS) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}

	sound_t * const s = &_sounds[sound];

	if (pause) {
		if (_active(s)) {
			const uint32_t place = _heard(s);

			codec_stream_sound_stop(sound);
			// All of a sound with no loop was heard, but for its stop: there is nothing to go on with.
			if (place < s->file.info.samples) {
				s->place = place;
				s->state = CODEC_STREAM_PAUSED;
			}
		}
		return CODEC_STREAM_OK;
	}
	if (s->state != CODEC_STREAM_PAUSED) {
		return CODEC_STREAM_OK;
	}

	const codec_stream_file_t file = s->file;
	const codec_stream_play_t play = {
		.level = s->play.level,
		.pan = s->play.pan,
		.loop = s->loop,
		.loop_start = s->loop ? s->loop_frame * CODEC_QOA_FRAME_SAMPLES + s->loop_skip : 0,
		.start = s->place
	};
	const int32_t result = codec_stream_sound_play(sound, &file, &play);

	// Refused, or no room for the driver's commands: it's still paused, for another try.
	if (result != CODEC_STREAM_OK) {
		s->state = CODEC_STREAM_PAUSED;
	}
	return result;
}

void
codec_stream_update(void)
{
	if (!_any_active()) {
		return;
	}

	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		if (_active(s) && !s->shared) {
			__drive_client_tick(&s->drive);
		}
	}
	_work();

	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		// A frame that couldn't be read ends a sound.
		if (s->state == CODEC_STREAM_STARTING) {
			const uint32_t half = s->config.blocks / 2;
			const uint32_t blocks = (half > START_BLOCKS_MIN) ? half : START_BLOCKS_MIN;

			// Any answer but OK is tried again: the ring isn't clear yet, or the driver's queue is full.
			if ((_all_written(s) || scsp_sound_feed_ahead_get(&s->feed) >= blocks * BLOCK_SAMPLES) &&
			    scsp_sound_feed_start(&s->feed, &s->play) == SCSP_SOUND_OK) {
				s->state = CODEC_STREAM_PLAYING;
			}
		} else if (s->state == CODEC_STREAM_PLAYING && _all_written(s) && scsp_sound_feed_played_get(&s->feed)) {
			codec_stream_sound_stop(i);
		}
	}
}

codec_stream_state_t
codec_stream_state_get(void)
{
	return codec_stream_sound_state_get(0);
}

codec_stream_state_t
codec_stream_sound_state_get(uint32_t sound)
{
	return (sound < CODEC_STREAM_SOUNDS) ? _sounds[sound].state : CODEC_STREAM_STOPPED;
}

uint32_t
codec_stream_position_get(void)
{
	return codec_stream_sound_position_get(0);
}

uint32_t
codec_stream_sound_position_get(uint32_t sound)
{
	if (sound >= CODEC_STREAM_SOUNDS) {
		return 0;
	}

	const sound_t * const s = &_sounds[sound];

	if (s->state == CODEC_STREAM_PAUSED) {
		return s->place;
	}
	return _active(s) ? _heard(s) : 0;
}

uint32_t
codec_stream_next_get(void)
{
	return codec_stream_sound_next_get(0);
}

uint32_t
codec_stream_sound_next_get(uint32_t sound)
{
	if (sound >= CODEC_STREAM_SOUNDS) {
		return 0;
	}

	const sound_t * const s = &_sounds[sound];

	if (s->state == CODEC_STREAM_PAUSED) {
		return s->place;
	}
	return _active(s) ? _sample_at(s, s->qoa.written) : 0;
}

void
codec_stream_stats_get(codec_stream_stats_t *stats)
{
	codec_stream_sound_stats_get(0, stats);
}

void
codec_stream_sound_stats_get(uint32_t sound, codec_stream_stats_t *stats)
{
	if (sound >= CODEC_STREAM_SOUNDS) {
		(void)memset(stats, 0, sizeof(*stats));
		return;
	}

	const sound_t * const s = &_sounds[sound];

	const drive_stats_t * const drive = &s->drive.stats;

	*stats = s->stats;
	stats->sectors = s->shared ? s->stats.sectors : drive->sectors;
	stats->resumed = drive->resumed;
	stats->read_again += drive->read_again;
	stats->again_fewer = drive->again_fewer;
	stats->again_more = drive->again_more;
	stats->again_transfer = drive->again_transfer;
	stats->again_count = drive->again_count;
	stats->xfer_error = drive->xfer_error;
	stats->xfer_hirq = drive->xfer_hirq;
	(void)memcpy(stats->xfer_cr, drive->xfer_cr, sizeof(stats->xfer_cr));
	stats->xfer_waits = drive->xfer_waits;
	stats->xfer_waits_most = drive->xfer_waits_most;
	stats->xfer_waits_end = drive->xfer_waits_end;
	stats->xfer_ehst_down = drive->xfer_ehst_down;
	stats->xfer_drdy_up = drive->xfer_drdy_up;
	stats->underruns = s->feed.underruns;
	stats->silent_blocks = s->feed.silent_blocks;
	stats->samples_ahead = (s->state == CODEC_STREAM_PLAYING) ? scsp_sound_feed_ahead_get(&s->feed) : 0;
	stats->sectors_ahead = !s->shared ? s->drive.reads.buffered : (_active(s) ? _sectors_ahead(s) : 0);
}

const scsp_sound_feed_t *
codec_stream_feed_get(void)
{
	return &_sounds[0].feed;
}

const scsp_sound_feed_t *
codec_stream_sound_feed_get(uint32_t sound)
{
	return (sound < CODEC_STREAM_SOUNDS) ? &_sounds[sound].feed : NULL;
}
