/**
 *    Name:         main.c
 *    Description:  The video sample (#400): INTRO.SVD, made at build time by satvideo from a fractal and the music
 *                  sample's sound, plays from the disc with codec/video_play.h, as a game's cutscene would. B or START
 *                  stops it; when it ends, the figures of the play stay on the screen, and A plays it again.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <codec/video_play.h>

#include <stdbool.h>
#include <stdint.h>

// The back screen, which shows around and after the video: its colour's word, the last of VDP2 VRAM bank B1.
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)

// The video's priority, under dbgio's text.
#define VIDEO_PRIORITY	5
// The fields between two updates of the figures over the video.
#define SHOW_FIELDS	30

// The work RAM of the player: two frames of 320x224 in 256 colours and a ring of 170 KB/s's chunks
// (codec_video_play_memory_get() says what a video needs).
#define WORK_SIZE	(448 * 1024)

static uint8_t _work_ram[WORK_SIZE] __aligned(16);

static const char * const _state_names[] = {
	[CODEC_VIDEO_PLAY_STOPPED] = "stopped",
	[CODEC_VIDEO_PLAY_STARTING] = "starting",
	[CODEC_VIDEO_PLAY_PLAYING] = "playing",
	[CODEC_VIDEO_PLAY_ENDED] = "ended",
	[CODEC_VIDEO_PLAY_FAILED] = "failed"
};

// The figures of the play, over the video while it plays, or alone once it is over. The least of what was read ahead
// is UINT32_MAX until there is one, which %ld shows as -1.
static void
_show(const codec_video_info_t *info, bool over)
{
	codec_video_play_stats_t stats;

	codec_video_play_stats_get(&stats);
	dbgio_printf("\x1b[2J\x1b[1;1H");
	if (!over) {
		dbgio_printf("\x1b[24;1Hframe %lu late %lu under %lu  B: stop", (unsigned long)stats.frame,
		    (unsigned long)stats.late, (unsigned long)stats.underruns);
		dbgio_flush();
		return;
	}
	dbgio_printf("video from the disc 0.1.0 (#400)\n\n");
	dbgio_printf("%ux%u, %u/%u a second, %lu frames\n\n", info->width, info->height, info->rate_num,
	    info->rate_den, (unsigned long)info->frames);
	dbgio_printf("%s\n\n", _state_names[codec_video_play_state_get()]);
	dbgio_printf("frames shown   %lu\n", (unsigned long)stats.shown);
	dbgio_printf("late           %lu, most %lu us\n", (unsigned long)stats.late, (unsigned long)stats.late_max_us);
	dbgio_printf("not shown      %lu\n", (unsigned long)stats.skipped);
	dbgio_printf("underruns      %lu, %lu blocks\n", (unsigned long)stats.underruns,
	    (unsigned long)stats.silent_blocks);
	dbgio_printf("waits          %lu\n", (unsigned long)stats.waits);
	dbgio_printf("least ahead    %ld sectors\n", (long)stats.sectors_ahead_min);
	dbgio_printf("               %ld samples\n", (long)stats.samples_ahead_min);
	dbgio_printf("sectors read   %lu, again %lu\n\n", (unsigned long)stats.sectors, (unsigned long)stats.read_again);
	dbgio_printf("%s\n\n", (codec_video_play_state_get() == CODEC_VIDEO_PLAY_ENDED) ? "complete!" : "");
	dbgio_printf("A: play again\n");
	dbgio_flush();
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 4));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	codec_video_play_config_t config = CODEC_VIDEO_PLAY_CONFIG_DEFAULT;
	static codec_video_play_file_t file;
	bool playing = false;
	bool failed = false;
	int32_t result;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	input_init();

	config.priority = VIDEO_PRIORITY;
	// The sound driver and the CD block first; then the file, found once.
	scsp_sound_init();
	failed = cd_block_init() != 0 || codec_video_play_init(&config) != CODEC_VIDEO_PLAY_OK ||
	    codec_video_play_file_open("INTRO.SVD", &file) != CODEC_VIDEO_PLAY_OK ||
	    codec_video_play_memory_get(&file.info) > sizeof(_work_ram);
	if (!failed) {
		result = codec_video_play_start(&file, _work_ram, sizeof(_work_ram));
		playing = result == CODEC_VIDEO_PLAY_OK;
		failed = !playing;
	}
	if (failed) {
		dbgio_printf("video (#400): INTRO.SVD can't be played\n");
		dbgio_flush();
	}

	for (uint32_t field = 0;; field++) {
		input_update();

		const input_buttons_t pressed = (input_count() != 0) ? input_get(0)->pressed : 0;

		if (playing && (pressed & (INPUT_B | INPUT_START)) != 0) {
			codec_video_play_stop();
		}
		if (!failed && !playing && (pressed & INPUT_A) != 0) {
			playing = codec_video_play_start(&file, _work_ram, sizeof(_work_ram)) == CODEC_VIDEO_PLAY_OK;
		}

		codec_video_play_update();

		if (playing) {
			const codec_video_play_state_t state = codec_video_play_state_get();

			if (state == CODEC_VIDEO_PLAY_PLAYING && field % SHOW_FIELDS == 0) {
				_show(&file.info, false);
			} else if (state != CODEC_VIDEO_PLAY_STARTING && state != CODEC_VIDEO_PLAY_PLAYING) {
				// Over: its figures alone on the back screen, which takes its last frame away.
				_show(&file.info, true);
				codec_video_play_stop();
				playing = false;
			}
		}

		vdp2_sync();
		vdp2_sync_wait();
	}
}
