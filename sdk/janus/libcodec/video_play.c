/**
 *    Name:         video_play.c
 *    Description:  The video player (#400): see video_play.h. A video's sectors read ahead into a ring in work RAM, its
 *                  sound decoded into a feed of the sound driver, its frames decoded into two work frames and copied to
 *                  two bitmaps that swap at a vertical blank, each at its time in the sound, from one call a field.
 *    Version:      0.2.1
 *    Created:      22-12-2026
 *    Modified:     25-12-2026 (0.2.1: the sound's reserve is made up in the fields with no picture to decode, #1037);
 *                  24-12-2026 (0.2.0: another read's trips fit in what is ahead, and the pictures are decoded
 *                  meanwhile, #1022);
 *                  24-12-2026 (0.1.1: after a pause of the drive the picture catches up first, #984); 22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The file is read once, in order (drive.h), and two cursors walk the chunks in the ring: the sound's, ahead by
 *    what the feed holds, and the picture's. The ring's room is what neither of them needs any more.
 *
 *    A frame decodes into buffer n & 1 from n - 1 in the other, and a key frame writes into both (codec/video.h), so a
 *    frame is decoded only when the one before is copied to VRAM or skipped. The copy goes to the bitmap that isn't
 *    shown; the swap, with the palette when it changed, is left for the next vertical blank, when the frame's time is
 *    there.
 */

#include <errno.h>
#include <stddef.h>
#include <string.h>

#include <cd-block/read.h>
#include <cpu/cache.h>
#include <cpu/intc.h>
#include <cpu/job.h>
#include <cpu/perf.h>
#include <fs/cd/cdfs.h>
#include <scsp.h>
#include <scu/dma.h>
#include <vdp.h>

#include "drive.h"
#include "qoa_feed.h"
#include "stream.h"
#include "video_play.h"

#define SECTOR_SIZE		CDFS_SECTOR_SIZE
#define BLOCK_SAMPLES		SCSP_SOUND_RING_BLOCK
#define CHANNELS_MAX		SCSP_SOUND_FEED_CHANNELS_MAX

// The sectors taken from the CD block in an update at most, about 1 ms each. 2 an update at 60 a second are 240 KB/s,
// past what a 2x drive's figures leave a video; more in each made frames late (video.h's sample: 19 of 120 with 4).
// With the ring under half full, after a stall of the drive, REFILL_SECTORS. Filling the ring at the start takes more.
#define UPDATE_SECTORS		2
#define REFILL_SECTORS		4
#define START_SECTORS		16
// The sectors in the CD block below which the next range is asked for: with 96 to read, which take a console's drive
// 0.87 s with their Play (131 ms, cheviman/saturn-chevoz#284, and 7.7 ms each, #34) and play 0.94 at 205 KB/s. If the
// drive is slower fewer are left, and the range is longer. It was 24, enough for a seek, but then another read found
// 0.4 s less ahead, and had to wait for it (#1022).
#define SECTORS_LOW		72
// The ring of work RAM in sectors: what codec_video_play_memory_get() asks for is this many of the largest chunk and
// RING_SPARE more; what start() takes at least is one of them and the spare. The sound's cursor is some 3 chunks ahead
// of the picture's (a feed of 743 ms, 4 frames a chunk at 15 a second).
#define RING_CHUNKS		3
#define RING_SPARE		8
// The blocks of the feed there are before the sound starts: half of it, and at least the two its slots need clear of
// the writer (scsp/sound.h) and one more to write in, as in stream.c.
#define START_BLOCKS_MIN	3
// The blocks the feed must have for the sound's decoding to go no faster than it plays while the picture is behind:
// 0.37 s at 44.1 kHz, half of the feed.
#define BEHIND_BLOCKS		4
// The feed's blocks empty at which its decoding goes twice as fast as it plays, and in a call that decodes a picture's
// half too: both together take longer than a field.
#define MORE_BLOCKS		2
#define MORE_BLOCKS_PICTURE	3
// The frames skipped in a row at most: a picture that moves, however late the decoding is.
#define SKIPS_IN_A_ROW		3
// How long nothing may happen, of the calls' time, before the video fails.
#define STALL_SECONDS		10
// The first sectors of a file a chunk may come wrong before the video fails.
#define CHUNK_TRIES		3
// The sectors a chunk may take: a ring of RING_CHUNKS of them fits work RAM.
#define CHUNK_SECTORS_MAX	200

#define SECOND_MS		1000

// The time base of a video without sound: microseconds.
#define SILENT_RATE		1000000U
// The samples' position of the feed, as scsp.h counts it: blocks modulo 65,536.
#define POSITION_MASK		0x0FFFFFFFU
// The SCSP plays a slot at 44.1 kHz times 2^OCT times (1024 + FNS) / 1024, with OCT from -8 to 7 (ST-077-R2 p. 73).
#define SCSP_RATE		44100
#define RATE_MIN		((SCSP_RATE + 255) / 256)

// The frame's header: its flags, and its bytes at offset 20 (video.h's table).
#define FRAME_BYTES_OFFSET	20
// A QOA frame's header: the channels and the rate, and the samples and the bytes (qoa.c).
#define QOA_CHANNELS_SHIFT	24
#define QOA_SAMPLES_SHIFT	16
#define QOA_LOW_MASK		0xFFFFU
#define QOA_ALIGN		8

// The bitmap of each frame: 512x256.
#define BITMAP_WIDTH		512
#define BITMAP_HEIGHT		256
// Colour RAM's words in a bank of 256 colours, and its banks in mode 1 (2,048 colours); mode 0 holds half (1,024
// colours, ST-058-R2 p. 333).
#define BANK_COLOURS		256
#define BANKS			8
// RGB555's black, opaque: its top bit set (ST-058-R2 p. 92).
#define RGB_BLACK		0x80008000U

// The lines of a field, NTSC's and PAL's, and its time (ST-058-R2 p. 15).
#define LINES_NTSC		263
#define LINES_PAL		313
#define FIELD_US_NTSC		16683
#define FIELD_US_PAL		20000

// The SCU's DMA level that copies frames: 0, which the VBlank-in doesn't use (dma.h).
#define COPY_LEVEL		0
// The table of an indirect transfer is on a boundary of the next power of two over its size (dma.h): 256 rows of 12
// bytes, 4,096.
#define TABLE_ALIGN		4096
// Work RAM-H's addresses, cached and cache-through (scu/map.h): what the SCU's DMA reads. Work RAM-L it doesn't.
#define HWRAM_MASK		0x0E000000U
#define HWRAM_BASE		0x06000000U

// The silences after underruns kept apart at once: one is past once the slot has played the feed's ring, 0.74 s, and
// another within that is rare. A fifth counts the oldest as played.
#define GAPS			4

#define ALIGN_16(x)		(((x) + 15U) & ~15U)

// A cursor over the chunks in the ring: positions are bytes of the sequence, the file after its header's sector.
typedef struct cursor {
	// The chunk's header, the next item in it and where its items end, and the next chunk.
	uint32_t chunk;
	uint32_t at;
	uint32_t end;
	uint32_t next;
	// Whether the header at chunk was read, and whether it is the last chunk.
	bool open;
	bool last;
	// The frames left in it (the picture's), and the bytes of the item open (the sound's).
	uint32_t frames;
	uint32_t size;
	// The sound's: the frame after the chunk's last, the next chunk's sectors, and the samples of the QOA frames it
	// has taken, of all the chunks.
	uint32_t after;
	uint32_t next_sectors;
	uint32_t samples;
	// No more: the last chunk's items are all done.
	bool ended;
} cursor_t;

// A half of a frame as a job.
typedef struct half_job {
	const codec_video_decoder_t *decoder;
	codec_video_frame_t frame;
	uint32_t half;
	void *current;
	void *previous;
	int32_t result;
} __aligned(QOA_FEED_CACHE_LINE) half_job_t;

typedef enum back {
	BACK_FREE,
	BACK_COPYING,
	BACK_READY
} back_t;

static struct {
	codec_video_play_config_t config;
	scsp_sound_feed_t feed;
	codec_video_play_state_t state;
	codec_video_play_stats_t stats;
	drive_client_t drive;
	qoa_feed_t qoa;

	codec_video_play_file_t file;
	bool sound;
	scsp_sound_play_t play;

	// The work RAM: two frames, the ring and the tail where what reaches its end goes on.
	uint8_t *frames[2];
	uint32_t frame_size;
	uint8_t *ring;
	uint32_t ring_size;
	// The milliseconds a chunk plays.
	uint32_t chunk_ms;

	// The bytes of the sequence in the ring so far.
	uint32_t put;
	cursor_t picture;
	cursor_t voice;
	uint32_t tries;
	bool failed;

	// The picture: the frames decoded, those copied or skipped, the halves done of the one being decoded and its
	// bytes, whether one is open, the jobs out, and whether it was counted as waited for.
	uint32_t decoded;
	uint32_t released;
	uint32_t halves;
	uint32_t bytes;
	bool open;
	bool waited;
	codec_video_frame_t frame;
	cpu_job_id_t jobs[CODEC_VIDEO_HALVES];

	// The screen: the bitmaps, which one is shown, what is in the other, and whether its swap may still be to come.
	vdp2_scrn_bitmap_format_t format;
	uintptr_t bitmaps[2];
	uint32_t front;
	back_t back;
	uint32_t back_frame;
	bool flip_pending;
	bool shown;
	uint32_t skips;
	uint32_t palette_serial;
	uint32_t back_serial;
	uint32_t front_serial;

	// The clock: in units of rate, samples of the sound or microseconds. pos runs with the FRT; fraction is what
	// it has of the next one, in units of 1 / hz.
	uint32_t rate;
	uint32_t hz;
	uint32_t ticks;
	uint32_t pos;
	uint32_t fraction;
	uint32_t blocks;
	uint16_t entered;
	uint32_t position;
	// The silences the feed skipped to after underruns, in the samples it writes: those not yet all played, the
	// samples of the ones that are, and the feed's write position and skipped samples as last seen.
	struct {
		uint32_t start;
		uint32_t length;
	} gaps[GAPS];
	uint32_t gap_count;
	uint32_t gap_played;
	uint32_t silence;
	uint32_t written;
	bool running;
	// The ticks of calls since something happened, and the sum of what has.
	uint32_t stall;
	uint32_t progress;
	// Whether the last frame shown came later than the vertical blank nearest its time.
	bool behind;
} _video;

static codec_video_decoder_t _decoder;
static uint8_t _piece[QOA_FEED_PIECE_SIZE(SCSP_SOUND_FEED_CHANNELS_MAX, QOA_FEED_PIECE_SLICES)]
    __aligned(QOA_FEED_CACHE_LINE);
static uint16_t _palettes[2][BANK_COLOURS] __aligned(QOA_FEED_CACHE_LINE);
static scu_dma_xfer_t _table[BITMAP_HEIGHT] __aligned(TABLE_ALIGN);
static half_job_t _halves[CODEC_VIDEO_HALVES];

_Static_assert(CODEC_VIDEO_PLAY_HEIGHT_MAX <= BITMAP_HEIGHT && CODEC_VIDEO_PLAY_WIDTH_MAX <= BITMAP_WIDTH,
    "a video fits the bitmap");
_Static_assert(CODEC_VIDEO_PLAY_SECTORS_AHEAD + CODEC_STREAM_READ_SECTORS <= 200,
    "the video's sectors and another read's fit the CD block's 200");

static void _work(void);
static uint8_t *_client_room(const drive_client_t *client);
static uint32_t _elapsed(void);
static uint32_t _clock(uint32_t ticks);
static void _picture_follow(uint32_t now);
static void _least(void);
static bool _all_written(void);
static bool _read_to(uint32_t position);
static uint32_t _due(uint32_t frame);
static uint32_t _voice_open(void *owner, qoa_feed_piece_t *piece);
static void _voice_close(void *owner);

static const drive_owner_t _player = { .work = _work, .service = codec_video_play_update };
static const qoa_feed_source_t _source = { .open = _voice_open, .close = _voice_close };

static bool
_active(void)
{
	return _video.state == CODEC_VIDEO_PLAY_STARTING || _video.state == CODEC_VIDEO_PLAY_PLAYING;
}

static uint32_t
_min(uint32_t a, uint32_t b)
{
	return (a < b) ? a : b;
}

static uint32_t
_max(uint32_t a, uint32_t b)
{
	return (a > b) ? a : b;
}

// ---------- The ring ----------

// size bytes of the ring from the sequence's position, in one piece: what reaches the ring's end goes on in the tail.
static const uint8_t *
_ring(uint32_t position, uint32_t size)
{
	const uint32_t at = position % _video.ring_size;

	if (at + size > _video.ring_size) {
		(void)memcpy(&_video.ring[_video.ring_size], _video.ring, at + size - _video.ring_size);
	}
	return &_video.ring[at];
}

static bool
_have(uint32_t position, uint32_t size)
{
	return (int32_t)(_video.put - (position + size)) >= 0;
}

// The oldest byte a cursor still needs, a sector's start, or UINT32_MAX with nothing left.
static uint32_t
_needed(const cursor_t *cursor)
{
	if (cursor->ended) {
		return UINT32_MAX;
	}
	return (cursor->open ? cursor->at : cursor->chunk) & ~(uint32_t)(SECTOR_SIZE - 1);
}

// The chunk at a cursor, when its header is in the ring. A header that isn't the chunk the file must have there is
// read again some times, since it may have been read wrong, and then the video fails. The picture's cursor gives the
// first frame it must have.
static bool
_chunk_open(cursor_t *cursor, bool picture)
{
	if (!_have(cursor->chunk, CODEC_VIDEO_CHUNK_SIZE)) {
		return false;
	}

	const uint8_t * const data = _ring(cursor->chunk, CODEC_VIDEO_CHUNK_SIZE);
	const codec_video_info_t * const info = &_video.file.info;
	codec_video_chunk_t chunk;
	// The file says where the sound starts and how long the next chunk is: a frame header read off a boundary is an
	// address error, and a next chunk past the file is one the sound would wait for without end.
	bool good = codec_video_chunk_get(data, info->sectors_max * SECTOR_SIZE, &chunk) == 0 &&
	    chunk.sectors != 0 && chunk.sectors <= info->sectors_max && chunk.next_sectors <= info->sectors_max &&
	    cursor->chunk / SECTOR_SIZE + 1 + chunk.sectors + chunk.next_sectors <= _video.file.sectors &&
	    (chunk.sound_size == 0 || (uint32_t)(chunk.sound - data) % CODEC_VIDEO_ALIGN == 0);

	if (good && picture) {
		good = chunk.first_frame == _video.decoded && chunk.frames != 0 &&
		    chunk.frames <= info->frames - _video.decoded &&
		    (chunk.next_sectors != 0 || chunk.first_frame + chunk.frames == info->frames);
	}
	if (!good) {
		_video.tries++;
		if (_video.tries > CHUNK_TRIES) {
			_video.failed = true;
			return false;
		}
		_video.stats.read_again++;
		// What is from this chunk on is read again; what came before it stays.
		__drive_client_hold(&_video.drive);
		_video.put = cursor->chunk;
		__drive_client_seek(&_video.drive, cursor->chunk / SECTOR_SIZE + 1);
		return false;
	}
	// A chunk's sound is taken once the drive has read the whole chunk, into the ring or the CD block, so that a
	// stall of the drive stops the sound and the picture at the same chunk: its sound comes before its pictures, and
	// played early it left frames to be shown seconds late (video_play.py's late disc).
	if (!picture && !_read_to(cursor->chunk + chunk.sectors * SECTOR_SIZE)) {
		return false;
	}

	const uint8_t * const items = picture ? chunk.video : chunk.sound;

	cursor->at = cursor->chunk + (uint32_t)(items - data);
	cursor->end = cursor->at + (picture ? chunk.video_size : chunk.sound_size);
	cursor->next = cursor->chunk + chunk.sectors * SECTOR_SIZE;
	cursor->last = chunk.next_sectors == 0;
	cursor->frames = chunk.frames;
	cursor->after = chunk.first_frame + chunk.frames;
	cursor->next_sectors = chunk.next_sectors;
	cursor->open = true;
	return true;
}

static void
_chunk_close(cursor_t *cursor)
{
	cursor->open = false;
	if (cursor->last) {
		cursor->ended = true;
	} else {
		cursor->chunk = cursor->next;
	}
}

// ---------- The drive's client ----------

static uint32_t
_client_next(const drive_client_t *client, uint32_t sector)
{
	(void)client;
	return (sector + 1 < _video.file.sectors) ? sector + 1 : DRIVE_SECTOR_NONE;
}

// Whether the drive has read the file up to a position of the ring: what was taken and what the CD block holds.
static bool
_read_to(uint32_t position)
{
	return (int32_t)(_video.put + _video.drive.reads.buffered * SECTOR_SIZE - position) >= 0;
}

static uint8_t *
_client_room(const drive_client_t *client)
{
	(void)client;

	const uint32_t voice = _needed(&_video.voice);
	uint32_t oldest = _needed(&_video.picture);

	oldest = (voice < oldest) ? voice : oldest;
	// Signed: a cursor past what is read, at the next chunk, leaves the whole ring free.
	if (oldest != UINT32_MAX && (int32_t)(_video.put + SECTOR_SIZE - oldest) > (int32_t)_video.ring_size) {
		return NULL;
	}
	return &_video.ring[_video.put % _video.ring_size];
}

static void
_client_taken(drive_client_t *client, uint32_t sector, uint32_t waits, uint32_t ends)
{
	(void)client;
	(void)sector;
	(void)waits;
	(void)ends;
	_video.put += SECTOR_SIZE;
}

// What another read waits for goes on until the video runs out: an underrun of its sound, or, with no sound to come, a
// frame waited for. While there is sound, a frame that waits is a drive that has to stay (#1022).
static uint32_t
_client_underruns(const drive_client_t *client)
{
	(void)client;
	return (_video.sound ? _video.feed.underruns : 0) + (_video.voice.ended ? _video.stats.waits : 0);
}

// The time some sectors play, as if every chunk were the largest.
static uint32_t
_sectors_ms(uint32_t sectors)
{
	return sectors * _video.chunk_ms / _video.file.info.sectors_max;
}

// How long the video plays with what is read, if the drive leaves now: the sound in the feed, or nothing for a silent
// one, and the chunks past the one its cursor is in, less one: the last, half read, gives no sound until the drive is
// back and has read the rest, which takes less than it plays. DRIVE_RESERVE_MS is left out too. What is left of the
// chunk the cursor is in isn't counted.
static uint32_t
_client_ahead(const drive_client_t *client)
{
	if (_read_to((_video.file.sectors - 1) * SECTOR_SIZE)) {
		return UINT32_MAX;
	}

	const bool sound = !_video.voice.ended;
	const cursor_t * const front = sound ? &_video.voice : &_video.picture;
	const int32_t bytes = (int32_t)(_video.put + client->reads.buffered * SECTOR_SIZE -
	    (front->open ? front->next : front->chunk));
	const uint32_t sectors = (bytes > 0) ? (uint32_t)bytes / SECTOR_SIZE : 0;
	const uint32_t feed = sound ? scsp_sound_feed_ahead_get(&_video.feed) * SECOND_MS / _video.rate : 0;
	const uint32_t ahead = feed + _sectors_ms(sectors);
	const uint32_t cut = _video.chunk_ms + DRIVE_RESERVE_MS;

	return (ahead > cut) ? ahead - cut : 0;
}

// ---------- The sound ----------

static uint32_t
_voice_open(void *owner, qoa_feed_piece_t *piece)
{
	(void)owner;

	cursor_t * const voice = &_video.voice;
	const codec_video_info_t * const info = &_video.file.info;

	for (;;) {
		if (voice->ended || (!voice->open && !_chunk_open(voice, false))) {
			return 0;
		}
		if (voice->at < voice->end) {
			break;
		}
		_chunk_close(voice);
	}
	if (!_have(voice->at, CODEC_QOA_FRAME_HEADER_SIZE)) {
		return 0;
	}

	const uint32_t * const header =
	    (const uint32_t *)(const void *)_ring(voice->at, CODEC_QOA_FRAME_HEADER_SIZE);
	const uint32_t channels = header[0] >> QOA_CHANNELS_SHIFT;
	const uint32_t samples = header[1] >> QOA_SAMPLES_SHIFT;
	const uint32_t size = header[1] & QOA_LOW_MASK;

	if (channels != info->sound_channels || samples == 0 || samples > CODEC_QOA_FRAME_SAMPLES ||
	    size % QOA_ALIGN != 0 || size < CODEC_QOA_FRAME_HEADER_SIZE ||
	    size > CODEC_QOA_FRAME_SIZE(CHANNELS_MAX) || size > voice->end - voice->at) {
		_video.failed = true;
		return 0;
	}
	if (!_have(voice->at, size)) {
		return 0;
	}
	// A chunk's sound is whole QOA frames, so its last one goes on past its pictures, up to 0.1 s: it waits for the
	// next chunk, whose pictures those are. Without it, a stall let the sound run on and left two frames to be shown
	// seconds after it (video_play.py's late disc).
	if (!voice->last && voice->samples + samples > _due(voice->after) &&
	    !_read_to(voice->next + voice->next_sectors * SECTOR_SIZE)) {
		return 0;
	}

	const uint32_t * const frame = (const uint32_t *)(const void *)_ring(voice->at, size);

	for (uint32_t c = 0; c < channels; c++) {
		if (codec_qoa_frame_begin(&piece->qoa[c], frame, size, c) != (int32_t)size) {
			_video.failed = true;
			return 0;
		}
	}
	piece->channels = channels;
	voice->size = size;
	voice->samples += samples;
	return samples;
}

static void
_voice_close(void *owner)
{
	(void)owner;
	_video.voice.at += _video.voice.size;
}

static bool
_all_written(void)
{
	return _video.voice.ended && __qoa_feed_idle(&_video.qoa);
}

// The samples of the sound the slot has still to play.
static uint32_t
_voice_ahead(void)
{
	return (_video.qoa.written > _video.position) ? _video.qoa.written - _video.position : 0;
}

static void
_sound_decode(void)
{
	if (!_video.sound || _video.failed || _all_written()) {
		return;
	}

	// After a pause of the drive the feed, the ring and the picture all have to catch up on the CPU's spare time. The
	// sound's reserve and the ring's fill more slowly until the picture has: with the drive held 4 s, 19 frames of a
	// video that takes all of its rate came late, 45 ms at most, where 27 had, 56 ms (video_play.py's late disc). With
	// 3 blocks and not 4 they were 10 and 27 ms, but another read then left the sound 0.2 s ahead, and not 0.28.
	//
	// Nor does the reserve fill in a call that decodes a picture's half, while it is short of less than a block: twice
	// the sound is 11.4 ms and the half 6.6 ms, 18.2 ms with the rest, so the call ended a field later than it should
	// and the picture ready to be swapped in it was shown a field late (#1037). The calls after a picture's halves,
	// two of each four at 15 pictures a second, have room for it.
	const bool picture = _video.config.workers != CPU_JOB_SLAVE && _video.released == _video.decoded &&
	    _video.decoded < _video.file.info.frames;
	const uint32_t room = scsp_sound_feed_room_get(&_video.feed);
	const bool wait = _voice_ahead() >= BEHIND_BLOCKS * BLOCK_SAMPLES &&
	    (_video.behind || (picture && room < MORE_BLOCKS_PICTURE * BLOCK_SAMPLES));
	const bool more = _video.state == CODEC_VIDEO_PLAY_STARTING || _video.qoa.workers != CPU_JOB_MASTER ||
	    (room >= MORE_BLOCKS * BLOCK_SAMPLES && !wait);
	// The calls a second: a field's.
	const uint32_t updates = (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) ? 50 : 60;

	__qoa_feed_decode(&_video.qoa, __qoa_feed_slices(_video.file.info.sound_rate, updates, more));
}

// The sectors this update takes: more while the ring is under half full, but not while the picture is behind and has its
// chunk there.
static uint32_t
_takes(void)
{
	const uint32_t voice = _needed(&_video.voice);
	const uint32_t picture = _needed(&_video.picture);
	const uint32_t oldest = (voice < picture) ? voice : picture;

	if (_video.behind && _have(_video.picture.chunk, _video.file.info.sectors_max * SECTOR_SIZE)) {
		return UPDATE_SECTORS;
	}
	if (oldest != UINT32_MAX && (int32_t)(_video.put - oldest) < (int32_t)(_video.ring_size / 2)) {
		return REFILL_SECTORS;
	}
	return UPDATE_SECTORS;
}

// What another read's turn does: the drive's commands, the sound, and the pictures decoded in time with it but not
// shown. With the pictures still, the ring stayed full of theirs, and a read longer than the ring ran the sound out
// with 168 sectors in the CD block (#1022).
static void
_work(void)
{
	const uint32_t now = _clock(_elapsed());

	_least();
	_video.drive.reads.takes = _takes();
	__drive_step(false);
	_sound_decode();
	if (_video.state == CODEC_VIDEO_PLAY_PLAYING) {
		_picture_follow(now);
	}
	__drive_take_allow(true);
	__drive_finish();
}

// ---------- The clock ----------

static void
_clock_reset(void)
{
	cpu_perf_t perf;

	if (!cpu_perf_counting()) {
		cpu_perf_init();
	}
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);

	// The FRT's ticks a second, from the time a million of them take. The divisor is read through the cache, as
	// cpu_perf_start wrote it (cpu/perf.h): a cached read took an old line, and the clock ran four times too fast.
	const volatile cpu_perf_t * const through = (const volatile cpu_perf_t *)((uintptr_t)&perf | CPU_CACHE_THROUGH);
	const uint32_t us = cpu_perf_ticks_us(1000000, through->clock_div, cpu_perf_clock_get());

	_video.hz = (uint32_t)(1000000000000ULL / us);
	_video.ticks = cpu_perf_count_get();
	_video.pos = 0;
	_video.fraction = 0;
	_video.blocks = 0;
	_video.entered = 0;
	_video.position = 0;
	_video.gap_count = 0;
	_video.gap_played = 0;
	_video.silence = 0;
	_video.written = 0;
	_video.running = false;
}

// The FRT's ticks since the last call.
static uint32_t
_elapsed(void)
{
	const uint32_t now = cpu_perf_count_get();
	const uint32_t ticks = now - _video.ticks;

	_video.ticks = now;
	return ticks;
}

// The silent samples among the first pos the slot has played. The feed skips ahead of the slot when it runs dry, and
// further at each call while nothing comes: a silence counts only as far as the slot has played it. Subtracted whole,
// the time stood still short of the last samples written, and the frame there was shown seconds late (video_play.py's
// late disc).
static uint32_t
_silence_played(uint32_t pos)
{
	const uint32_t written = _video.qoa.written;
	const uint32_t silence = ((uint32_t)_video.feed.block * BLOCK_SAMPLES + _video.feed.offset - written) &
	    POSITION_MASK;

	if (silence != _video.silence) {
		// The silence begins where the last write ended; with nothing written since it began, it's the same one.
		const uint32_t end = _video.written + _video.silence;

		if (_video.gap_count == 0 || _video.gaps[_video.gap_count - 1].start +
		    _video.gaps[_video.gap_count - 1].length != end) {
			if (_video.gap_count == GAPS) {
				_video.gap_played += _video.gaps[0].length;
				_video.gap_count--;
				(void)memmove(&_video.gaps[0], &_video.gaps[1], _video.gap_count * sizeof(_video.gaps[0]));
			}
			_video.gaps[_video.gap_count].start = end;
			_video.gaps[_video.gap_count].length = 0;
			_video.gap_count++;
		}
		_video.gaps[_video.gap_count - 1].length += silence - _video.silence;
		_video.silence = silence;
	}
	_video.written = written;

	uint32_t played = _video.gap_played;

	for (uint32_t i = 0; i < _video.gap_count; i++) {
		if (pos > _video.gaps[i].start) {
			played += _min(pos - _video.gaps[i].start, _video.gaps[i].length);
		}
	}
	return played;
}

// Whether a frame's sound comes out by the time pos is until. Its sample is in the feed after the silences that began
// before it; one that isn't written yet has no time, since a silence may still come before it. With the video's time
// alone, which stands still in a silence, the frame after one was shown while the silence lasted, up to 2.8 s before its
// sound (video_play.py's late disc, #1022).
static bool
_sound_by(uint32_t frame, uint32_t until)
{
	uint32_t at = _due(frame);

	if (_video.sound && at <= _video.written) {
		at += _video.gap_played;
		for (uint32_t i = 0; i < _video.gap_count; i++) {
			if (at >= _video.gaps[i].start) {
				at += _video.gaps[i].length;
			}
		}
	} else if (_video.sound && !_all_written()) {
		return false;
	} else {
		// Past the sound's end, or with none, the time goes on.
		at += _video.pos - _video.position;
	}
	return until >= at;
}

// The video's time now, in units of rate: what the slot has played of the sound, or the time since the start.
static uint32_t
_clock(uint32_t ticks)
{
	if (!_video.running) {
		return 0;
	}

	const uint64_t units = (uint64_t)ticks * _video.rate + _video.fraction;

	_video.pos += (uint32_t)(units / _video.hz);
	_video.fraction = (uint32_t)(units % _video.hz);
	if (!_video.sound) {
		_video.position = _video.pos;
		return _video.position;
	}

	// The driver's count says which block the slot is in; the FRT places it in it.
	const uint16_t entered = scsp_sound_feed_entered_get(&_video.feed);

	_video.blocks += (uint16_t)(entered - _video.entered);
	_video.entered = entered;

	const uint32_t low = _video.blocks * BLOCK_SAMPLES;

	if (_video.pos < low) {
		_video.pos = low;
	} else if (_video.pos > low + BLOCK_SAMPLES - 1) {
		_video.pos = low + BLOCK_SAMPLES - 1;
	}

	// What the feed skipped as silence after an underrun isn't the video's time.
	const uint32_t silence = _silence_played(_video.pos);
	uint32_t position = (_video.pos > silence) ? _video.pos - silence : 0;
	const uint32_t written = _video.qoa.written;

	// Past what is written there is nothing to hear, and the video waits; past the sound's end it goes on.
	if (position > written && !_all_written()) {
		position = written;
	}
	if (position > _video.position) {
		_video.position = position;
	}
	return _video.position;
}

// A frame's time.
static uint32_t
_due(uint32_t frame)
{
	const codec_video_info_t * const info = &_video.file.info;

	return (uint32_t)((uint64_t)frame * _video.rate * info->rate_den / info->rate_num);
}

// The microseconds of a field.
static uint32_t
_field_us(void)
{
	return (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) ? FIELD_US_PAL : FIELD_US_NTSC;
}

// The microseconds until the next vertical blank begins, when a swap asked for now is seen.
static uint32_t
_blank_us(void)
{
	const uint32_t lines = (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) ? LINES_PAL : LINES_NTSC;
	uint16_t width, height;

	vdp2_tvmd_display_res_get(&width, &height);

	const uint32_t blank = (height > BITMAP_HEIGHT) ? height / 2 : height;

	vdp2_tvmd_extern_latch();

	uint32_t line = vdp2_tvmd_vcount_get();

	// VCNT jumps past the field's lines in the blank (ST-058-R2 VCNT): as at the blank's start.
	if (line >= lines) {
		line = blank;
	}

	const uint32_t left = (line < blank) ? blank - line : lines - line + blank;

	return left * _field_us() / lines;
}

static uint32_t
_units(uint32_t us)
{
	return (uint32_t)((uint64_t)us * _video.rate / 1000000U);
}

// ---------- The screen ----------

static void
_screen_set(void)
{
	const codec_video_info_t * const info = &_video.file.info;
	const bool rgb = info->format == CODEC_VIDEO_RGB555;
	vdp2_vram_cycp_bank_t reads;

	vdp2_scrn_display_set(vdp2_scrn_display_get() & ~(VDP2_SCRN_DISP_NBG0 | VDP2_SCRN_DISPTP_NBG0));

	_video.bitmaps[0] = VDP2_VRAM_ADDR(0, 0);
	_video.bitmaps[1] = rgb ? VDP2_VRAM_ADDR(2, 0) : VDP2_VRAM_ADDR(1, 0);
	_video.format = (vdp2_scrn_bitmap_format_t) {
		.scroll_screen = VDP2_SCRN_NBG0,
		.ccc = rgb ? VDP2_SCRN_CCC_RGB_32768 : VDP2_SCRN_CCC_PALETTE_256,
		.bitmap_size = VDP2_SCRN_BITMAP_SIZE_512X256,
		.palette_base = VDP2_CRAM_ADDR(_video.config.bank * BANK_COLOURS),
		.bitmap_base = _video.bitmaps[0]
	};

	// The reads of each bank a bitmap is in: 2 a cycle for 256 colours, 4 for 32,768 (ST-058-R2 table 3.3); the rest
	// for the CPU. For 256 colours VRAM-A1 has a bitmap too, with the same pattern as A0: no CPU access there at A0's
	// read timings, which would take A0's read (#136).
	reads.raw = 0;
	reads.t0 = VDP2_VRAM_CYCP_CHPNDR_NBG0;
	reads.t1 = VDP2_VRAM_CYCP_CHPNDR_NBG0;
	reads.t2 = rgb ? VDP2_VRAM_CYCP_CHPNDR_NBG0 : VDP2_VRAM_CYCP_CPU_RW;
	reads.t3 = rgb ? VDP2_VRAM_CYCP_CHPNDR_NBG0 : VDP2_VRAM_CYCP_CPU_RW;
	reads.t4 = reads.t5 = reads.t6 = reads.t7 = VDP2_VRAM_CYCP_CPU_RW;

	// Both bitmaps cleared: colour 0, or black.
	const uint32_t clear = rgb ? RGB_BLACK : 0;
	const uint32_t longs = BITMAP_WIDTH * BITMAP_HEIGHT * CODEC_VIDEO_PIXEL_SIZE(info->format) / sizeof(uint32_t);

	for (uint32_t i = 0; i < 2; i++) {
		volatile uint32_t * const bitmap = (volatile uint32_t *)_video.bitmaps[i];

		for (uint32_t j = 0; j < longs; j++) {
			bitmap[j] = clear;
		}
	}

	uint16_t width, height;

	vdp2_tvmd_display_res_get(&width, &height);
	vdp2_scrn_bitmap_format_set(&_video.format);
	vdp2_scrn_priority_set(VDP2_SCRN_NBG0, _video.config.priority);
	// The video in the middle of the display.
	vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG0, fix16_int32_from(((int32_t)info->width - width) / 2));
	vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG0, fix16_int32_from(((int32_t)info->height - height) / 2));
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &reads);
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A1, &reads);
	if (rgb) {
		vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_B0, &reads);
		vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_B1, &reads);
	}
	vdp2_sync();
}

// The frame decoded last into the bitmap that isn't shown, and its palette kept for the swap.
static void
_copy(void)
{
	const codec_video_info_t * const info = &_video.file.info;
	const uint32_t frame = _video.decoded - 1;
	const uint8_t * const from = _video.frames[frame & 1];
	const uintptr_t to = _video.bitmaps[_video.front ^ 1];
	const uint32_t row = info->width * CODEC_VIDEO_PIXEL_SIZE(info->format);
	const uint32_t stride = BITMAP_WIDTH * CODEC_VIDEO_PIXEL_SIZE(info->format);

	// The swap before was asked for in an earlier update: it has been made, or is about to be.
	if (_video.flip_pending) {
		vdp2_sync_wait();
		_video.flip_pending = false;
	}

	if (info->format == CODEC_VIDEO_PALETTE_256 && _video.back_serial != _video.palette_serial) {
		(void)memcpy(_palettes[_video.front ^ 1], _decoder.palette, sizeof(_palettes[0]));
	}
	_video.back_serial = _video.palette_serial;
	_video.back_frame = frame;
	_video.released = _video.decoded;

	if (((uintptr_t)from & HWRAM_MASK) != HWRAM_BASE) {
		// The other SH-2 may have decoded half of it.
		cpu_cache_purge();
		for (uint32_t y = 0; y < info->height; y++) {
			(void)memcpy((void *)(to + y * stride), &from[y * row], row);
		}
		_video.back = BACK_READY;
		return;
	}

	for (uint32_t y = 0; y < info->height; y++) {
		_table[y] = (scu_dma_xfer_t) { .len = row, .dst = to + y * stride, .src = (uint32_t)&from[y * row] };
	}
	_table[info->height - 1].src |= SCU_DMA_INDIRECT_TABLE_END;

	const scu_dma_level_cfg_t cfg = {
		.space = SCU_DMA_SPACE_BUS_B,
		.mode = SCU_DMA_MODE_INDIRECT,
		.stride = scu_dma_write_stride_get(to),
		.update = SCU_DMA_UPDATE_NONE,
		.xfer.indirect = _table
	};
	scu_dma_handle_t handle;

	scu_dma_config_buffer(&handle, &cfg);
	scu_dma_config_start(COPY_LEVEL, &handle, NULL, NULL);
	_video.back = BACK_COPYING;
}

static bool
_copying(void)
{
	if (_video.back != BACK_COPYING) {
		return false;
	}
	if (scu_dma_level_busy(COPY_LEVEL) != 0) {
		return true;
	}
	_video.back = BACK_READY;
	return false;
}

// The swap: the other bitmap is shown from the next vertical blank, and its palette with it.
static bool
_flip(void)
{
	const uint32_t back = _video.front ^ 1;
	const uint32_t mask = cpu_intc_mask_get();

	// No vertical blank between the palette's copy queued and the swap asked for.
	cpu_intc_mask_set(15);
	if (_video.file.info.format == CODEC_VIDEO_PALETTE_256 && _video.back_serial != _video.front_serial &&
	    !vdp_dma_enqueue((void *)_video.format.palette_base, _palettes[back], sizeof(_palettes[0]))) {
		cpu_intc_mask_set(mask);
		return false;
	}
	_video.format.bitmap_base = _video.bitmaps[back];
	vdp2_scrn_bitmap_base_set(&_video.format);
	if (!_video.shown) {
		vdp2_scrn_display_set(vdp2_scrn_display_get() | VDP2_SCRN_DISP_NBG0);
		_video.shown = true;
	}
	vdp2_sync();
	cpu_intc_mask_set(mask);

	// The palette kept for the bitmap that is now free is the one before the swap's: the next copy takes it again.
	_video.front = back;
	_video.front_serial = _video.back_serial;
	_video.back = BACK_FREE;
	_video.flip_pending = true;
	return true;
}

// ---------- The picture ----------

static void
_half_run(void *arg)
{
	half_job_t * const job = arg;

	job->result = codec_video_half_decode(job->decoder, &job->frame, job->half, job->current, job->previous);
}

static void
_half_done(int32_t result)
{
	if (result == CODEC_VIDEO_ERROR) {
		_video.failed = true;
	}
	_video.halves++;
}

// One half, here or as a job on the other SH-2.
static void
_half_start(uint32_t half, bool job)
{
	const uint32_t n = _video.decoded;
	half_job_t * const args = &_halves[half];

	*args = (half_job_t) {
		.decoder = &_decoder,
		.frame = _video.frame,
		.half = half,
		.current = _video.frames[n & 1],
		.previous = _video.frames[(n + 1) & 1]
	};
	if (job) {
		const cpu_job_t run = {
			.run = _half_run,
			.arg = args,
			.arg_size = sizeof(*args),
			.out = args,
			.out_size = sizeof(*args),
			.where = CPU_JOB_SLAVE
		};

		_video.jobs[half] = cpu_jobs_post(&run);
		if (_video.jobs[half] != CPU_JOB_NONE) {
			return;
		}
	}
	_half_run(args);
	_half_done(args->result);
}

static void
_jobs_collect(bool wait)
{
	for (uint32_t half = 0; half < CODEC_VIDEO_HALVES; half++) {
		if (_video.jobs[half] == CPU_JOB_NONE) {
			continue;
		}
		if (wait) {
			cpu_jobs_job_wait(_video.jobs[half]);
		} else if (!cpu_jobs_done(_video.jobs[half])) {
			continue;
		}
		_video.jobs[half] = CPU_JOB_NONE;
		_half_done(_halves[half].result);
	}
}

// Opens the next frame: all its bytes in the ring, and its codebooks and palette read.
static bool
_frame_open(void)
{
	cursor_t * const picture = &_video.picture;
	const codec_video_info_t * const info = &_video.file.info;

	if (!picture->open && !_chunk_open(picture, true)) {
		return false;
	}
	if (!_have(picture->at, CODEC_VIDEO_FRAME_SIZE)) {
		return false;
	}

	const uint32_t * const header = (const uint32_t *)(const void *)_ring(picture->at, CODEC_VIDEO_FRAME_SIZE);
	const uint32_t bytes = header[FRAME_BYTES_OFFSET / sizeof(uint32_t)];

	if (bytes < CODEC_VIDEO_FRAME_SIZE || bytes > info->frame_bytes_max || bytes > picture->end - picture->at) {
		_video.failed = true;
		return false;
	}
	if (!_have(picture->at, bytes)) {
		return false;
	}

	if (codec_video_frame_begin(&_decoder, _ring(picture->at, bytes), bytes, &_video.frame) != (int32_t)bytes ||
	    (_video.decoded == 0 && (_video.frame.flags & CODEC_VIDEO_FLAG_KEY) == 0)) {
		_video.failed = true;
		return false;
	}
	if ((_video.frame.flags & CODEC_VIDEO_FLAG_PALETTE) != 0) {
		_video.palette_serial++;
	}
	_video.bytes = bytes;
	_video.halves = 0;
	_video.open = true;
	_video.tries = 0;
	return true;
}

// Decodes what may be decoded now. behind: the frame is due before the next call could finish it.
static void
_decode(bool behind)
{
	const codec_video_info_t * const info = &_video.file.info;

	if (_video.decoded == info->frames || _video.released != _video.decoded || _video.back == BACK_COPYING) {
		return;
	}
	if (!_video.open) {
		if (!_frame_open()) {
			return;
		}
		if (_video.config.workers == CPU_JOB_SLAVE) {
			_half_start(0, true);
			_half_start(1, true);
		}
	}

	if (_video.config.workers == CPU_JOB_SLAVE) {
		_jobs_collect(false);
	} else if (_video.config.workers == CPU_JOB_MASTER) {
		// A half a call, or both when behind.
		do {
			_half_start(_video.halves, false);
			__drive_step(false);
		} while (behind && _video.halves < CODEC_VIDEO_HALVES);
	} else {
		_half_start(1, true);
		_half_start(0, false);
		_jobs_collect(true);
	}

	if (_video.halves == CODEC_VIDEO_HALVES) {
		_video.open = false;
		_video.waited = false;
		_video.decoded++;
		_video.stats.frames++;
		_video.picture.at += _video.bytes;
		_video.picture.frames--;
		if (_video.picture.frames == 0) {
			_chunk_close(&_video.picture);
		}
	}
}

// A frame whose time came and that _decode() just found not all read is counted, once.
static void
_wait_count(uint32_t now)
{
	if (_video.state == CODEC_VIDEO_PLAY_PLAYING && !_video.open && !_video.waited &&
	    _video.released == _video.decoded && _video.decoded < _video.file.info.frames &&
	    now >= _due(_video.decoded) && _video.back != BACK_COPYING) {
		_video.stats.waits++;
		_video.waited = true;
	}
}

static void
_picture(uint32_t now)
{
	const codec_video_info_t * const info = &_video.file.info;
	const uint32_t blank = _units(_blank_us());
	const uint32_t field = _units(_field_us());
	bool flipped = false;

	_jobs_collect(false);
	(void)_copying();

	// The swap, for the vertical blank nearest the frame's time.
	if (_video.back == BACK_READY && _video.state == CODEC_VIDEO_PLAY_PLAYING &&
	    _sound_by(_video.back_frame, _video.pos + blank + field / 2) && _flip()) {
		const uint32_t due = _due(_video.back_frame);

		flipped = true;
		_video.stats.frame = _video.back_frame;
		_video.stats.shown++;
		_video.behind = now + blank > due + field / 2;
		if (now + blank > due + field) {
			const uint32_t late = (uint32_t)((uint64_t)(now + blank - due) * 1000000U / _video.rate);

			_video.stats.late++;
			_video.stats.late_max_us = _max(_video.stats.late_max_us, late);
		}
	}

	// A decoded frame is skipped when the next is due already, or else copied when the other bitmap is free.
	if (_video.released != _video.decoded) {
		if (_video.state == CODEC_VIDEO_PLAY_PLAYING && _video.decoded < info->frames &&
		    now + blank >= _due(_video.decoded) + field / 2 && _video.skips < SKIPS_IN_A_ROW) {
			_video.released = _video.decoded;
			_video.skips++;
			_video.stats.skipped++;
		} else if (_video.back == BACK_FREE && !flipped) {
			_video.skips = 0;
			_copy();
		}
	}

	_decode(now + blank + 2 * field >= _due(_video.decoded));
	_wait_count(now);
}

// The pictures while the program is in another read: decoded one ahead of the sound, and let go when the next one's
// time comes, so the ring moves and the picture is in time when the read returns.
static void
_picture_follow(uint32_t now)
{
	_jobs_collect(false);
	(void)_copying();
	if (_video.back == BACK_READY && _video.back_frame + 1 < _video.file.info.frames &&
	    now >= _due(_video.back_frame + 1)) {
		_video.back = BACK_FREE;
		_video.stats.skipped++;
	}
	if (_video.released != _video.decoded && _video.decoded < _video.file.info.frames &&
	    now >= _due(_video.decoded)) {
		_video.released = _video.decoded;
		_video.stats.skipped++;
	}
	_decode(false);
	_wait_count(now);
}

// ---------- The calls ----------

// What plays ends: nothing of it is out, and the sound and the drive are given back.
static void
_end(codec_video_play_state_t state)
{
	__drive_client_hold(&_video.drive);
	_jobs_collect(true);
	__qoa_feed_wait(&_video.qoa);
	scu_dma_level_wait(COPY_LEVEL);
	if (_video.sound) {
		// The driver takes its commands at once: with the queue full, it's a moment until there is room.
		while (scsp_sound_feed_stop(&_video.feed) == SCSP_SOUND_ERROR_QUEUE_FULL) {
			scsp_sound_sync();
		}
	}
	__drive_client_stop(&_video.drive);
	_video.state = state;
}

static void
_sound_lost(void)
{
	codec_video_play_stop();
	_video.feed.address = 0;
}

int32_t
codec_video_play_init(const codec_video_play_config_t *config)
{
	if (config == NULL || config->channels > CHANNELS_MAX || config->slot + config->channels > 32 ||
	    (config->channels != 0 && (config->blocks < SCSP_SOUND_FEED_BLOCKS_MIN ||
	    config->blocks > SCSP_SOUND_FEED_BLOCKS_MAX)) || (config->workers != CPU_JOB_MASTER &&
	    config->workers != CPU_JOB_SLAVE && config->workers != CPU_JOB_CPUS) || config->pan > 31 ||
	    config->priority < 1 || config->priority > 7 || config->bank >= BANKS) {
		return CODEC_VIDEO_PLAY_ERROR_ARGUMENT;
	}

	codec_video_play_stop();
	// As in stream.c: the feed's sound RAM isn't given back but all at once, by scsp_sound_init().
	if (config->channels != 0) {
		if (_video.feed.address != 0) {
			if (config->channels != _video.feed.channels_max || config->blocks != _video.feed.blocks) {
				return CODEC_VIDEO_PLAY_ERROR_SOUND;
			}
		} else if (scsp_sound_feed_alloc(&_video.feed, config->channels, config->blocks) != SCSP_SOUND_OK) {
			_video.feed.address = 0;
			return CODEC_VIDEO_PLAY_ERROR_SOUND;
		}
		__drive_sound_lost_add(_sound_lost);
	}
	_video.config = *config;
	if (config->workers != CPU_JOB_MASTER && !cpu_jobs_started()) {
		cpu_jobs_init();
	}
	return CODEC_VIDEO_PLAY_OK;
}

int32_t
codec_video_play_file_open(const char *path, codec_video_play_file_t *file)
{
	uint32_t head[CODEC_VIDEO_HEADER_SIZE / sizeof(uint32_t)];
	cdfs_path_entry_t entry;
	const int found = cdfs_path_find(path, &entry);

	if (found != 0 || entry.type != CDFS_ENTRY_TYPE_FILE) {
		return (found == -EIO) ? CODEC_VIDEO_PLAY_ERROR_READ : CODEC_VIDEO_PLAY_ERROR_NOT_FOUND;
	}
	if (entry.size < sizeof(head)) {
		return CODEC_VIDEO_PLAY_ERROR_FORMAT;
	}
	if (cd_block_sectors_read(entry.starting_fad, head, sizeof(head)) != 0) {
		return CODEC_VIDEO_PLAY_ERROR_READ;
	}

	codec_video_info_t * const info = &file->info;

	if (codec_video_info_get(head, sizeof(head), info) != 0 || info->width > CODEC_VIDEO_PLAY_WIDTH_MAX ||
	    info->height > CODEC_VIDEO_PLAY_HEIGHT_MAX || info->frames == 0 || info->first_sectors == 0 ||
	    info->first_sectors > info->sectors_max || info->sectors_max > CHUNK_SECTORS_MAX ||
	    info->frame_bytes_max < CODEC_VIDEO_FRAME_SIZE ||
	    info->frame_bytes_max > info->sectors_max * SECTOR_SIZE ||
	    (info->sound_channels != 0 && (info->sound_rate < RATE_MIN || info->sound_rate > SCSP_RATE ||
	    info->sound_samples == 0 || info->sound_samples > POSITION_MASK)) ||
	    entry.size < (1U + info->first_sectors) * SECTOR_SIZE) {
		return CODEC_VIDEO_PLAY_ERROR_FORMAT;
	}
	file->fad = entry.starting_fad;
	file->sectors = (entry.size + SECTOR_SIZE - 1) / SECTOR_SIZE;
	return CODEC_VIDEO_PLAY_OK;
}

static uint32_t
_tail_size(const codec_video_info_t *info)
{
	return ALIGN_16(_max(info->frame_bytes_max, CODEC_QOA_FRAME_SIZE(CHANNELS_MAX)));
}

static uint32_t
_frames_size(const codec_video_info_t *info)
{
	return 2 * ALIGN_16(CODEC_VIDEO_BUFFER_SIZE(info->width, info->height, info->format));
}

// The work RAM with a ring of so many sectors, and room to put what is given on a boundary of 16.
static uint32_t
_memory_size(const codec_video_info_t *info, uint32_t sectors)
{
	return 16 + _frames_size(info) + sectors * SECTOR_SIZE + _tail_size(info);
}

uint32_t
codec_video_play_memory_get(const codec_video_info_t *info)
{
	return _memory_size(info, RING_CHUNKS * info->sectors_max + RING_SPARE);
}

int32_t
codec_video_play_start(const codec_video_play_file_t *file, void *memory, uint32_t size)
{
	if (file == NULL || memory == NULL || file->info.frames == 0 ||
	    file->info.sound_channels > _video.config.channels || vdp2_cram_mode_get() == VDP2_CRAM_MODE_2 ||
	    (vdp2_cram_mode_get() == VDP2_CRAM_MODE_0 && _video.config.bank >= BANKS / 2)) {
		return CODEC_VIDEO_PLAY_ERROR_ARGUMENT;
	}

	const codec_video_info_t * const info = &file->info;

	if (size < _memory_size(info, info->sectors_max + RING_SPARE)) {
		return CODEC_VIDEO_PLAY_ERROR_MEMORY;
	}
	if (info->sound_channels != 0 && _video.feed.address == 0) {
		return CODEC_VIDEO_PLAY_ERROR_SOUND;
	}
	if (cd_read_busy() || __drive_busy(&_player)) {
		return CODEC_VIDEO_PLAY_ERROR_BUSY;
	}

	codec_video_play_stop();

	_video.file = *file;
	_video.sound = info->sound_channels != 0;
	if (_video.sound) {
		_video.play = (scsp_sound_play_t) { .level = _video.config.level, .pan = _video.config.pan };
		__qoa_feed_pitch(info->sound_rate, &_video.play);
		for (uint32_t i = 0; scsp_sound_feed_open(&_video.feed, _video.config.slot, (uint8_t)info->sound_channels) !=
		    SCSP_SOUND_OK; i++) {
			if (i != 0) {
				return CODEC_VIDEO_PLAY_ERROR_SOUND;
			}
			scsp_sound_sync();
		}
	}
	_video.rate = _video.sound ? info->sound_rate : SILENT_RATE;

	const uintptr_t base = ALIGN_16((uintptr_t)memory);
	const uint32_t room = size - (uint32_t)(base - (uintptr_t)memory);

	_video.frame_size = _frames_size(info) / 2;
	_video.frames[0] = (uint8_t *)base;
	_video.frames[1] = (uint8_t *)base + _video.frame_size;
	_video.ring = (uint8_t *)base + 2 * _video.frame_size;
	_video.ring_size = (room - 2 * _video.frame_size - _tail_size(info)) & ~(uint32_t)(SECTOR_SIZE - 1);
	// The mean of the frames a chunk, which are the same in all but the last (satvideo).
	_video.chunk_ms = (uint32_t)((uint64_t)info->frames * SECOND_MS * info->rate_den /
	    ((uint64_t)info->rate_num * _max(info->chunks, 1)));

	_video.put = 0;
	_video.picture = (cursor_t) { 0 };
	_video.voice = (cursor_t) { .ended = !_video.sound };
	_video.tries = 0;
	_video.failed = false;
	_video.decoded = 0;
	_video.released = 0;
	_video.open = false;
	_video.waited = false;
	_video.halves = 0;
	for (uint32_t half = 0; half < CODEC_VIDEO_HALVES; half++) {
		_video.jobs[half] = CPU_JOB_NONE;
	}
	_video.front = 0;
	_video.back = BACK_FREE;
	_video.flip_pending = false;
	_video.shown = false;
	_video.skips = 0;
	_video.palette_serial = 0;
	_video.back_serial = 0;
	_video.front_serial = 0;
	_video.stall = 0;
	_video.progress = 0;
	(void)memset(&_video.stats, 0, sizeof(_video.stats));
	_video.stats.sectors_ahead_min = UINT32_MAX;
	_video.stats.samples_ahead_min = UINT32_MAX;

	_video.qoa = (qoa_feed_t) {
		.feed = &_video.feed,
		.piece = (qoa_feed_piece_t *)(void *)_piece,
		.slices_max = QOA_FEED_PIECE_SLICES,
		.workers = (_video.config.workers == CPU_JOB_SLAVE) ? CPU_JOB_SLAVE : CPU_JOB_MASTER,
		.source = &_source
	};
	__qoa_feed_reset(&_video.qoa);
	codec_video_decoder_init(&_decoder, info);
	_screen_set();
	_clock_reset();

	(void)__drive_client_set(&_player, 0, &_video.drive);
	_video.drive.partition = CODEC_STREAM_PARTITION;
	_video.drive.ahead_max = CODEC_VIDEO_PLAY_SECTORS_AHEAD;
	_video.drive.low = SECTORS_LOW;
	_video.drive.fad = file->fad;
	_video.drive.file_sectors = file->sectors;
	_video.drive.weight = 1;
	_video.drive.next = _client_next;
	_video.drive.room = _client_room;
	_video.drive.taken = _client_taken;
	_video.drive.underruns = _client_underruns;
	// The CD block's sectors and the ring's, whose data the picture keeps until it is shown: what the feed is ahead is
	// in it. Less what _client_ahead() doesn't count: two chunks, and the reserve.
	const uint32_t most = _sectors_ms(CODEC_VIDEO_PLAY_SECTORS_AHEAD + _video.ring_size / SECTOR_SIZE);
	const uint32_t cut = 2 * _video.chunk_ms + DRIVE_RESERVE_MS;

	_video.drive.ahead = _client_ahead;
	_video.drive.ahead_full = (most > cut) ? most - cut : 0;
	_video.state = CODEC_VIDEO_PLAY_STARTING;
	// The file's first chunk, after the header's sector.
	__drive_client_start(&_video.drive, 1);
	return CODEC_VIDEO_PLAY_OK;
}

// The first frame on the screen, and the sound and the clock with it.
static void
_begin(void)
{
	if (_video.back != BACK_READY) {
		return;
	}
	// The drive's first range whole in the CD block (168 sectors, or the file): the read ahead that rides out a stall
	// is there from the first frame, and not only once the drive has gained it on a playing video.
	if (!_video.drive.reads.filled) {
		return;
	}
	if (_video.sound) {
		const uint32_t half = _video.config.blocks / 2;
		const uint32_t blocks = (half > START_BLOCKS_MIN) ? half : START_BLOCKS_MIN;

		// With a small ring the sound may not get that far: what there is room for is enough.
		if (!_all_written() && scsp_sound_feed_ahead_get(&_video.feed) < blocks * BLOCK_SAMPLES &&
		    _client_room(&_video.drive) != NULL) {
			return;
		}
	}
	if (!_flip()) {
		return;
	}
	// The sound begins at the vertical blank that shows the frame.
	vdp2_sync_wait();
	_video.flip_pending = false;
	// A ring not yet clear, or the driver's queue full, is tried again.
	if (_video.sound) {
		while (scsp_sound_feed_start(&_video.feed, &_video.play) != SCSP_SOUND_OK) {
			scsp_sound_sync();
		}
		scsp_sound_sync();
	}
	(void)_elapsed();
	_video.running = true;
	_video.state = CODEC_VIDEO_PLAY_PLAYING;
	_video.stats.frame = _video.back_frame;
	_video.stats.shown++;
}

// The figures kept while playing, looked at before more is read and written.
static void
_least(void)
{
	// While there is some of the file the drive hasn't read.
	if (_video.state != CODEC_VIDEO_PLAY_PLAYING || _read_to((_video.file.sectors - 1) * SECTOR_SIZE)) {
		return;
	}

	const cursor_t * const front = _video.voice.ended ? &_video.picture : &_video.voice;
	const uint32_t at = front->open ? front->at : front->chunk;
	const uint32_t ring = ((int32_t)(_video.put - at) > 0) ? (_video.put - at) / SECTOR_SIZE : 0;
	const uint32_t ahead = ring + _video.drive.reads.buffered;

	if (ahead < _video.stats.sectors_ahead_min) {
		_video.stats.sectors_ahead_min = ahead;
	}
	if (_video.sound && !_video.voice.ended) {
		const uint32_t samples = scsp_sound_feed_ahead_get(&_video.feed);

		if (samples < _video.stats.samples_ahead_min) {
			_video.stats.samples_ahead_min = samples;
		}
	}
}

void
codec_video_play_update(void)
{
	if (!_active()) {
		return;
	}

	const uint32_t ticks = _elapsed();
	const uint32_t now = _clock(ticks);

	// Nothing read, decoded, shown or given to the sound for long is a video that won't go on, whatever its file says.
	// A call counts for a tenth of a second at most, so a program that stops calling for a while doesn't fail it.
	const uint32_t progress = _video.drive.stats.sectors + _video.decoded + _video.released + _video.qoa.written;

	if (progress != _video.progress) {
		_video.progress = progress;
		_video.stall = 0;
	} else {
		_video.stall += _min(ticks, _video.hz / 10);
		if (_video.stall / _video.hz >= STALL_SECONDS) {
			_video.failed = true;
		}
	}

	_least();
	__drive_client_tick(&_video.drive);
	_video.drive.reads.takes = (_video.state == CODEC_VIDEO_PLAY_STARTING) ? START_SECTORS : _takes();
	__drive_step(false);
	_sound_decode();
	_picture(now);
	// The sound's decoding ends with the takes off (qoa_feed.c), and the picture's takes more than a sector a field:
	// on again before the wait, which then takes up to UPDATE_SECTORS. Left off, a field took one, under 120 KB/s.
	__drive_take_allow(true);
	__drive_finish();

	// The file ended before the video did.
	if (_video.put >= (_video.file.sectors - 1) * SECTOR_SIZE && !_video.open && _video.released == _video.decoded &&
	    _video.decoded < _video.file.info.frames && !_video.picture.open && !_video.picture.ended &&
	    !_have(_video.picture.chunk, CODEC_VIDEO_CHUNK_SIZE)) {
		_video.failed = true;
	}

	if (_video.failed) {
		_end(CODEC_VIDEO_PLAY_FAILED);
		return;
	}
	if (_video.state == CODEC_VIDEO_PLAY_STARTING) {
		_begin();
		return;
	}
	// The end: every frame shown or skipped, its time passed, and all of the sound heard.
	if (_video.released == _video.file.info.frames && _video.back == BACK_FREE &&
	    now >= _due(_video.file.info.frames) &&
	    (!_video.sound || (_all_written() && scsp_sound_feed_played_get(&_video.feed)))) {
		_end(CODEC_VIDEO_PLAY_ENDED);
	}
}

void
codec_video_play_stop(void)
{
	if (_active()) {
		_end(CODEC_VIDEO_PLAY_STOPPED);
	} else if (_video.state == CODEC_VIDEO_PLAY_STOPPED) {
		return;
	}
	_video.state = CODEC_VIDEO_PLAY_STOPPED;
	vdp2_scrn_display_set(vdp2_scrn_display_get() & ~(VDP2_SCRN_DISP_NBG0 | VDP2_SCRN_DISPTP_NBG0));
	vdp2_sync();
	// Off the screen before this returns: the next start clears the bitmaps, and the program may take the VRAM.
	vdp2_sync_wait();
}

codec_video_play_state_t
codec_video_play_state_get(void)
{
	return _video.state;
}

void
codec_video_play_stats_get(codec_video_play_stats_t *stats)
{
	*stats = _video.stats;
	stats->sectors = _video.drive.stats.sectors;
	stats->read_again += _video.drive.stats.read_again;
	stats->underruns = _video.sound ? _video.feed.underruns : 0;
	stats->silent_blocks = _video.sound ? _video.feed.silent_blocks : 0;
}
