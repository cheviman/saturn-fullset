/**
 *    Name:         stream.c
 *    Description:  Streamed sound (#17): see stream.h. The windows in work RAM, the decoding and the feeds, from one
 *                  call a turn of the program's loop. The drive's reads, and the other reads while a sound plays, are
 *                  drive.c's, which the video player reads with too (#400).
 *    Version:      0.5.0
 *    Created:      30-11-2026
 *    Modified:     22-12-2026 (0.5.0: the drive's side moved to drive.c, the same behaviour; a play is refused while a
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
 *    the frames are found by the same order. Its commands are posted, and their answers read between two chunks of the
 *    decoding (drive.h).
 */

#include <errno.h>
#include <stddef.h>
#include <string.h>

#include <cpu/cache.h>
#include <cd-block/read.h>
#include <fs/cd/cdfs.h>

#include "drive.h"
#include "stream.h"

#define SECTOR_SIZE		CDFS_SECTOR_SIZE
#define SECTOR_MASK		(SECTOR_SIZE - 1)
#define WINDOW_SIZE		(CODEC_STREAM_WINDOW_SECTORS * SECTOR_SIZE)
#define CHANNELS_MAX		SCSP_SOUND_FEED_CHANNELS_MAX
#define BLOCK_SAMPLES		SCSP_SOUND_RING_BLOCK

// The sectors an update takes from the CD block for a sound at most, about 1 ms each: 44.1 kHz stereo needs 0.9 an
// update at CODEC_STREAM_UPDATES_MIN.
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

// The most slices of each channel decoded in one piece: 3,000 samples, less than a block of the feed.
#define PIECE_SLICES		150
// The slices of each channel decoded between two looks for a command's answer, while the master decodes: 160 samples
// of each channel, 0.75 ms for stereo (2.35 us a sample, #50), twice the native's answer time (0.38 ms).
#define ANSWER_SLICES		8
// The feed has had a delay when it has this much room: the next pieces are twice as large.
#define BEHIND_SAMPLES		(2 * BLOCK_SAMPLES)
// What is decoded before the sound starts: half the feed, and at least the two blocks its slots need clear of the
// writer (scsp/sound.h) and one more to write in.
#define START_BLOCKS_MIN	3

// The frame header's first longword is the channels and the rate, and its second the samples and the bytes (qoa.c).
#define HEADER_CHANNELS_SHIFT	24
#define HEADER_SAMPLES_SHIFT	16

// The SCSP plays a slot at 44.1 kHz times 2^OCT times (1024 + FNS) / 1024, with OCT from -8 to 7 (ST-077-R2 p. 73).
#define SCSP_RATE		44100
#define RATE_MIN		((SCSP_RATE + 255) / 256)
#define FNS_ONE			1024
#define PAN_MAX			31
#define SLOT_COUNT		32

// The SH-2's cache line (SH7604 hardware manual 8.2, p. 212).
#define CACHE_LINE		16

// A piece being decoded, on whichever SH-2: what goes to the other CPU and comes back from it, and nothing else in
// its cache lines. The second channel's samples are after the first's slices * CODEC_QOA_SLICE_SAMPLES.
typedef struct piece {
	codec_qoa_channel_t qoa[CHANNELS_MAX];
	uint32_t channels;
	uint32_t slices;
	uint32_t count;
	int16_t samples[CHANNELS_MAX * PIECE_SLICES * CODEC_QOA_SLICE_SAMPLES];
} __aligned(CACHE_LINE) piece_t;

// A sound: its configuration and feed, what plays, and the drive's and the decoding's sides of it.
typedef struct sound {
	codec_stream_config_t config;
	scsp_sound_feed_t feed;
	codec_stream_state_t state;
	// The stream's figures; the drive's are in drive.stats (codec_stream_sound_stats_get()).
	codec_stream_stats_t stats;
	uint8_t partition;
	drive_client_t drive;

	// What plays: the file's shape, and how it plays.
	codec_stream_file_t file;
	scsp_sound_play_t play;
	bool loop;
	uint32_t frames;
	uint32_t sectors;
	uint32_t loop_frame;
	uint32_t loop_skip;

	// The decoding's side. put and get are positions in the sequence, in bytes, as far as each has got: the window
	// holds what is between them. frame is the one at get, and its left samples once it's open. skip are the samples
	// still to be decoded and not heard, before a loop's first. done is how many of the piece's are in the feed
	// already.
	struct {
		uint32_t put;
		uint32_t get;
		uint32_t frame;
		uint32_t left;
		uint32_t skip;
		uint32_t tries;
		uint32_t done;
		cpu_job_id_t job;
		bool ended;
	} decoder;

	// The window, and room after it for what a frame that reaches its end goes on with at its start; each window
	// slot's record of the transfer that filled it (SLOT_*_SHIFT), for the first bad header (#821); and the piece.
	uint8_t *window;
	uint32_t *slot_info;
	piece_t *piece;
} sound_t;

// Each sound's buffers. The second's are only in a program that calls codec_stream_sound_init(): each is a section of
// its own, and --gc-sections drops what nothing refers to.
static uint8_t _window_0[WINDOW_SIZE + CODEC_QOA_FRAME_SIZE(CHANNELS_MAX)] __aligned(CACHE_LINE);
static uint32_t _slot_info_0[CODEC_STREAM_WINDOW_SECTORS];
static piece_t _piece_0;
static uint8_t _window_1[WINDOW_SIZE + CODEC_QOA_FRAME_SIZE(CHANNELS_MAX)] __aligned(CACHE_LINE);
static uint32_t _slot_info_1[CODEC_STREAM_WINDOW_SECTORS];
static piece_t _piece_1;

_Static_assert((WINDOW_SIZE & (WINDOW_SIZE - 1)) == 0, "a position in the window is its low bits");
_Static_assert(CODEC_STREAM_SECTORS_AHEAD > CODEC_STREAM_SECTORS_LOW, "a range has at least a sector");
_Static_assert(PIECE_SLICES * CODEC_QOA_SLICE_SAMPLES < BLOCK_SAMPLES, "a piece is less than a block");
_Static_assert(CODEC_STREAM_SOUNDS == 2, "a buffer for each sound");
_Static_assert(CODEC_STREAM_SOUNDS == DRIVE_CLIENTS, "a client of the drive for each sound");
_Static_assert(CODEC_STREAM_SOUNDS * CODEC_STREAM_SECTORS_AHEAD + CODEC_STREAM_READ_SECTORS <= 200,
    "the sounds' sectors and another read's fit the CD block's 200");

static sound_t _sounds[CODEC_STREAM_SOUNDS] = {
	{ .partition = CODEC_STREAM_PARTITION },
	{ .partition = CODEC_STREAM_PARTITION_SECOND }
};

static void _work(void);

static const drive_owner_t _stream = { .work = _work, .service = codec_stream_update };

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

// The OCT and FNS that play rate at its own speed, FNS rounded half up, 1024 being the next octave's 0 (ST-077-R2 p.
// 73-74): as satasset works them out (tools/asset/pcm.c).
static void
_pitch(uint32_t rate, scsp_sound_play_t *play)
{
	int32_t oct = 0;

	for (; rate < SCSP_RATE; rate *= 2) {
		oct--;
	}

	uint32_t fns = (FNS_ONE * (rate - SCSP_RATE) * 2 + SCSP_RATE) / (2 * SCSP_RATE);

	if (fns == FNS_ONE) {
		fns = 0;
		oct++;
	}
	play->oct = (int8_t)oct;
	play->fns = (uint16_t)fns;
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

	if (s->decoder.put - (s->decoder.get & ~(uint32_t)SECTOR_MASK) > WINDOW_SIZE - SECTOR_SIZE) {
		return NULL;
	}
	return &s->window[s->decoder.put & (WINDOW_SIZE - 1)];
}

static void
_client_taken(drive_client_t *client, uint32_t sector, uint32_t waits, uint32_t ends)
{
	sound_t * const s = client->owner;
	const uint32_t slot = (s->decoder.put / SECTOR_SIZE) % CODEC_STREAM_WINDOW_SECTORS;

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

// ---------- The decoding ----------

// With answers, the commands' answers are looked for between two chunks of ANSWER_SLICES while one is out: the
// master's decoding. With none out, the rest is decoded at once: a chunk's calls cost what they save.
static void
_piece_decode(piece_t *piece, bool answers)
{
	uint32_t counts[CHANNELS_MAX] = { 0 };
	uint32_t slices;

	for (uint32_t at = 0; at < piece->slices; at += slices) {
		slices = piece->slices - at;

		if (answers) {
			// A take is two answers, a chunk each; one started later would be waited for at the update's end.
			__drive_take_allow(piece->slices - at >= 2 * ANSWER_SLICES);
			__drive_step(false);
			if (!__drive_pending()) {
				// The piece's last look: a take from now on would be waited for.
				__drive_take_allow(false);
			} else if (slices > ANSWER_SLICES) {
				slices = ANSWER_SLICES;
			}
		}
		for (uint32_t c = 0; c < piece->channels; c++) {
			counts[c] += codec_qoa_slices_decode(&piece->qoa[c],
			    &piece->samples[(c * piece->slices + at) * CODEC_QOA_SLICE_SAMPLES], slices);
		}
	}
	piece->count = counts[0];
}

// The job. The job system purges the piece's own fields from this CPU's cache; the slices, which the master wrote into
// the window, are for the job to purge (cpu/job.h). The channels' are together, the first's first.
static void
_piece_job(void *arg)
{
	piece_t * const piece = arg;

	cpu_cache_area_purge((void *)(uintptr_t)piece->qoa[0].slice, piece->slices * piece->qoa[0].stride);
	_piece_decode(piece, false);
}

// The frame at get, if all of it is in the window: opens it. One that isn't the frame the file must have there is read
// again some times, since it may have been read wrong, and then the sound fails.
static bool
_frame_open(sound_t *s)
{
	const codec_qoa_info_t * const info = &s->file.info;
	const uint32_t size = _frame_size(info, s->decoder.frame);
	const uint32_t samples = _frame_samples(info, s->decoder.frame);

	if (s->decoder.ended || (int32_t)(s->decoder.put - s->decoder.get) < (int32_t)size) {
		return false;
	}

	const uint32_t at = s->decoder.get & (WINDOW_SIZE - 1);

	if (at + size > WINDOW_SIZE) {
		(void)memcpy(&s->window[WINDOW_SIZE], s->window, at + size - WINDOW_SIZE);
	}

	// Every offset of a frame is a multiple of 8 (qoa.h's sizes), and the window starts on a cache line.
	const uint32_t * const header = (const uint32_t *)(const void *)&s->window[at];
	bool good = header[0] == ((info->channels << HEADER_CHANNELS_SHIFT) | info->rate) &&
	    header[1] == ((samples << HEADER_SAMPLES_SHIFT) | size);

	for (uint32_t c = 0; good && c < info->channels; c++) {
		good = codec_qoa_frame_begin(&s->piece->qoa[c], header, size, c) == (int32_t)size;
	}
	if (good) {
		s->decoder.tries = 0;
		s->decoder.left = samples;
		return true;
	}

	s->stats.again_frame++;
	if (s->stats.bad_header[0] == 0 && s->stats.bad_header[1] == 0) {
		const uint32_t slot = (s->decoder.get / SECTOR_SIZE) % CODEC_STREAM_WINDOW_SECTORS;
		const uint32_t * const head = (const uint32_t *)(const void *)&s->window[slot * SECTOR_SIZE];

		s->stats.bad_header[0] = header[0];
		s->stats.bad_header[1] = header[1];
		s->stats.bad_where = (s->stats.loops << WHERE_LOOPS_SHIFT) | (s->decoder.frame & COUNT_MASK);
		s->stats.bad_get = s->decoder.get;
		s->stats.bad_slot = s->slot_info[slot];
		s->stats.bad_slot_before = s->slot_info[(slot + CODEC_STREAM_WINDOW_SECTORS - 1) % CODEC_STREAM_WINDOW_SECTORS];
		s->stats.bad_slot_head[0] = head[0];
		s->stats.bad_slot_head[1] = head[1];
	}
	s->decoder.tries++;
	if (s->decoder.tries > FRAME_TRIES) {
		codec_stream_sound_stop((uint32_t)(s - _sounds));
		s->state = CODEC_STREAM_FAILED;
		return false;
	}
	s->stats.read_again++;
	// A sector of the old sequence on its way ends first, and nothing more of it is taken this update.
	__drive_client_hold(&s->drive);
	const uint32_t offset = _frame_offset(info, s->decoder.frame);

	_window_begin(s, offset);
	__drive_client_seek(&s->drive, offset / SECTOR_SIZE);
	return false;
}

// The open frame is all decoded: goes on to the next one, which after the last is the loop's.
static void
_frame_close(sound_t *s)
{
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
	s->decoder.skip = s->loop_skip;
	s->stats.loops++;
}

// Writes what is left of the decoded piece to the feed. False when there is no room for all of it yet.
static bool
_piece_write(sound_t *s)
{
	const piece_t * const piece = s->piece;
	const uint32_t left = piece->count - s->decoder.done;

	if (left == 0) {
		return true;
	}

	const int16_t * const samples[CHANNELS_MAX] = {
		&piece->samples[s->decoder.done],
		&piece->samples[piece->slices * CODEC_QOA_SLICE_SAMPLES + s->decoder.done]
	};

	s->decoder.done += scsp_sound_feed_write(&s->feed, samples, left);
	return s->decoder.done == piece->count;
}

// A piece was decoded.
static void
_piece_decoded(sound_t *s)
{
	// What comes before the loop's first sample isn't heard.
	s->decoder.done = (s->decoder.skip < s->piece->count) ? s->decoder.skip : s->piece->count;
	s->decoder.skip -= s->decoder.done;
	s->decoder.left -= s->piece->count;
	if (s->decoder.left == 0) {
		_frame_close(s);
	}
}

// Decodes up to slices slices of each channel into the feed, or with a job: the piece that was being decoded goes to
// the feed, and another is given out.
static void
_decode(sound_t *s, uint32_t slices)
{
	piece_t * const piece = s->piece;

	if (s->decoder.job != CPU_JOB_NONE) {
		if (!cpu_jobs_done(s->decoder.job)) {
			return;
		}
		s->decoder.job = CPU_JOB_NONE;
		_piece_decoded(s);
	}

	while (_piece_write(s) && slices != 0) {
		const uint32_t room = scsp_sound_feed_room_get(&s->feed) / CODEC_QOA_SLICE_SAMPLES;

		if (room == 0 || (s->decoder.left == 0 && !_frame_open(s))) {
			return;
		}

		uint32_t count = (s->decoder.left + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES;

		count = (slices < count) ? slices : count;
		count = (room < count) ? room : count;
		count = (count < PIECE_SLICES) ? count : PIECE_SLICES;
		slices -= count;
		piece->channels = s->file.info.channels;
		piece->slices = count;

		if (s->config.workers == CPU_JOB_MASTER) {
			_piece_decode(piece, true);
			_piece_decoded(s);
			continue;
		}

		const uint32_t fields = offsetof(piece_t, samples);
		const cpu_job_t job = {
			.run = _piece_job,
			.arg = piece,
			.arg_size = fields,
			.out = piece,
			.out_size = fields + piece->channels * count * CODEC_QOA_SLICE_SAMPLES * sizeof(int16_t),
			.where = s->config.workers
		};

		// Nothing of the piece before is left: until this one is done there is nothing to write.
		piece->count = 0;
		s->decoder.done = 0;
		s->decoder.job = cpu_jobs_post(&job);
		return;
	}
}

// The slices of each channel to decode now: what the sound plays between two updates, or twice that when it's behind
// or hasn't started. A job isn't the master's time, so it's always the larger.
static uint32_t
_slices_wanted(sound_t *s)
{
	const uint32_t samples = (s->file.info.rate + s->config.updates - 1) / s->config.updates;
	const uint32_t slices = (samples + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES;
	const bool more = s->state == CODEC_STREAM_STARTING || s->config.workers != CPU_JOB_MASTER ||
	    scsp_sound_feed_room_get(&s->feed) >= BEHIND_SAMPLES;
	const uint32_t wanted = more ? 2 * slices : slices;

	return (wanted < PIECE_SLICES) ? wanted : PIECE_SLICES;
}

// Whether all of the sound is in the feed.
static bool
_all_written(const sound_t *s)
{
	return s->decoder.ended && s->decoder.job == CPU_JOB_NONE && s->decoder.done == s->piece->count;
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
	if (s->drive.reads.filled && s->drive.reads.request != DRIVE_SECTOR_NONE &&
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
			s->drive.reads.takes = UPDATE_SECTORS;
		}
	}
	__drive_step(false);
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		if (_active(s) && !_all_written(s)) {
			_decode(s, _slices_wanted(s));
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
_init(uint32_t sound, const codec_stream_config_t *config, uint8_t *window, uint32_t *slot_info, piece_t *piece)
{
	sound_t * const s = &_sounds[sound];

	if (config == NULL || config->channels < 1 || config->channels > CHANNELS_MAX ||
	    config->slot + config->channels > SLOT_COUNT || config->blocks < SCSP_SOUND_FEED_BLOCKS_MIN ||
	    config->blocks > SCSP_SOUND_FEED_BLOCKS_MAX || config->updates < CODEC_STREAM_UPDATES_MIN ||
	    config->updates > CODEC_STREAM_UPDATES_MAX || (config->workers & CPU_JOB_CPUS) == 0 ||
	    (config->workers & ~CPU_JOB_CPUS) != 0) {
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
	__drive_sound_lost_add(_sound_lost);
	s->config = *config;
	s->window = window;
	s->slot_info = slot_info;
	s->piece = piece;
	if (config->workers != CPU_JOB_MASTER && !cpu_jobs_started()) {
		cpu_jobs_init();
	}
	return CODEC_STREAM_OK;
}

int32_t
codec_stream_init(const codec_stream_config_t *config)
{
	return _init(0, config, _window_0, _slot_info_0, &_piece_0);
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
	return _init(sound, config, _window_1, _slot_info_1, &_piece_1);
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

int32_t
codec_stream_sound_play(uint32_t sound, const codec_stream_file_t *file, const codec_stream_play_t *play)
{
	if (sound >= CODEC_STREAM_SOUNDS) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}

	sound_t * const s = &_sounds[sound];

	if (s->feed.address == 0) {
		return CODEC_STREAM_ERROR_SOUND;
	}
	if (file == NULL || play == NULL || file->info.samples == 0 || file->info.channels < 1 ||
	    file->info.channels > s->config.channels || file->info.rate < RATE_MIN || file->info.rate > SCSP_RATE ||
	    play->pan > PAN_MAX) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}
	if (play->loop && (play->loop_start >= file->info.samples ||
	    file->info.samples - play->loop_start < CODEC_QOA_FRAME_SAMPLES)) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}
	// The drive is the background reads' while one is queued (cd-block/read.h, #682), and a video's while it plays
	// (video_play.h): refused, not cut.
	if (cd_read_busy() || __drive_busy(&_stream)) {
		return CODEC_STREAM_ERROR_BUSY;
	}

	codec_stream_sound_stop(sound);

	s->file = *file;
	s->play = (scsp_sound_play_t) { .level = play->level, .pan = play->pan };
	_pitch(file->info.rate, &s->play);
	s->loop = play->loop;
	s->frames = _frames(&file->info);
	s->sectors = (_file_size(&file->info) + SECTOR_MASK) / SECTOR_SIZE;
	s->loop_frame = play->loop ? play->loop_start / CODEC_QOA_FRAME_SAMPLES : 0;
	s->loop_skip = play->loop ? play->loop_start % CODEC_QOA_FRAME_SAMPLES : 0;

	// The driver takes its commands at once: with the queue full, it's a moment until there is room.
	for (uint32_t i = 0; scsp_sound_feed_open(&s->feed, s->config.slot, (uint8_t)file->info.channels) != SCSP_SOUND_OK;
	    i++) {
		if (i != 0) {
			return CODEC_STREAM_ERROR_SOUND;
		}
		scsp_sound_sync();
	}

	(void)memset(&s->stats, 0, sizeof(s->stats));
	(void)memset(s->slot_info, 0, CODEC_STREAM_WINDOW_SECTORS * sizeof(s->slot_info[0]));
	s->stats.samples_ahead_min = UINT32_MAX;
	s->stats.sectors_ahead_min = UINT32_MAX;
	(void)memset(&s->decoder, 0, sizeof(s->decoder));
	s->decoder.job = CPU_JOB_NONE;
	s->piece->count = 0;

	const uint32_t offset = _frame_offset(&file->info, 0);

	_window_begin(s, offset);
	(void)__drive_client_set(&_stream, sound, &s->drive);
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
	s->state = CODEC_STREAM_STARTING;
	__drive_client_start(&s->drive, offset / SECTOR_SIZE);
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
	if (sound >= CODEC_STREAM_SOUNDS || !_active(&_sounds[sound])) {
		return;
	}

	sound_t * const s = &_sounds[sound];

	// A sector on its way ends first, and nothing more is asked for this sound.
	__drive_client_hold(&s->drive);
	if (s->decoder.job != CPU_JOB_NONE) {
		cpu_jobs_job_wait(s->decoder.job);
		s->decoder.job = CPU_JOB_NONE;
	}
	// As in codec_stream_sound_play().
	while (scsp_sound_feed_stop(&s->feed) == SCSP_SOUND_ERROR_QUEUE_FULL) {
		scsp_sound_sync();
	}
	__drive_client_stop(&s->drive);
	s->state = CODEC_STREAM_STOPPED;
}

void
codec_stream_update(void)
{
	if (!_any_active()) {
		return;
	}

	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		if (_active(s)) {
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
	stats->sectors = drive->sectors;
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
	stats->sectors_ahead = s->drive.reads.buffered;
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
