/**
 *    Name:         main.c
 *    Description:  The video player test's program (#400): see video_play_test.h. It plays the disc's videos with
 *                  codec/video_play.h as a game would, one update a field, and leaves each play's figures in VDP2
 *                  VRAM. What is on the screen and in the sound is checked from outside, by sdk/tests/video_play.py.
 *                  The console's disc also shows the figures on the screen.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>

#include <janus.h>

#include <codec/video_play.h>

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

static void
_fields(uint32_t fields)
{
	for (uint32_t i = 0; i < fields; i++) {
		codec_video_play_update();
		_field();
	}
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
	CHECK(codec_video_play_start(&file, _memory, sizeof(_memory)) == CODEC_VIDEO_PLAY_OK);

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
		_field();
	}

	codec_video_play_stats_t stats;

	codec_video_play_stats_get(&stats);
	words[AVT_P_STATE] = codec_video_play_state_get();
	words[AVT_P_FIELDS] = n;
	words[AVT_P_US_SUM] = us_sum;
	words[AVT_P_US_MAX] = us_max;

	const uint32_t * const from = (const uint32_t *)(const void *)&stats;

	for (uint32_t i = 0; i < sizeof(stats) / sizeof(uint32_t); i++) {
		words[AVT_P_STATS + i] = from[i];
	}
	_plays++;
	RECORD[AVT_W_PLAYS] = _plays;
}

#if AVT_DISC == AVT_CONSOLE
// The figures of both plays, from the record, on one screen that a photo can be read from.
static void
_figures_show(void)
{
	static const char * const workers[] = { "1 SH-2", "2 SH-2" };

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1Hvideo play (#400) 320x224 15 fps\n20 s, 170 KB/s + 44.1k stereo\n");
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

	scsp_sound_init();
	CHECK(cd_block_init() == 0);
	if (AVT_DISC == AVT_CPUS) {
		config.workers = CPU_JOB_CPUS;
	} else if (AVT_DISC == AVT_SLAVE) {
		config.workers = CPU_JOB_SLAVE;
	}
	CHECK(codec_video_play_init(&config) == CODEC_VIDEO_PLAY_OK);

#if AVT_DISC == AVT_PLAY || AVT_DISC == AVT_CPUS || AVT_DISC == AVT_SLAVE
	_play("VIDEO.SVD", AVT_FIELDS_MAX, false);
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
#if AVT_DISC == AVT_CONSOLE
	_figures_show();
#endif
	RECORD[AVT_W_DONE] = AVT_DONE;

	while (true) {
		_field();
	}
}
