/**
 *    Name:         main.c
 *    Description:  The video player test's program (#400): see video_play_test.h. It plays the disc's videos with
 *                  codec/video_play.h as a game would, one update a field, and leaves each play's figures in VDP2
 *                  VRAM. What is on the screen and in the sound is checked from outside, by sdk/tests/video_play.py.
 *                  The discs a console runs (console, trips and film) also show the figures on the screen.
 *    Version:      0.4.1
 *    Created:      22-12-2026
 *    Modified:     25-12-2026 (0.4.1: trips and film show their figures, for a console's run of #1022 and #1024);
 *                  24-12-2026 (0.4.0: a FILM movie with other reads, #1024);
 *                  24-12-2026 (0.3.0: a read longer than what the video has ahead, #1022);
 *                  24-12-2026 (0.2.0: another read, a refused stream and PAL, #984); 22-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>

#include <janus.h>

#include <codec/film.h>
#include <codec/stream.h>
#include <codec/video_play.h>
#include <fs/cd/cdfs.h>
#include <scu/map.h>

#include "video_play_test.h"

#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(AVT_RECORD_BANK, AVT_RECORD_OFFSET))
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)

#define CHECK(x)	_check((x), __LINE__)

static uint8_t _memory[AVT_MEMORY] __aligned(16);
static uint32_t _plays;

static void
_check(bool good, uint32_t line)
{
	if (!good && RECORD[AVT_W_FAILED] == 0) {
		RECORD[AVT_W_FAILED] = line;
	}
}

static void
_field(void)
{
	vdp2_sync();
	vdp2_sync_wait();
}

#if AVT_DISC == AVT_FILM
static codec_film_t _film;
#endif

// What plays, in codec/video_play.h's numbers.
static uint32_t
_state(void)
{
#if AVT_DISC == AVT_FILM
	switch (codec_film_state_get(&_film)) {
	case CODEC_FILM_STOPPED:
		return CODEC_VIDEO_PLAY_STOPPED;
	case CODEC_FILM_STARTING:
	case CODEC_FILM_READING:
		return CODEC_VIDEO_PLAY_STARTING;
	case CODEC_FILM_PLAYING:
		return CODEC_VIDEO_PLAY_PLAYING;
	case CODEC_FILM_ENDED:
		return CODEC_VIDEO_PLAY_ENDED;
	default:
		return CODEC_VIDEO_PLAY_FAILED;
	}
#else
	return codec_video_play_state_get();
#endif
}

static void
_fields(uint32_t fields)
{
	for (uint32_t i = 0; i < fields; i++) {
		codec_video_play_update();
		_field();
	}
}

#if AVT_DISC == AVT_OTHER || AVT_DISC == AVT_TRIPS || AVT_DISC == AVT_FILM
// One of the reads of a file whose first word is first, from its start, into work RAM-L, with the video playing: what
// a game does when it loads the next scene under a cutscene.
static void
_other_read(uint32_t n, const char *path, uint32_t first, uint32_t sectors)
{
	static cdfs_path_entry_t entry;
	volatile uint32_t * const words = &RECORD[AVT_W_OTHER + n * AVT_W_OTHER_WORDS];
	const uint32_t * const data = (const uint32_t *)LWRAM(0);
	const uint32_t size = sectors * CDFS_SECTOR_SIZE;
	cpu_perf_t call;
	uint32_t wrong = 0;

	cpu_perf_clear(&call);
	cpu_perf_start(&call);
	CHECK(cdfs_path_find(path, &entry) == 0 && entry.size >= size);
	words[0] = (uint32_t)cd_block_sectors_read(entry.starting_fad, (void *)LWRAM(0), size);
	cpu_perf_stop(&call);
	for (uint32_t i = 0; i < size / sizeof(uint32_t); i++) {
		wrong += data[i] != i * AVT_OTHER_STEP + first;
	}
	words[1] = wrong;
	words[2] = cpu_perf_us_get(&call);
	words[3] = _state();
}
#endif

#if AVT_DISC == AVT_BUSY || AVT_DISC == AVT_FREE
static codec_stream_file_t _song;

// Asks for the stream, and says what it was told and whether the video goes on.
static void
_stream_ask(void)
{
	const codec_stream_play_t play = { .level = 0, .loop = false };
	const codec_video_play_state_t before = codec_video_play_state_get();

	RECORD[AVT_W_BUSY + AVT_BUSY_STREAM_ANSWER] = (uint32_t)codec_stream_play(&_song, &play);
	RECORD[AVT_W_BUSY + AVT_BUSY_VIDEO_ON] = before == CODEC_VIDEO_PLAY_PLAYING &&
	    codec_video_play_state_get() == CODEC_VIDEO_PLAY_PLAYING;
}

// With the video gone: the stream, and the video while it plays.
static void
_video_ask(void)
{
	static codec_video_play_file_t file;
	const codec_stream_play_t play = { .level = 0, .loop = false };

	CHECK(codec_video_play_file_open("VIDEO.SVD", &file) == CODEC_VIDEO_PLAY_OK);
	RECORD[AVT_W_BUSY + AVT_BUSY_STREAM_ALONE] = (uint32_t)codec_stream_play(&_song, &play);
	for (uint32_t i = 0; i < AVT_BUSY_STREAM; i++) {
		codec_stream_update();
		_field();
	}
	RECORD[AVT_W_BUSY + AVT_BUSY_VIDEO_ANSWER] =
	    (uint32_t)codec_video_play_start(&file, _memory, sizeof(_memory));
	RECORD[AVT_W_BUSY + AVT_BUSY_STREAM_ON] = codec_stream_state_get() == CODEC_STREAM_PLAYING;
	codec_stream_stop();
}
#endif

// A play's figures, to the record.
static void
_play_record(volatile uint32_t *words, uint32_t fields, uint32_t us_sum, uint32_t us_max,
    const codec_video_play_stats_t *stats)
{
	const uint32_t * const from = (const uint32_t *)(const void *)stats;

	words[AVT_P_STATE] = _state();
	words[AVT_P_FIELDS] = fields;
	words[AVT_P_US_SUM] = us_sum;
	words[AVT_P_US_MAX] = us_max;
	for (uint32_t i = 0; i < sizeof(*stats) / sizeof(uint32_t); i++) {
		words[AVT_P_STATS + i] = from[i];
	}
	_plays++;
	RECORD[AVT_W_PLAYS] = _plays;
}

// Plays a file until it ends, fails, or fields updates have gone by; with held, the drive is held for a stretch.
// The play's figures go to the record.
static void
_play(const char *path, uint32_t fields, bool held)
{
	static codec_video_play_file_t file;
	volatile uint32_t * const words = &RECORD[AVT_W_PLAY + _plays * AVT_W_PLAY_WORDS];
	uint32_t n = 0;
	uint32_t us_sum = 0;
	uint32_t us_max = 0;
	cpu_perf_t call;

	CHECK(codec_video_play_file_open(path, &file) == CODEC_VIDEO_PLAY_OK);
	CHECK(codec_video_play_memory_get(&file.info) <= sizeof(_memory));
	// AVT_TRIPS with the ring the player asks for, the others with all there is.
	CHECK(codec_video_play_start(&file, _memory, (AVT_DISC == AVT_TRIPS) ?
	    codec_video_play_memory_get(&file.info) : sizeof(_memory)) == CODEC_VIDEO_PLAY_OK);

	for (; n < fields; n++) {
		cpu_perf_clear(&call);
		cpu_perf_start(&call);
		codec_video_play_update();
		cpu_perf_stop(&call);

		const uint32_t us = cpu_perf_us_get(&call);

		us_sum += us;
		us_max = (us > us_max) ? us : us_max;
		if (held && n >= AVT_LATE_BEFORE && n < AVT_LATE_BEFORE + AVT_LATE_HOLD) {
			// Whatever the drive was just asked to do stops before it reads a sector.
			CHECK(cd_block_cdda_pause() == 0);
		}
		if (codec_video_play_state_get() >= CODEC_VIDEO_PLAY_ENDED) {
			break;
		}
#if AVT_DISC == AVT_OTHER
		if (n == AVT_OTHER_SHORT_AT) {
			_other_read(0, "OTHER.BIN", AVT_OTHER_FIRST, AVT_OTHER_SHORT);
		} else if (n == AVT_OTHER_LONG_AT) {
			_other_read(1, "OTHER.BIN", AVT_OTHER_FIRST, AVT_OTHER_LONG);
		}
#elif AVT_DISC == AVT_TRIPS
		if (n == AVT_TRIPS_AT) {
			_other_read(0, "OTHER.BIN", AVT_OTHER_FIRST, AVT_TRIPS_SECTORS);
		}
#elif AVT_DISC == AVT_BUSY
		if (n == AVT_BUSY_AT) {
			_stream_ask();
		}
#endif
		_field();
	}

	codec_video_play_stats_t stats;

	codec_video_play_stats_get(&stats);
	_play_record(words, n, us_sum, us_max, &stats);
}

#if AVT_DISC == AVT_FILM
static void
_vblank_in(void *work __unused)
{
	codec_film_vblank_in();
}

// Plays FILM.CPK to its end, one update a field, with the other reads. A picture is shown by counting it: where it goes
// on the screen is the program's own business, and what the decoder writes is sgl_cpk.py's.
static void
_film_play(void)
{
	static uint32_t pixels[(AVT_FILM_WIDTH * AVT_FILM_HEIGHT * CODEC_CINEPAK_RGB555) / sizeof(uint32_t)];
	static uint32_t codebooks[CODEC_CINEPAK_MEMORY_SIZE(AVT_FILM_STRIPS, CODEC_CINEPAK_RGB555) / sizeof(uint32_t)];
	static cdfs_path_entry_t entry;
	volatile uint32_t * const words = &RECORD[AVT_W_PLAY];
	uint32_t n = 0;
	uint32_t shown = 0;
	uint32_t late = 0;
	uint32_t late_max = 0;
	uint32_t us_sum = 0;
	uint32_t us_max = 0;
	cpu_perf_t call;

	_Static_assert(AVT_FILM_RING <= AVT_MEMORY, "the movie's ring in the memory there is");
	vdp_sync_vblank_in_set(_vblank_in, NULL);
	CHECK(cdfs_path_find("FILM.CPK", &entry) == 0);
	codec_film_open(&_film, entry.starting_fad, entry.size, _memory, AVT_FILM_RING, codebooks, AVT_FILM_STRIPS);
	CHECK(codec_film_output_set(&_film, pixels, AVT_FILM_WIDTH * CODEC_CINEPAK_RGB555, AVT_FILM_HEIGHT));
	codec_film_start(&_film);

	for (; n < AVT_FIELDS_MAX; n++) {
		cpu_perf_clear(&call);
		cpu_perf_start(&call);
		codec_film_update(&_film);
		cpu_perf_stop(&call);

		const uint32_t us = cpu_perf_us_get(&call);

		us_sum += us;
		us_max = (us > us_max) ? us : us_max;
		if (_state() >= CODEC_VIDEO_PLAY_ENDED) {
			break;
		}
		if (codec_film_picture_due(&_film)) {
			// Its fields and not the call's time, which stops at the picture's end.
			const uint32_t after = (_film.time > _film.ready_end) ? _film.time - _film.ready_end : 0;

			shown++;
			late += after != 0;
			late_max = (after > late_max) ? after : late_max;
			codec_film_picture_done(&_film);
		}
		if (n == AVT_OTHER_SHORT_AT) {
			_other_read(0, "OTHER.BIN", AVT_OTHER_FIRST, AVT_OTHER_SHORT);
		} else if (n == AVT_OTHER_LONG_AT) {
			_other_read(1, "OTHER.BIN", AVT_OTHER_FIRST, AVT_OTHER_LONG);
		} else if (n == AVT_FILM_FAR_AT) {
			_other_read(2, "FAR.BIN", AVT_OTHER_FIRST + 1, AVT_OTHER_LONG);
		}
		_field();
	}

	codec_video_play_stats_t stats = { 0 };

	stats.frames = AVT_FILM_FRAMES;
	stats.shown = shown;
	stats.late = late;
	stats.skipped = AVT_FILM_FRAMES - shown;
	stats.late_max_us = (uint32_t)(((uint64_t)late_max * 1000000) / _film.header->time_scale);
	_play_record(words, n, us_sum, us_max, &stats);
}
#endif

// The discs a console runs too: what they measured stays on the screen.
#define FIGURES		(AVT_DISC == AVT_CONSOLE || AVT_DISC == AVT_TRIPS || AVT_DISC == AVT_FILM)

#if FIGURES
// The figures of the plays and of the reads beside them, from the record, on one screen that a photo can be read from.
static void
_figures_show(void)
{
#if AVT_DISC == AVT_CONSOLE
	static const char * const workers[] = { "1 SH-2", "2 SH-2" };
#elif AVT_DISC == AVT_TRIPS
	static const char * const workers[] = { "20 s, a read of 384 sectors" };
#else
	static const char * const workers[] = { "FILM, reads of 4, 128 and 128" };
#endif

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
#if AVT_DISC == AVT_CONSOLE
	dbgio_printf("\x1b[2J\x1b[1;1Hvideo play (#400) 320x224 15 fps\n20 s, 170 KB/s + 44.1k stereo\n");
#else
	dbgio_printf("\x1b[2J\x1b[3;1Hvideo play, a read beside it\n(#1022, #1024)\n");
#endif
	for (uint32_t p = 0; p < _plays; p++) {
		const volatile uint32_t * const words = &RECORD[AVT_W_PLAY + p * AVT_W_PLAY_WORDS];
		const volatile uint32_t * const stats = &words[AVT_P_STATS];
		const uint32_t fields = (words[AVT_P_FIELDS] != 0) ? words[AVT_P_FIELDS] : 1;

		dbgio_printf("\n%s: %s\n", workers[p],
		    (words[AVT_P_STATE] == CODEC_VIDEO_PLAY_ENDED) ? "ended" : "NOT ENDED");
		// codec_video_play_stats_t's words, in its order.
		dbgio_printf(" shown %lu late %lu skip %lu\n", (unsigned long)stats[2], (unsigned long)stats[3],
		    (unsigned long)stats[4]);
		dbgio_printf(" late max %lu us waits %lu\n", (unsigned long)stats[5], (unsigned long)stats[8]);
		dbgio_printf(" underruns %lu silent %lu\n", (unsigned long)stats[6], (unsigned long)stats[7]);
		dbgio_printf(" least %lu sec %lu smp\n", (unsigned long)stats[9], (unsigned long)stats[10]);
		dbgio_printf(" read %lu again %lu\n", (unsigned long)stats[11], (unsigned long)stats[12]);
		dbgio_printf(" update %lu us, max %lu\n", (unsigned long)(words[AVT_P_US_SUM] / fields),
		    (unsigned long)words[AVT_P_US_MAX]);
	}
#if AVT_DISC != AVT_CONSOLE
	dbgio_printf("\n");
	for (uint32_t n = 0; n < ((AVT_DISC == AVT_TRIPS) ? 1 : 3); n++) {
		const volatile uint32_t * const words = &RECORD[AVT_W_OTHER + n * AVT_W_OTHER_WORDS];

		// The read's answer, its words that aren't the file's and its time.
		dbgio_printf("read %lu: %ld wrong %lu %lu ms\n", (unsigned long)n, (long)(int32_t)words[0],
		    (unsigned long)words[1], (unsigned long)(words[2] / 1000));
	}
#endif
	dbgio_printf("\nfailed %lu   %s\n", (unsigned long)RECORD[AVT_W_FAILED],
	    (RECORD[AVT_W_FAILED] == 0) ? "complete!" : "");
	dbgio_flush();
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
	codec_video_play_config_t config = CODEC_VIDEO_PLAY_CONFIG_DEFAULT;

	vdp2_sync();
	vdp2_sync_wait();
	cpu_perf_init();
	for (uint32_t i = 0; i < AVT_RECORD_WORDS; i++) {
		RECORD[i] = 0;
	}
	RECORD[AVT_W_MAGIC] = AVT_MAGIC;
	RECORD[AVT_W_DISC] = AVT_DISC;
	RECORD[AVT_W_PAL] = vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL;

	scsp_sound_init();
	CHECK(cd_block_init() == 0);
	if (AVT_DISC == AVT_CPUS) {
		config.workers = CPU_JOB_CPUS;
	} else if (AVT_DISC == AVT_SLAVE || AVT_DISC == AVT_TRIPS) {
		config.workers = CPU_JOB_SLAVE;
	}
	CHECK(codec_video_play_init(&config) == CODEC_VIDEO_PLAY_OK);

#if AVT_DISC == AVT_PLAY || AVT_DISC == AVT_CPUS || AVT_DISC == AVT_SLAVE || AVT_DISC == AVT_PAL
	_play("VIDEO.SVD", AVT_FIELDS_MAX, false);
#elif AVT_DISC == AVT_OTHER
	_play("LONG.SVD", AVT_FIELDS_MAX, false);
#elif AVT_DISC == AVT_TRIPS
	_play("TRIPS.SVD", AVT_FIELDS_MAX, false);
#elif AVT_DISC == AVT_FILM
	_film_play();
#elif AVT_DISC == AVT_BUSY || AVT_DISC == AVT_FREE
	const codec_stream_config_t stream = CODEC_STREAM_CONFIG_DEFAULT;

	CHECK(codec_stream_init(&stream) == CODEC_STREAM_OK);
	CHECK(codec_stream_file_open("SONG.QOA", &_song) == CODEC_STREAM_OK);
	_play("VIDEO.SVD", AVT_FIELDS_MAX, false);
#if AVT_DISC == AVT_FREE
	codec_video_play_stop();
	_stream_ask();
	codec_stream_stop();
#endif
	_fields(AVT_AFTER);
	codec_video_play_stop();
	_fields(AVT_AFTER);
	_video_ask();
#elif AVT_DISC == AVT_RGB
	_play("RGB.SVD", AVT_FIELDS_MAX, false);
	// The bitmaps took all of VRAM: the back screen's colour and the record's head again.
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 8));
	for (uint32_t i = 0; i < AVT_W_PLAY; i++) {
		RECORD[i] = 0;
	}
	RECORD[AVT_W_MAGIC] = AVT_MAGIC;
	RECORD[AVT_W_DISC] = AVT_DISC;
	RECORD[AVT_W_PLAYS] = _plays;
#elif AVT_DISC == AVT_STOP
	_play("VIDEO.SVD", AVT_STOP_AFTER, false);
	codec_video_play_stop();
	CHECK(codec_video_play_state_get() == CODEC_VIDEO_PLAY_STOPPED);
	_fields(AVT_STOPPED_FIELDS);
	_play("VIDEO.SVD", AVT_FIELDS_MAX, false);
#elif AVT_DISC == AVT_CONSOLE
	_play("CONSOLE.SVD", AVT_CONSOLE_FIELDS, false);
	codec_video_play_stop();
	config.workers = CPU_JOB_CPUS;
	CHECK(codec_video_play_init(&config) == CODEC_VIDEO_PLAY_OK);
	_play("CONSOLE.SVD", AVT_CONSOLE_FIELDS, false);
#elif AVT_DISC == AVT_LATE
	_play("LONG.SVD", AVT_FIELDS_MAX, true);
#elif AVT_DISC == AVT_BROKEN
	_play("BROKEN.SVD", AVT_FIELDS_MAX, false);
	codec_video_play_stop();
	_play("CUT.SVD", AVT_FIELDS_MAX, false);
	codec_video_play_stop();
	// A video after the damaged ones plays as any other.
	_play("VIDEO.SVD", AVT_FIELDS_MAX, false);
#endif
	_fields(AVT_AFTER);
	codec_video_play_stop();
	_fields(AVT_AFTER);
#if FIGURES
	_figures_show();
#endif
	RECORD[AVT_W_DONE] = AVT_DONE;

	while (true) {
		_field();
	}
}
