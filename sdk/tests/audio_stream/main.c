/**
 *    Name:         main.c
 *    Description:  The streamed sound test's discs (#17): each plays a QOA file from the disc through codec/stream.h and
 *                  does what AST_DISC says (audio_stream_test.h). As each block of the feed is written, its samples
 *                  are read back from sound RAM: the first ones are kept whole in VDP1 VRAM, and all of them hashed.
 *                  sdk/tests/audio_stream.py checks those, the record and the sound; a console has the screen.
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     29-12-2026 (0.2.0: the drive shared with background reads, --shared and the disc alone, #1224);
 *                  28-12-2026 (0.1.14: the most an update did, and the discs with less work an update, #1122);
 *                  27-12-2026 (0.1.13: the disc start's blocks read back, and its plays by the DMA, #1078);
 *                  26-12-2026 (0.1.12: the samples by the SCU's DMA, and how many, #1070);
 *                  25-12-2026 (0.1.11: the disc start, #1046);
 *                  24-12-2026 (0.1.10: each sound's buffers sized, #1026; the disc change, #1029);
 *                  23-12-2026 (0.1.9: the version of the library that asks a WAIT again, #997);
 *                  23-12-2026 (0.1.8: where in the other reads a sound runs out, #487);
 *                  22-12-2026 (0.1.7: two sounds at once and a CD command from a handler, #487, #951);
 *                  16-12-2026 (0.1.6: the flags found before each sector's transfer, #821);
 *                  15-12-2026 (0.1.5: where the first bad header was; 0.1.4: the transfers answered WAIT;
 *                  0.1.3: the last failed transfer; 0.1.2: read_again by its reason, #821);
 *                  05-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <codec/stream.h>
#include <fs/cd/cdfs.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "audio_stream_test.h"

// The play's TL: 0, the loudest, unless audio_stream.py's --control level sets it (#17).
#ifndef AST_LEVEL
#define AST_LEVEL 0
#endif

// sdk/tests/audio_stream.py's --control onevoice: sound 1 is never played.
#ifndef AST_VOICE_LEFT_OUT
#define AST_VOICE_LEFT_OUT 0
#endif

// sdk/tests/audio_stream.py's --control change: each change is a play, which stops the sound first (#1029).
#ifndef AST_CHANGE_PLAYED
#define AST_CHANGE_PLAYED 0
#endif

// sdk/tests/audio_stream.py's --control start: every play is from the file's first sample (#1046).
#ifndef AST_START_LEFT_OUT
#define AST_START_LEFT_OUT 0
#endif

// audio_stream.py's --dma: the SCU's DMA writes the samples to sound RAM (#1070).
#ifndef AST_DMA
#define AST_DMA 0
#endif

// audio_stream.py's --paced: an update takes one sector and a job decodes one update's share (#1122).
#ifndef AST_PACED
#define AST_PACED 0
#endif

#define AST_TWO_SOUNDS	(AST_DISC == AST_TWO || AST_DISC == AST_COST_TWO)

// audio_stream.py's --shared: each sound has a buffer of its own, and background reads go on all the time (#1224). The
// disc alone makes those reads with no sound.
#ifndef AST_SHARED
#define AST_SHARED 0
#endif
#define AST_READER	(AST_SHARED || AST_DISC == AST_ALONE)

// audio_stream.py's --sized: each sound's buffers are the smallest for what the disc plays on it (#1026).
#ifndef AST_SIZED
#define AST_SIZED 0
#endif
#if AST_SIZED
CODEC_STREAM_BUFFERS(0, 2, 4, 50);
#if AST_TWO_SOUNDS
CODEC_STREAM_BUFFERS(1, 1, 4, 50);
#endif
#endif

#if AST_READER
#include <cd-block/read.h>
#include <mm/lwram.h>
#endif

#if AST_DISC == AST_READS || AST_DISC == AST_TWO
#include <fs_load.h>
#include <mm/lwram.h>
#endif

#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(0, AST_RECORD_OFFSET))
// The back screen's colour word, the last word of bank B1 (tests/jobs's BACK_VRAM).
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)
// VDP1 VRAM, cache-through (SCU User's Manual, Figure 1.5); nothing draws in these discs.
#define COPY		((volatile uint32_t *)0x25C00000UL)
#define COPY_WORDS	(AST_COPY_SIZE / 4)
// Sound RAM, cache-through (the same figure).
#define SOUND_RAM(x)	(0x25A00000UL + (x))

#define SLOT		4
#define BLOCK_WORDS	(SCSP_SOUND_RING_BLOCK / 2)
#define SECTOR_WORDS	(CDFS_SECTOR_SIZE / 4)
// Two counts of the FRT in a row are this many ticks apart at most, 38 us, and less than the 256 of a torn one.
#define TICKS_NEAR	128
// The frames between two updates of the screen.
#define SHOW_FRAMES	30
// The updates after which a sound that plays has its feed full (#1122): a second.
#define FILL_UPDATES	60

_Static_assert(AST_STATS_WORDS * sizeof(uint32_t) == sizeof(codec_stream_stats_t), "the record has every figure");
_Static_assert(AST_RECORD_OFFSET + AST_RECORD_WORDS * sizeof(uint32_t) <= 0x60000, "the record ends in its bank");

// A result that must be OK: the first one that isn't is kept, as its line.
#define CHECK(condition)	_check((condition), __LINE__)

static uint32_t _frames;
static uint32_t _seen;
static uint32_t _seen_place;
static bool _look;
static uint32_t _copied;
static cpu_perf_t _wall __unused;
static uint32_t _calls;
static uint32_t _time;
static uint32_t _longest;
static bool _timing;
static uint8_t _clock_div;
static bool _held;
static volatile bool _in_update __unused;

#if AST_SHARED
static uint8_t _shared[CODEC_STREAM_SHARED_SIZE(AST_SHARED_SECTORS, 2)] __aligned(16);
#if AST_TWO_SOUNDS
static uint8_t _shared_second[CODEC_STREAM_SHARED_SIZE(AST_SHARED_SECTORS, 1)] __aligned(16);
#endif
#endif
#if AST_READER
static cd_read_t _chunk[2];
static uint32_t _chunk_data[2][AST_CHUNK / 4];
static uint32_t _chunk_of[2];
static uint32_t _pool[AST_POOL / 4];
static fad_t _pool_fad;
static uint32_t _chunk_next;
static uint32_t _chunks_held;
#endif

static void
_check(bool good, uint32_t line)
{
	if (!good && RECORD[AST_W_FAILED] == 0) {
		RECORD[AST_W_FAILED] = line;
	}
}

static uint32_t
_hash(uint32_t hash, uint32_t word)
{
	return (hash ^ word) * AST_FNV_PRIME;
}

// The blocks of the play that were finished since the last look, as sound RAM has them.
static void
_blocks_look(void)
{
	const scsp_sound_feed_t * const feed = codec_stream_feed_get();

	// The last write's samples are in sound RAM.
	scsp_sound_feed_dma_wait();
	while (_look && (int16_t)(feed->block - (uint16_t)_seen) > 0) {
		const uint32_t ring = _seen_place * BLOCK_WORDS * sizeof(uint32_t);

		if ((uint16_t)(feed->block - _seen) >= feed->blocks) {
			// The driver may have cleared it.
			RECORD[AST_W_MISSED]++;
		}
		for (uint32_t c = 0; c < feed->channels; c++) {
			const volatile uint32_t *word = (volatile uint32_t *)SOUND_RAM(feed->address +
			    c * SCSP_SOUND_FEED_PART_SIZE((uint32_t)feed->blocks) + SCSP_SOUND_FEED_RING + ring);
			const bool copy = _copied + BLOCK_WORDS <= COPY_WORDS;
			uint32_t hash = AST_FNV_OFFSET;

			for (uint32_t i = 0; i < BLOCK_WORDS; i++) {
				const uint32_t samples = *word++;

				hash = _hash(hash, samples);
				if (copy) {
					COPY[_copied + i] = samples;
				}
			}
			if (copy) {
				_copied += BLOCK_WORDS;
			}
			if (_seen * feed->channels + c < AST_HASHES_MAX) {
				RECORD[AST_W_HASHES + _seen * feed->channels + c] = hash;
			}
		}
		_seen++;
		_seen_place = (_seen_place + 1) % feed->blocks;
		RECORD[AST_W_SEEN] = _seen;
	}
}

// The most an update wrote to the feed and took from the CD block, a second after the sound began: until the feed is
// full it starts, and every update is behind.
static void
_update_most(void)
{
	static uint32_t written;
	static uint32_t sectors;
	static uint32_t playing;
	const scsp_sound_feed_t * const feed = codec_stream_feed_get();
	codec_stream_stats_t stats;

	codec_stream_stats_get(&stats);

	const uint32_t now = (uint32_t)feed->block * SCSP_SOUND_RING_BLOCK + feed->offset;

	if (codec_stream_state_get() != CODEC_STREAM_PLAYING || now < written) {
		playing = 0;
	} else if (++playing > FILL_UPDATES) {
		if (now - written > RECORD[AST_W_MOST_SAMPLES]) {
			RECORD[AST_W_MOST_SAMPLES] = now - written;
		}
		if (stats.sectors - sectors > RECORD[AST_W_MOST_SECTORS]) {
			RECORD[AST_W_MOST_SECTORS] = stats.sectors - sectors;
		}
	}
	written = now;
	sectors = stats.sectors;
}

static void
_record(void)
{
	const scsp_sound_feed_t * const feed = codec_stream_feed_get();
	codec_stream_stats_t stats;
	const uint32_t * const words = (const uint32_t *)&stats;

	codec_stream_stats_get(&stats);
	for (uint32_t i = 0; i < AST_STATS_WORDS; i++) {
		RECORD[AST_W_STATS + i] = words[i];
	}
	RECORD[AST_W_STATE] = codec_stream_state_get();
	RECORD[AST_W_FEED] = feed->address;
	RECORD[AST_W_BLOCK] = feed->block;
	RECORD[AST_W_OFFSET] = feed->offset;
	RECORD[AST_W_DMA] = feed->dma_samples;
	RECORD[AST_W_ENTERED] = *(volatile uint16_t *)SOUND_RAM(feed->address + SCSP_SOUND_FEED_S_ENTERED);
#if AST_TWO_SOUNDS
	codec_stream_sound_stats_get(1, &stats);
	for (uint32_t i = 0; i < AST_STATS_WORDS; i++) {
		RECORD[AST_W_SECOND + i] = words[i];
	}
#endif
}

// The whole screen is cleared first, and not the rest of each line (#383).
static void
_show(void)
{
	dbgio_printf("\x1b[2J\x1b[1;1Hstreamed sound 0.2.0 (#17), disc %d\n", AST_DISC);
#if AST_READER
	// In the blank line's place, so a page of the shared discs has the same rows (#1224).
	dbgio_printf("reads %lu wrong %lu, late %lu of %lu\n", (unsigned long)RECORD[AST_W_CHUNKS],
	    (unsigned long)RECORD[AST_W_CHUNKS_BAD], (unsigned long)RECORD[AST_W_LATE],
	    (unsigned long)RECORD[AST_W_PICTURES]);
#else
	dbgio_printf("\n");
#endif
	dbgio_printf("state %lu  frame %lu  failed %lu\n", (unsigned long)RECORD[AST_W_STATE],
	    (unsigned long)_frames, (unsigned long)RECORD[AST_W_FAILED]);
	dbgio_printf("underruns %lu, silent blocks %lu\n", (unsigned long)RECORD[AST_W_STATS],
	    (unsigned long)RECORD[AST_W_STATS + 1]);
	dbgio_printf("samples ahead %lu, least %ld\n", (unsigned long)RECORD[AST_W_STATS + 2],
	    (long)RECORD[AST_W_STATS + 3]);
	dbgio_printf("sectors ahead %lu, least %ld\n", (unsigned long)RECORD[AST_W_STATS + 4],
	    (long)RECORD[AST_W_STATS + 5]);
	dbgio_printf("sectors %lu, loops %lu\n", (unsigned long)RECORD[AST_W_STATS + 6],
	    (unsigned long)RECORD[AST_W_STATS + 7]);
	dbgio_printf("resumed %lu, read again %lu\n", (unsigned long)RECORD[AST_W_STATS + 8],
	    (unsigned long)RECORD[AST_W_STATS + 9]);
#if AST_DISC == AST_TWO
	// In place of the reads again's reasons, once the disc is done: each step of the other reads.
	if (RECORD[AST_W_DONE] == AST_DONE) {
		static const char * const names[AST_STAGES] = { "alone", "find", "big", "hash", "small", "fopen", "fread",
		    "hash", "load", "after", "empty" };

		dbgio_printf("step       ms under least 0      1\n");
		for (uint32_t s = 0; s < AST_STAGES; s++) {
			const volatile uint32_t * const stage = &RECORD[AST_W_STAGES + s * AST_STAGE_WORDS];

			dbgio_printf("%-6s %6lu %5lu %7lu %6lu\n", names[s], (unsigned long)(stage[0] / 1000),
			    (unsigned long)stage[1], (unsigned long)stage[2], (unsigned long)stage[3]);
		}
		dbgio_printf("snd 1 under %lu+%lu again %lu irq err %lu\n", (unsigned long)RECORD[AST_W_SECOND_UNDERRUNS],
		    (unsigned long)RECORD[AST_W_SECOND], (unsigned long)RECORD[AST_W_SECOND + 9],
		    (unsigned long)RECORD[AST_W_HANDLER_FAILED]);
		for (uint32_t i = 0; i < AST_RESULTS; i++) {
			dbgio_printf("%08lX%s", (unsigned long)RECORD[AST_W_RESULTS + i], (i % 3 == 2) ? "\n" : " ");
		}
		dbgio_printf("complete!");
		dbgio_flush();
		return;
	}
#endif
	dbgio_printf("again: fewer %lu more %lu xfer %lu frame %lu\n", (unsigned long)RECORD[AST_W_STATS + 10],
	    (unsigned long)RECORD[AST_W_STATS + 11], (unsigned long)RECORD[AST_W_STATS + 12],
	    (unsigned long)RECORD[AST_W_STATS + 13]);
	dbgio_printf("count %08lX hdr %08lX %08lX\n", (unsigned long)RECORD[AST_W_STATS + 14],
	    (unsigned long)RECORD[AST_W_STATS + 15], (unsigned long)RECORD[AST_W_STATS + 16]);
	dbgio_printf("xfer %08lX hirq %04lX\n cr %04lX %04lX %04lX %04lX\n", (unsigned long)RECORD[AST_W_STATS + 17],
	    (unsigned long)RECORD[AST_W_STATS + 18], (unsigned long)RECORD[AST_W_STATS + 19],
	    (unsigned long)RECORD[AST_W_STATS + 20], (unsigned long)RECORD[AST_W_STATS + 21],
	    (unsigned long)RECORD[AST_W_STATS + 22]);
	dbgio_printf("waits %lu end %lu, most %lu in a row\n", (unsigned long)RECORD[AST_W_STATS + 23],
	    (unsigned long)RECORD[AST_W_STATS + 25], (unsigned long)RECORD[AST_W_STATS + 24]);
	dbgio_printf("bad at %08lX get %08lX\n slot %08lX before %08lX\n head %08lX %08lX\n",
	    (unsigned long)RECORD[AST_W_STATS + 26], (unsigned long)RECORD[AST_W_STATS + 27],
	    (unsigned long)RECORD[AST_W_STATS + 28], (unsigned long)RECORD[AST_W_STATS + 29],
	    (unsigned long)RECORD[AST_W_STATS + 30], (unsigned long)RECORD[AST_W_STATS + 31]);
#if AST_TWO_SOUNDS
	// For a console, in place of the blocks these discs don't read back: sound 1's underruns, of its plays that ended
	// and of the one that plays, its reads again, and the handler's commands that failed.
	dbgio_printf("snd 1 under %lu+%lu again %lu irq err %lu\n\nresults\n",
	    (unsigned long)RECORD[AST_W_SECOND_UNDERRUNS], (unsigned long)RECORD[AST_W_SECOND],
	    (unsigned long)RECORD[AST_W_SECOND + 9], (unsigned long)RECORD[AST_W_HANDLER_FAILED]);
#else
	dbgio_printf("blocks seen %lu, missed %lu\n\nresults\n", (unsigned long)RECORD[AST_W_SEEN],
	    (unsigned long)RECORD[AST_W_MISSED]);
#endif
	for (uint32_t i = 0; i < AST_RESULTS; i++) {
		dbgio_printf("%lu: %08lX\n", (unsigned long)i, (unsigned long)RECORD[AST_W_RESULTS + i]);
	}
	if (_calls != 0) {
		dbgio_printf("\nupdates %lu, us: %lu\n  each, longest %lu, of %lu ms\n", (unsigned long)_calls,
		    (unsigned long)(_time / _calls), (unsigned long)_longest,
		    (unsigned long)(RECORD[AST_W_WALL] / 1000));
	}
	dbgio_printf("%s", (RECORD[AST_W_DONE] == AST_DONE) ? "complete!" : "");
	dbgio_flush();
}

// The FRT's ticks. Two counts in a row that are near each other, or they are read again.
// On the console FRC's two bytes are always the same count's (SH7604 hardware manual, 11.3, p. 304: reading the upper
// one keeps the lower one in TEMP), but the native reads each as it is then, so a count can be 256 less than it was
// (#395). //? One update came out as -44 ticks, 1,278 s: one of 212 with its end 256 less would. It wasn't traced.
static uint32_t
_ticks(void)
{
	uint32_t ticks;

	do {
		ticks = cpu_perf_count_get();
	} while (cpu_perf_count_get() - ticks >= TICKS_NEAR);
	return ticks;
}

#if AST_READER
// The program's background reads, a frame of them: what ended is compared with the pool and asked again, and a picture
// is due now and then.
static void
_reader(void)
{
	cd_read_stats_t stats;

	if (_pool_fad == 0 || RECORD[AST_W_DONE] == AST_DONE) {
		return;
	}
	for (uint32_t i = 0; i < 2; i++) {
		cd_read_t * const read = &_chunk[i];
		const cd_read_state_t state = read->state;

		if (state == CD_READ_STATE_QUEUED || state == CD_READ_STATE_READING) {
			continue;
		}
		if (state == CD_READ_STATE_DONE) {
			bool right = true;

			for (uint32_t w = 0; w < AST_CHUNK / 4; w++) {
				right = right && _chunk_data[i][w] == _pool[_chunk_of[i] * (AST_CHUNK / 4) + w];
			}
			RECORD[AST_W_CHUNKS]++;
			RECORD[AST_W_CHUNKS_BAD] += right ? 0 : 1;
			_chunks_held += (_chunks_held < AST_CHUNKS_HELD) ? 1 : 0;
		} else if (state == CD_READ_STATE_FAILED) {
			RECORD[AST_W_CHUNKS_BAD]++;
		}
		_chunk_of[i] = _chunk_next;
		_chunk_next = (_chunk_next + 1) % AST_CHUNKS;
		for (uint32_t w = 0; w < AST_CHUNK / 4; w++) {
			_chunk_data[i][w] = 0;
		}
		*read = (cd_read_t) {
			.fad = _pool_fad,
			.offset = _chunk_of[i] * AST_CHUNK,
			.length = AST_CHUNK,
			.buffer = _chunk_data[i]
		};
		CHECK(cd_read_start(read) == CD_READ_OK);
	}
	if (_frames % AST_PICTURE_FRAMES == 0 && RECORD[AST_W_CHUNKS] != 0) {
		RECORD[AST_W_PICTURES]++;
		if (_chunks_held != 0) {
			_chunks_held--;
		} else {
			RECORD[AST_W_LATE]++;
		}
	}
	cd_read_stats_get(&stats);
	RECORD[AST_W_HELD] = (uint32_t)((uint64_t)stats.held * 1000 / cpu_frt_count_1ms_get());
	RECORD[AST_W_BEHIND] = (uint32_t)((uint64_t)stats.behind * 1000 / cpu_frt_count_1ms_get());
}

// The pool is read before anything plays; the background reads begin with the next frame.
static void
_reader_start(void)
{
	cdfs_path_entry_t entry;
	cd_read_config_t config = CD_READ_CONFIG_DEFAULT;
	uint32_t hash = AST_FNV_OFFSET;

	config.sectors_per_update = 8;
	CHECK(cd_read_config_set(&config) == CD_READ_OK);
	CHECK(cdfs_path_find("DATA.BIN", &entry) == 0 && entry.size == AST_DATA_SIZE);
	CHECK(cd_block_sectors_read(entry.starting_fad, _pool, AST_POOL) == 0);
	for (uint32_t w = 0; w < AST_POOL / 4; w++) {
		hash = _hash(hash, _pool[w]);
	}
	RECORD[AST_W_POOL_HASH] = hash;
	_pool_fad = entry.starting_fad;
}
#endif

static void
_update(void)
{
	const uint32_t start = _timing ? _ticks() : 0;

	_in_update = true;
	codec_stream_update();
	_in_update = false;
	if (_timing) {
		const uint32_t us = cpu_perf_ticks_us(_ticks() - start, _clock_div, cpu_perf_clock_get());

		_calls++;
		_time += us;
		_longest = (us > _longest) ? us : _longest;
	}
	if (_held) {
		// Whatever the drive was just asked to do stops before it reads a sector.
		CHECK(cd_block_cdda_pause() == 0);
	}
	_blocks_look();
	_update_most();
}

// A frame of the program's loop: with the sound's update, or without it.
static void
_frame(bool update)
{
#if AST_READER
	cd_read_update();
	_reader();
#endif
	if (update) {
		_update();
		_record();
	}
	if (!_timing && _frames % SHOW_FRAMES == 0) {
		_show();
	}
	_frames++;
#if AST_READER
	cd_read_idle();
#endif
	vdp2_sync();
	vdp2_sync_wait();
}

static void __unused
_run(uint32_t frames)
{
	for (uint32_t i = 0; i < frames; i++) {
		_frame(true);
	}
}

// Runs until the sound is in that state, but not for ever.
static void __unused
_state_wait(codec_stream_state_t state, uint32_t frames)
{
	for (uint32_t i = 0; codec_stream_state_get() != state && i < frames; i++) {
		_frame(true);
	}
	CHECK(codec_stream_state_get() == state);
}

static void __unused
_play(const char *path, bool loop, uint32_t loop_start)
{
	codec_stream_file_t file;
	const codec_stream_play_t play = { .level = AST_LEVEL, .pan = 0, .loop = loop, .loop_start = loop_start };

	CHECK(codec_stream_file_open(path, &file) == CODEC_STREAM_OK);
	CHECK(codec_stream_play(&file, &play) == CODEC_STREAM_OK);
	_seen = 0;
	_seen_place = 0;
}

#if AST_DISC == AST_CHANGE
_Static_assert(AST_CHANGES * AST_CHANGE_WORDS <= AST_RESULTS, "every change has its results");

// Changes to a file and keeps where in the feed the new one begins; then runs until the feed has had time to come to
// its least.
static void
_change(uint32_t change, const codec_stream_file_t *file, bool loop)
{
	volatile uint32_t * const words = &RECORD[AST_W_RESULTS + change * AST_CHANGE_WORDS];
	const codec_stream_play_t play = { .level = AST_LEVEL, .pan = 0, .loop = loop, .loop_start = 0 };
	const scsp_sound_feed_t * const feed = codec_stream_feed_get();
	codec_stream_stats_t stats;

	CHECK(codec_stream_state_get() == CODEC_STREAM_PLAYING);
	if (AST_CHANGE_PLAYED) {
		CHECK(codec_stream_play(file, &play) == CODEC_STREAM_OK);
		_run(AST_CHANGE_SECOND);
		return;
	}
	CHECK(codec_stream_change(file, &play) == CODEC_STREAM_OK);
	CHECK(codec_stream_state_get() == CODEC_STREAM_PLAYING);
	codec_stream_stats_get(&stats);
	words[AST_CHANGE_WRITTEN] = (uint32_t)feed->block * SCSP_SOUND_RING_BLOCK + feed->offset;
	words[AST_CHANGE_AHEAD] = stats.samples_ahead;
	_run(AST_CHANGE_SECOND);
	codec_stream_stats_get(&stats);
	words[AST_CHANGE_LEAST] = stats.samples_ahead_min;
}

static void
_changes(void)
{
	codec_stream_file_t voice;
	codec_stream_file_t first;
	codec_stream_file_t second;
	const codec_stream_play_t play = { .level = AST_LEVEL };

	// Opened before any plays, as a game does: an open waits for the drive, and a change has no time for it.
	CHECK(codec_stream_file_open("VOICE.QOA", &voice) == CODEC_STREAM_OK);
	CHECK(codec_stream_file_open("LONG.QOA", &first) == CODEC_STREAM_OK);
	CHECK(codec_stream_file_open("SECOND.QOA", &second) == CODEC_STREAM_OK);
	_look = true;
	_play("LONG.QOA", true, AST_LOOP_START);
	_state_wait(CODEC_STREAM_PLAYING, 120);
	_run(AST_CHANGE_FIRST);
	// Another rate and other channels are refused, and the sound that plays doesn't notice.
	CHECK(codec_stream_change(&voice, &play) == CODEC_STREAM_ERROR_ARGUMENT);
	_change(0, &second, true);
	_change(1, &first, false);

	// All of it is in the feed once its last sample is: SECOND.QOA goes on from there while the end is heard.
	const uint32_t end = RECORD[AST_W_RESULTS + AST_CHANGE_WORDS + AST_CHANGE_WRITTEN] + AST_LONG_SAMPLES;
	const scsp_sound_feed_t * const feed = codec_stream_feed_get();

	for (uint32_t i = 0; (uint32_t)feed->block * SCSP_SOUND_RING_BLOCK + feed->offset < end && i < 60 * 8; i++) {
		_frame(true);
	}
	_change(2, &second, true);
}
#endif

#if AST_DISC == AST_START
// A play before the last is about to end: its underruns, its samples, and how many of them the DMA wrote.
static void
_play_ending(uint32_t play)
{
	volatile uint32_t * const results = &RECORD[AST_W_RESULTS];
	const scsp_sound_feed_t * const feed = codec_stream_feed_get();
	codec_stream_stats_t stats;

	codec_stream_stats_get(&stats);
	results[AST_START_UNDERRUNS] += stats.underruns;
	results[AST_START_COUNTS + 2 * play] = (uint32_t)feed->block * SCSP_SOUND_RING_BLOCK + feed->offset;
	results[AST_START_COUNTS + 2 * play + 1] = feed->dma_samples;
}

static void
_starts(void)
{
	volatile uint32_t * const results = &RECORD[AST_W_RESULTS];
	const scsp_sound_feed_t * const feed = codec_stream_feed_get();
	codec_stream_file_t first;
	codec_stream_file_t second;
	codec_stream_play_t play = { .level = AST_LEVEL, .loop = true, .loop_start = AST_LOOP_START };

	CHECK(codec_stream_file_open("LONG.QOA", &first) == CODEC_STREAM_OK);
	CHECK(codec_stream_file_open("SECOND.QOA", &second) == CODEC_STREAM_OK);
	// Nothing plays: there is no place, and nothing to pause nor to go on with.
	CHECK(codec_stream_pause(true) == CODEC_STREAM_OK && codec_stream_pause(false) == CODEC_STREAM_OK);
	CHECK(codec_stream_state_get() == CODEC_STREAM_STOPPED);
	CHECK(codec_stream_position_get() == 0 && codec_stream_next_get() == 0);

	play.start = AST_START_LEFT_OUT ? 0 : AST_START_BEFORE;
	CHECK(codec_stream_play(&first, &play) == CODEC_STREAM_OK);
	CHECK(codec_stream_position_get() == play.start && codec_stream_next_get() == play.start);
	_state_wait(CODEC_STREAM_PLAYING, 120);
	_run(AST_START_FRAMES);
	results[AST_START_STOPPED_AT] = codec_stream_position_get();
	_play_ending(0);
	codec_stream_stop();
	_run(AST_GAP_FRAMES);

	play.start = AST_START_LEFT_OUT ? 0 : AST_START_AFTER;
	CHECK(codec_stream_play(&first, &play) == CODEC_STREAM_OK);
	_state_wait(CODEC_STREAM_PLAYING, 120);
	_run(AST_START_PAUSE);
	// Past the end is refused, and what plays doesn't notice.
	play.start = AST_LONG_SAMPLES;
	CHECK(codec_stream_play(&first, &play) == CODEC_STREAM_ERROR_ARGUMENT);
	CHECK(codec_stream_change(&first, &play) == CODEC_STREAM_ERROR_ARGUMENT);
	CHECK(codec_stream_state_get() == CODEC_STREAM_PLAYING);

	results[AST_START_PAUSED_AT] = codec_stream_position_get();
	_play_ending(1);
	CHECK(codec_stream_pause(true) == CODEC_STREAM_OK);
	CHECK(codec_stream_state_get() == CODEC_STREAM_PAUSED);
	results[AST_START_KEPT] = codec_stream_position_get();
	_run(AST_START_PAUSED);
	CHECK(codec_stream_state_get() == CODEC_STREAM_PAUSED);
	CHECK(codec_stream_pause(true) == CODEC_STREAM_OK);
	results[AST_START_KEPT_END] = codec_stream_position_get();
	CHECK(codec_stream_pause(false) == CODEC_STREAM_OK);
	// The last play's blocks are read back from sound RAM as they are written, through the change.
	_seen = 0;
	_seen_place = 0;
	_look = true;
	_state_wait(CODEC_STREAM_PLAYING, 120);
	_run(AST_START_PAUSE);

	results[AST_START_NEXT] = codec_stream_next_get();
	results[AST_START_WRITTEN] = (uint32_t)feed->block * SCSP_SOUND_RING_BLOCK + feed->offset;
	play.start = AST_START_SECOND;
	play.loop_start = 0;
	CHECK(codec_stream_change(&second, &play) == CODEC_STREAM_OK);
	// The first sound's end is what is heard yet.
	CHECK(codec_stream_position_get() == AST_START_SECOND && codec_stream_next_get() == AST_START_SECOND);
	_run(AST_START_PAUSE);
}
#endif

#if AST_TWO_SOUNDS
static codec_stream_file_t _voice;
static uint32_t _line __unused;

// The program's own CD command from an interrupt handler, while the stream may have a command out (#951).
static void __unused
_hblank_in(void)
{
	cd_block_status_t status;

	if (++_line % AST_HANDLER_LINES != 0) {
		return;
	}
	RECORD[AST_W_HANDLER]++;
	if (_in_update) {
		RECORD[AST_W_HANDLER_INSIDE]++;
	}
	if (cd_block_cmd_status_get(&status) != 0) {
		RECORD[AST_W_HANDLER_FAILED]++;
	}
}

static void
_voice_play(bool loop)
{
	const codec_stream_play_t play = { .level = AST_LEVEL, .pan = 0, .loop = loop, .loop_start = 0 };

	if (!AST_VOICE_LEFT_OUT) {
		CHECK(codec_stream_sound_play(1, &_voice, &play) == CODEC_STREAM_OK);
	}
}

// The underruns of a play of sound 1 that is over: the next play's figures begin at 0.
static void __unused
_voice_ended(void)
{
	codec_stream_stats_t stats;

	codec_stream_sound_stats_get(1, &stats);
	RECORD[AST_W_SECOND_UNDERRUNS] += stats.underruns;
}

static void
_voice_init(void)
{
	codec_stream_config_t config = CODEC_STREAM_CONFIG_DEFAULT;

	config.slot = AST_TWO_SLOT;
	config.dma = AST_DMA;
	config.update_sectors = AST_PACED;
	config.one_share = AST_PACED;
	config.channels = 1;
	config.blocks = AST_TWO_BLOCKS;
#if AST_SHARED
	config.shared = _shared_second;
	config.shared_sectors = AST_SHARED_SECTORS;
#endif
	if (AST_SIZED) {
		config.channels = 2;
		CHECK(codec_stream_sound_init(1, &config) == CODEC_STREAM_ERROR_ARGUMENT);
		config.channels = 1;
	}
	CHECK(codec_stream_sound_init(1, &config) == CODEC_STREAM_OK);
	CHECK(codec_stream_file_open("VOICE32.QOA", &_voice) == CODEC_STREAM_OK);
}
#endif

#if AST_DISC == AST_TWO
// A posted transfer (cd_block_transfer_data_post()) refuses the commands that move data until it ends (#951): here of
// an empty partition, which the take then reports.
static void
_refused(void)
{
	static uint8_t sector[CDFS_SECTOR_SIZE];

	CHECK(cd_block_transfer_data_post(0, 0) == 0);
	CHECK(cd_block_transfer_data(0, 0, sector, sizeof(sector)) == CD_BLOCK_ERROR_POSTED);
	CHECK(cd_block_transfer_data_take(sector, sizeof(sector)) != 0);
	CHECK(cd_block_transfer_data(0, 0, sector, sizeof(sector)) != CD_BLOCK_ERROR_POSTED);
}
#endif

#if AST_DISC == AST_READS || AST_DISC == AST_TWO
// What a file's bytes hash to: whole words, the last one with zeros after the file's end.
static uint32_t
_file_hash(uint32_t *words, uint32_t size)
{
	uint32_t hash = AST_FNV_OFFSET;

	for (uint32_t i = size; (i & 3) != 0; i++) {
		((uint8_t *)words)[i] = 0;
	}
	for (uint32_t i = 0; i < (size + 3) / 4; i++) {
		hash = _hash(hash, words[i]);
		// Reading and hashing 1 MB takes longer than the sound can be left alone.
		if (i % SECTOR_WORDS == 0) {
			codec_stream_update();
		}
	}
	return hash;
}

// A step of the other reads is over: its time and what the sounds have come to, and the next one's time begins.
static void
_stage(uint32_t stage)
{
	volatile uint32_t * const words = &RECORD[AST_W_STAGES + stage * AST_STAGE_WORDS];
	codec_stream_stats_t stats;

	cpu_perf_stop(&_wall);
	words[0] = cpu_perf_us_get(&_wall);
	codec_stream_stats_get(&stats);
	words[2] = stats.samples_ahead_min;
#if AST_TWO_SOUNDS
	codec_stream_sound_stats_get(1, &stats);
	words[1] = stats.underruns;
	words[3] = stats.samples_ahead_min;
#endif
	cpu_perf_clear(&_wall);
	cpu_perf_start(&_wall);
}

static void
_reads(void)
{
	uint32_t * const data = lwram_malloc(AST_DATA_SIZE + CDFS_SECTOR_SIZE);
	cdfs_path_entry_t entry;
	size_t size = 0;

	CHECK(data != NULL);
	if (data == NULL) {
		return;
	}
	cpu_perf_clear(&_wall);
	cpu_perf_start(&_wall);
	_run(60);
	_stage(AST_STAGE_START);

	// The whole file in one read: 3.3 s of a 2x drive, as long as the CD block's sectors for the sound last.
	CHECK(cdfs_path_find("DATA.BIN", &entry) == 0 && entry.size == AST_DATA_SIZE);
	_stage(AST_STAGE_FIND);
	CHECK(cd_block_sectors_read(entry.starting_fad, data, entry.size) == 0);
	_stage(AST_STAGE_BIG);
	RECORD[AST_W_RESULTS + AST_READ_SECTORS] = _file_hash(data, AST_DATA_SIZE);
	_run(30);
	_stage(AST_STAGE_BIG_HASH);

	// Single sectors, each far from the one before.
	uint32_t hash = AST_FNV_OFFSET;

	for (uint32_t i = 0; i < AST_SMALL_READS; i++) {
		CHECK(cd_block_sector_read(entry.starting_fad + i * AST_SMALL_STEP, data) == 0);
		for (uint32_t w = 0; w < SECTOR_WORDS; w++) {
			hash = _hash(hash, data[w]);
		}
		_run(2);
	}
	RECORD[AST_W_RESULTS + AST_READ_SMALL] = hash;
	_stage(AST_STAGE_SMALL);

	// The first fopen() calls cd_block_init(), which empties every partition, the sound's too; fread() then reads a
	// sector at a time.
	FILE * const f = fopen("DATA.BIN", "rb");

	CHECK(f != NULL);
	_stage(AST_STAGE_FOPEN);
	if (f != NULL) {
		CHECK(fread(data, 1, AST_DATA_SIZE, f) == AST_DATA_SIZE);
		fclose(f);
		_stage(AST_STAGE_FREAD);
		RECORD[AST_W_RESULTS + AST_READ_FOPEN] = _file_hash(data, AST_DATA_SIZE);
	}
	_run(30);
	_stage(AST_STAGE_FREAD_HASH);

	// A packed file: its read, and the time it takes to unpack.
	CHECK(fs_load("PACK.BIN", data, AST_PACK_SIZE, &size) == FS_LOAD_OK && size == AST_PACK_SIZE);
	_stage(AST_STAGE_LOAD);
	RECORD[AST_W_RESULTS + AST_READ_FS_LOAD] = _file_hash(data, AST_PACK_SIZE);
	_run(60);
	_stage(AST_STAGE_LOAD_AFTER);

	// Every partition emptied again, with the read ahead done. Not while background reads are queued: cd-block/read.h
	// asks the program to leave the CD block alone (#1224).
	codec_stream_stats_t stats;

	if (!AST_SHARED) {
		codec_stream_stats_get(&stats);
		const uint32_t before = stats.read_again;

		CHECK(cd_block_init() == 0);
		_run(30);
		codec_stream_stats_get(&stats);
		RECORD[AST_W_RESULTS + AST_READ_EMPTIED] = stats.read_again - before;
	}
	_run(60);
	_stage(AST_STAGE_EMPTIED);
	lwram_free(data);
}
#endif

#if AST_DISC == AST_LATE
static void
_late(void)
{
	static const struct {
		uint32_t frames;
		bool held;
	} stages[AST_LATE_STAGES] = {
		{ AST_LATE_STALL_SHORT, false },
		{ AST_LATE_STALL_LONG, false },
		{ AST_LATE_HOLD_SHORT, true },
		{ AST_LATE_HOLD_LONG, true }
	};
	codec_stream_stats_t stats;

	_state_wait(CODEC_STREAM_PLAYING, AST_LATE_BEFORE);
	_run(AST_LATE_BEFORE);
	for (uint32_t s = 0; s < AST_LATE_STAGES; s++) {
		_held = stages[s].held;
		for (uint32_t i = 0; i < stages[s].frames; i++) {
			_frame(_held);
		}
		_held = false;
		_run(AST_LATE_AFTER);
		codec_stream_stats_get(&stats);
		RECORD[AST_W_RESULTS + s] = stats.underruns;
	}
}
#endif

#if AST_DISC == AST_COST_MASTER || AST_DISC == AST_COST_SLAVE || AST_DISC == AST_COST_TWO
// The time codec_stream_update() takes over AST_COST_FRAMES frames.
static void
_cost(void)
{
	_timing = true;
	cpu_perf_clear(&_wall);
	cpu_perf_start(&_wall);
	// cpu_perf_start() writes the counter past the cache (cpu/perf.h), so it's read the same way.
	_clock_div = ((volatile cpu_perf_t *)((uintptr_t)&_wall | CPU_CACHE_THROUGH))->clock_div;
	_run(AST_COST_FRAMES);
	cpu_perf_stop(&_wall);
	_timing = false;
	RECORD[AST_W_CALLS] = _calls;
	RECORD[AST_W_TIME] = _time;
	RECORD[AST_W_LONGEST] = _longest;
	RECORD[AST_W_WALL] = cpu_perf_us_get(&_wall);
}
#endif

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 8));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	codec_stream_config_t config = CODEC_STREAM_CONFIG_DEFAULT;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t i = 0; i < AST_RECORD_WORDS; i++) {
		RECORD[i] = 0;
	}
	RECORD[AST_W_MAGIC] = AST_MAGIC;
	RECORD[AST_W_DISC] = AST_DISC;

	cpu_perf_init();
	scsp_sound_init();
	CHECK(cd_block_init() == 0);

	config.slot = SLOT;
	config.dma = AST_DMA;
#if AST_SHARED
	config.shared = _shared;
	config.shared_sectors = AST_SHARED_SECTORS;
#endif
	RECORD[AST_W_SHARED] = AST_READER;
	config.update_sectors = 3;
	CHECK(codec_stream_init(&config) == CODEC_STREAM_ERROR_ARGUMENT);
	config.update_sectors = AST_PACED;
	config.one_share = AST_PACED;
	config.blocks = (AST_DISC == AST_VOICE) ? AST_VOICE_BLOCKS : AST_BLOCKS;
	if (AST_DISC == AST_SLAVE || AST_DISC == AST_COST_SLAVE) {
		config.workers = CPU_JOB_SLAVE;
	}
	// Fewer updates than the buffers have room for are refused; libcodec's own have room for them (#1026).
	config.updates = CODEC_STREAM_UPDATES_MIN;
	CHECK(codec_stream_init(&config) == (AST_SIZED ? CODEC_STREAM_ERROR_ARGUMENT : CODEC_STREAM_OK));
	config.updates = 50;
	CHECK(codec_stream_init(&config) == CODEC_STREAM_OK);
#if AST_READER
	_reader_start();
#endif

#if AST_DISC == AST_ALONE
	_run(AST_LOOP_FRAMES);
#elif AST_DISC == AST_LOOP || AST_DISC == AST_SLAVE
	_look = true;
	_play("LONG.QOA", true, AST_LOOP_START);
	_run(AST_LOOP_FRAMES);
#elif AST_DISC == AST_WRONG_LOOP
	_look = true;
	_play("LONG.QOA", true, AST_LOOP_START + 1);
	_run(AST_LOOP_FRAMES);
#elif AST_DISC == AST_VOICE
	_look = true;
	_play("VOICE.QOA", false, 0);
	_state_wait(CODEC_STREAM_STOPPED, 60 * 5);
	_look = false;
	_run(AST_GAP_FRAMES);
	_play("LONG.QOA", true, 0);
	_run(AST_STOP_FRAMES);
	codec_stream_stop();
	CHECK(codec_stream_state_get() == CODEC_STREAM_STOPPED);
	_run(AST_GAP_FRAMES);
	_play("VOICE.QOA", false, 0);
	_state_wait(CODEC_STREAM_STOPPED, 60 * 5);
#elif AST_DISC == AST_READS
	_play("LONG.QOA", true, AST_LOOP_START);
	_state_wait(CODEC_STREAM_PLAYING, 120);
	_reads();
#elif AST_DISC == AST_TWO
	_refused();
	_voice_init();
	if (!AST_SHARED) {
		scu_ic_ihr_set(SCU_IC_INTERRUPT_HBLANK_IN, _hblank_in);
		scu_ic_mask_chg(~SCU_IC_MASK_HBLANK_IN, SCU_IC_MASK_NONE);
	}
	_play("LONG.QOA", true, AST_LOOP_START);
	_state_wait(CODEC_STREAM_PLAYING, 120);
	_run(AST_TWO_BEFORE);
	// To its end.
	_voice_play(false);
	for (uint32_t i = 0; codec_stream_sound_state_get(1) != CODEC_STREAM_STOPPED && i < 60 * 5; i++) {
		_frame(true);
	}
	_voice_ended();
	_run(AST_GAP_FRAMES);
	// Stopped while it plays.
	_voice_play(false);
	_run(AST_TWO_STOP_FRAMES);
	codec_stream_sound_stop(1);
	_voice_ended();
	_run(AST_GAP_FRAMES);
	// Looping while the other reads take the drive.
	_voice_play(true);
	_reads();
#elif AST_DISC == AST_COST_TWO
	_voice_init();
	_play("LONG.QOA", true, AST_LOOP_START);
	_state_wait(CODEC_STREAM_PLAYING, 120);
	_voice_play(true);
	_run(60);
	_cost();
#elif AST_DISC == AST_LATE
	_play("LONG.QOA", true, AST_LOOP_START);
	_late();
#elif AST_DISC == AST_BROKEN
	_play("BROKEN.QOA", true, 0);
	_state_wait(CODEC_STREAM_FAILED, AST_BROKEN_FRAMES);
#elif AST_DISC == AST_COST_MASTER || AST_DISC == AST_COST_SLAVE
	_play("LONG.QOA", true, AST_LOOP_START);
	_state_wait(CODEC_STREAM_PLAYING, 120);
	_run(60);
	_cost();
#elif AST_DISC == AST_CHANGE
	_changes();
#elif AST_DISC == AST_START
	_starts();
#else
#error "AST_DISC is none of audio_stream_test.h's"
#endif

	RECORD[AST_W_DONE] = AST_DONE;
	_record();

	while (true) {
		_frame(true);
	}
}
