/**
 *    Name:         main.c
 *    Description:  The music sample (#17): music.wav, encoded as QOA by the build and put on the disc, plays from there
 *                  (codec/stream.h) while the program's screen moves. It has an introduction and loops to the sample
 *                  after it. B reads a file meanwhile, as a game that loads does, and A stops the music and starts it
 *                  again. The screen has the stream's figures, and the time its update takes each frame. The disc
 *                  music_voice also plays voice.wav over it, on the stream's second sound, every few seconds and when C
 *                  is pressed (#487).
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     22-12-2026 (0.2.0: a voice over the music, #487);
 *                  16-12-2026 (0.1.6: the flags before each sector's transfer, #821);
 *                  15-12-2026 (0.1.5: where the first bad header was; 0.1.4: the transfers answered WAIT;
 *                  0.1.3: the last failed transfer; 0.1.2: read_again by its reason, #821);
 *                  03-12-2026 (#424 the MAC control)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <codec/stream.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "music_sample.h"

// The back screen, which shows through everything: its one-colour table, the last word of VDP2 VRAM bank B1, where
// the samples keep it. It's what moves: its blue goes up and down, a step a frame, so a frame that takes too long
// shows.
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)
#define BLUE_STEPS	31
#define ERROR_COLOR	RGB1555(1, 31, 0, 0)

// The music's two slots, at full level (TL 0).
#define SLOT		30
#define LEVEL_FULL	0
// The voice's slot (#487), and its feed's blocks, mono: 6 of 4,096 samples are 768 ms at 32 kHz.
#define VOICE_SLOT	28
#define VOICE_BLOCKS	6

// The file B reads: the program itself, some 100 KB.
#define OTHER_FILE	"A.BIN"
#define READ_SIZE	4096

// The frames between two updates of the figures on the screen.
#define SHOW_FRAMES	30

#ifdef MUSIC_CONTROL
// The control: the loop begins in the wrong place, and the sample's check must find it.
#define LOOP_START	MUSIC_WRONG_START
#else
#define LOOP_START	MUSIC_LOOP_START
#endif

#ifdef MUSIC_MAC_CONTROL
// The MAC control (#424): the BIOS's call that sets an SCU vector's handler (scu/ic.h), which this one calls itself.
#define BIOS_SCU_IHR_SET	0x06000300

// What a handler that multiplies leaves in MACL. The SMPC's own stopped multiplying with #919, and the control with it.
static scu_ic_ihr_t _smpc_ihr;
static volatile uint32_t _factor = 3;

static void
_multiplying_handler(void)
{
	_factor = _factor * _factor;
	_smpc_ihr();
}
#endif

static const char * const _state_names[] = {
	[CODEC_STREAM_STOPPED] = "stopped",
	[CODEC_STREAM_STARTING] = "starting",
	[CODEC_STREAM_PLAYING] = "playing",
	[CODEC_STREAM_FAILED] = "failed"
};

static uint8_t _read_buffer[READ_SIZE];

// Reads a file to its end, and gives its bytes. While music plays, the stream does these reads and keeps itself going
// (codec/stream.h), but not between two of them: a program that did more here would also call
// codec_stream_update().
static uint32_t
_file_read(const char *path)
{
	FILE * const f = fopen(path, "rb");
	uint32_t total = 0;

	if (f == NULL) {
		return 0;
	}
	for (size_t got; (got = fread(_read_buffer, 1, READ_SIZE, f)) != 0;) {
		total += got;
	}
	fclose(f);
	return total;
}

#ifdef MUSIC_VOICE
// The voice's figures, and the plays that ended: each play's underruns and reads again are added up.
static uint32_t _voice_plays;
static uint32_t _voice_underruns;
static uint32_t _voice_read_again;
static uint32_t _voice_ahead_min = UINT32_MAX;

static void
_voice_figures_add(void)
{
	codec_stream_stats_t stats;

	codec_stream_sound_stats_get(1, &stats);
	_voice_underruns += stats.underruns;
	_voice_read_again += stats.read_again;
	_voice_ahead_min = (stats.samples_ahead_min < _voice_ahead_min) ? stats.samples_ahead_min : _voice_ahead_min;
}
#endif

static void
_show(uint32_t time, uint32_t longest, uint32_t bytes_read)
{
	codec_stream_stats_t stats;

	codec_stream_stats_get(&stats);
	dbgio_printf("\x1b[2J\x1b[1;1Hmusic from the disc 0.2.0 (#17)\n\n");
	dbgio_printf("%s, %lu loops\n\n", _state_names[codec_stream_state_get()], (unsigned long)stats.loops);
	dbgio_printf("underruns      %lu\n", (unsigned long)stats.underruns);
	// The least is UINT32_MAX until there is one, which %ld shows as -1.
	dbgio_printf("samples ahead  %lu, least %ld\n", (unsigned long)stats.samples_ahead, (long)stats.samples_ahead_min);
	dbgio_printf("sectors ahead  %lu, least %ld\n", (unsigned long)stats.sectors_ahead, (long)stats.sectors_ahead_min);
	dbgio_printf("sectors read   %lu\n", (unsigned long)stats.sectors);
	dbgio_printf("resumed %lu, read again %lu\n", (unsigned long)stats.resumed, (unsigned long)stats.read_again);
	// read_again by its reason, the last count and the first bad header (#821).
	dbgio_printf(" fewer %lu more %lu xfer %lu frame %lu\n", (unsigned long)stats.again_fewer,
	    (unsigned long)stats.again_more, (unsigned long)stats.again_transfer, (unsigned long)stats.again_frame);
	dbgio_printf(" count %08lX\n hdr %08lX %08lX\n", (unsigned long)stats.again_count,
	    (unsigned long)stats.bad_header[0], (unsigned long)stats.bad_header[1]);
#ifndef MUSIC_VOICE
	// The last transfer that failed: its return, HIRQ and CR1-CR4 after it (#821).
	dbgio_printf(" xfer %08lX hirq %04lX\n cr %04lX %04lX %04lX %04lX\n", (unsigned long)stats.xfer_error,
	    (unsigned long)stats.xfer_hirq, (unsigned long)stats.xfer_cr[0], (unsigned long)stats.xfer_cr[1],
	    (unsigned long)stats.xfer_cr[2], (unsigned long)stats.xfer_cr[3]);
	// The transfers the block answered WAIT and were asked again, those after the data, and the most in a row; where
	// the first bad header was, its window slot's transfer and the one before, and the slot's first bytes (#821).
	dbgio_printf(" waits %lu end %lu, most %lu in a row\n", (unsigned long)stats.xfer_waits,
	    (unsigned long)stats.xfer_waits_end, (unsigned long)stats.xfer_waits_most);
	dbgio_printf(" bad at %08lX get %08lX\n slot %08lX before %08lX\n head %08lX %08lX\n",
	    (unsigned long)stats.bad_where, (unsigned long)stats.bad_get, (unsigned long)stats.bad_slot,
	    (unsigned long)stats.bad_slot_before, (unsigned long)stats.bad_slot_head[0],
	    (unsigned long)stats.bad_slot_head[1]);
	// The sectors whose transfer was asked with EHST down, or DRDY up (#821).
	dbgio_printf(" asked with ehst down %lu drdy up %lu\n\n", (unsigned long)stats.xfer_ehst_down,
	    (unsigned long)stats.xfer_drdy_up);
	dbgio_printf("update: %lu us a frame\n", (unsigned long)(time / SHOW_FRAMES));
	dbgio_printf("        %lu us the longest\n\n", (unsigned long)longest);
#else
	// The voice over the music (#487): the music's WAITs as above, and the voice's figures, of the plays that ended.
	dbgio_printf(" waits %lu, most %lu in a row\n\n", (unsigned long)stats.xfer_waits,
	    (unsigned long)stats.xfer_waits_most);
	dbgio_printf("voice %s, played %lu\n", _state_names[codec_stream_sound_state_get(1)],
	    (unsigned long)_voice_plays);
	dbgio_printf(" underruns %lu, read again %lu\n", (unsigned long)_voice_underruns,
	    (unsigned long)_voice_read_again);
	// The voice's file is all read before it starts, so it has no least of sectors.
	dbgio_printf(" least samples ahead %ld\n\n", (long)_voice_ahead_min);
	dbgio_printf("update: %lu us a frame\n", (unsigned long)(time / SHOW_FRAMES));
	dbgio_printf("        %lu us the longest\n\n", (unsigned long)longest);
	dbgio_printf("C: the voice now\n");
#endif
	dbgio_printf("A: stop, or play from the start\n");
	dbgio_printf("B: read %s meanwhile\n   (%lu bytes the last time)\n", OTHER_FILE, (unsigned long)bytes_read);
	dbgio_flush();
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	codec_stream_config_t config = CODEC_STREAM_CONFIG_DEFAULT;
	const codec_stream_play_t play = { .level = LEVEL_FULL, .loop = true, .loop_start = LOOP_START };
	codec_stream_file_t music;
#ifdef MUSIC_VOICE
	const codec_stream_play_t voice_play = { .level = LEVEL_FULL };
	codec_stream_file_t voice;
	bool voice_on = false;
#endif
	cpu_perf_t call;
	uint32_t time = 0;
	uint32_t longest = 0;
	uint32_t bytes_read = 0;
	bool failed = false;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	input_init();
	cpu_perf_init();
#ifdef MUSIC_MAC_CONTROL
	// A handler that multiplies and calls the SMPC's, straight in the BIOS's table, without Janus's entry
	// (scu_ic_entries.sx), as scu_ic_ihr_set set it before #424: the QOA decoder it stops between a MULS.W and its
	// STS MACL takes its product. The sample's check must fail.
	_smpc_ihr = scu_ic_ihr_get(SCU_IC_INTERRUPT_SYSTEM_MANAGER);
	((void (*)(uint32_t, scu_ic_ihr_t))*(volatile uint32_t *)BIOS_SCU_IHR_SET)(SCU_IC_INTERRUPT_SYSTEM_MANAGER,
	    _multiplying_handler);
#endif

	// The sound driver and the CD block first; then the file, found once; and its play.
	config.slot = SLOT;
	scsp_sound_init();
	failed = cd_block_init() != 0 || codec_stream_init(&config) != CODEC_STREAM_OK ||
	    codec_stream_file_open("MUSIC.QOA", &music) != CODEC_STREAM_OK ||
	    codec_stream_play(&music, &play) != CODEC_STREAM_OK;
#ifdef MUSIC_VOICE
	codec_stream_config_t voice_config = CODEC_STREAM_CONFIG_DEFAULT;

	voice_config.slot = VOICE_SLOT;
	voice_config.channels = 1;
	voice_config.blocks = VOICE_BLOCKS;
	failed = failed || codec_stream_sound_init(1, &voice_config) != CODEC_STREAM_OK ||
	    codec_stream_file_open("VOICE.QOA", &voice) != CODEC_STREAM_OK;
#endif

	for (uint32_t frame = 0;; frame++) {
		input_update();

		const input_buttons_t pressed = (input_count() != 0) ? input_get(0)->pressed : 0;

		if (!failed && (pressed & INPUT_A) != 0) {
			if (codec_stream_state_get() == CODEC_STREAM_STOPPED) {
				failed = codec_stream_play(&music, &play) != CODEC_STREAM_OK;
			} else {
				codec_stream_stop();
			}
		}
		if (!failed && (pressed & INPUT_B) != 0) {
			bytes_read = _file_read(OTHER_FILE);
		}

#ifdef MUSIC_VOICE
		// The voice every MUSIC_VOICE_EVERY frames, and on C; over the music, which goes on.
		if (voice_on && codec_stream_sound_state_get(1) == CODEC_STREAM_STOPPED) {
			voice_on = false;
			_voice_figures_add();
		}
		if (!failed && !voice_on &&
		    ((pressed & INPUT_C) != 0 || (frame != 0 && frame % MUSIC_VOICE_EVERY == 0))) {
			voice_on = codec_stream_sound_play(1, &voice, &voice_play) == CODEC_STREAM_OK;
			_voice_plays += voice_on ? 1 : 0;
		}
#endif

		// Once a frame, the rest is the stream's.
		cpu_perf_clear(&call);
		cpu_perf_start(&call);
		codec_stream_update();
		cpu_perf_stop(&call);

		const uint32_t us = cpu_perf_us_get(&call);

		time += us;
		longest = (us > longest) ? us : longest;
		if ((frame + 1) % SHOW_FRAMES == 0) {
			_show(time, longest, bytes_read);
			time = 0;
		}

		const uint32_t step = frame % (2 * BLUE_STEPS);
		const uint32_t blue = (step < BLUE_STEPS) ? step : 2 * BLUE_STEPS - step;

		failed = failed || codec_stream_state_get() == CODEC_STREAM_FAILED;
		vdp2_scrn_back_color_set(BACK_VRAM, failed ? ERROR_COLOR : RGB1555(1, 0, 0, blue));
		vdp2_sync();
		vdp2_sync_wait();
	}
}
