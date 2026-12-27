/**
 *    Name:         main.c
 *    Description:  The effects sample (#1096): four sounds kept as QOA in work RAM and one in a RAM cartridge play from a pool
 *                  of sound RAM (codec/qoa_pool.h), over a song that comes from the disc (codec/stream.h). They play by
 *                  themselves until a button is pressed: one alone, four together, one again and one that loops. The
 *                  screen has the pool's figures and the time its update takes each frame.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <codec/qoa_pool.h>
#include <codec/stream.h>
#include <mm/dram_cart_heap.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "coin.h"
#include "engine.h"
#include "hit.h"
#include "shot.h"

#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)
#define BACK_COLOR	RGB1555(1, 0, 0, 8)
#define ERROR_COLOR	RGB1555(1, 31, 0, 0)

// The music: its slots, 6 dB down so the effects fit over it (TL bit 4, ST-077-R2 p. 72), and where it loops to
// (samples/music/music_sample.h).
#define MUSIC_SLOT	30
#define MUSIC_LEVEL	0x10
#define MUSIC_LOOP	96096

// The effects' slots.
#define SLOT_SHOT	0
#define SLOT_COIN	1
#define SLOT_HIT	2
#define SLOT_BLAST	3
#define SLOT_ENGINE	4

// The pool: 3 s of sound at 22,050 Hz, all of these effects. The slave decodes, for the music too.
#define POOL_SAMPLES	(64 * 1024)
#define POOL_SOUNDS	16
#define UPDATE_SLICES	80
CODEC_QOA_POOL_DEFINE(_effects, POOL_SAMPLES, POOL_SOUNDS, UPDATE_SLICES, CPU_JOB_SLAVE);

// What plays by itself, a round of DEMO_FRAMES frames: effects_sample.py looks for the sounds in this order.
#define DEMO_FRAMES	480
#define DEMO_ONE	60
#define DEMO_FOUR	120
#define DEMO_AGAIN	240
#define DEMO_LOOP	300
#define DEMO_LOOP_END	400

#define SHOW_FRAMES	30
#define ENGINE_FNS_STEP	16

static codec_qoa_pool_play_t _shot;
static codec_qoa_pool_play_t _coin;
static codec_qoa_pool_play_t _hit;
static codec_qoa_pool_play_t _blast;
static codec_qoa_pool_play_t _engine;

// The plays that were refused.
static uint32_t _refused;

static codec_qoa_pool_play_t
_effect(uint8_t slot, const void *file, uint32_t size, uint32_t rate)
{
	codec_qoa_pool_play_t effect = { .slot = slot, .file = file, .size = size };

	codec_qoa_pool_pitch_get(rate, &effect.play);
	return effect;
}

static void
_play(const codec_qoa_pool_play_t *effect)
{
	_refused += (codec_qoa_pool_play_together(&_effects, effect, 1) != CODEC_QOA_POOL_OK);
}

static void
_play_four(void)
{
	const codec_qoa_pool_play_t four[4] = { _shot, _coin, _hit, _blast };

	_refused += (codec_qoa_pool_play_together(&_effects, four, 4) != CODEC_QOA_POOL_OK);
}

// Reads a sound of the disc into the cartridge's RAM, or into work RAM without one. NULL if it can't.
static void *
_file_load(const char *path, uint32_t *size)
{
	FILE * const f = fopen(path, "rb");

	if (f == NULL) {
		return NULL;
	}
	(void)fseek(f, 0, SEEK_END);
	*size = (uint32_t)ftell(f);
	(void)fseek(f, 0, SEEK_SET);

	void * const file = dram_cart_heap_present() ? dram_cart_malloc(*size) : malloc(*size);
	const bool read = (file != NULL) && fread(file, 1, *size, f) == *size;

	fclose(f);
	return read ? file : NULL;
}

static bool
_music_start(void)
{
	codec_stream_config_t config = CODEC_STREAM_CONFIG_DEFAULT;
	const codec_stream_play_t play = { .level = MUSIC_LEVEL, .loop = true, .loop_start = MUSIC_LOOP };
	codec_stream_file_t music;

	config.slot = MUSIC_SLOT;
	config.workers = CPU_JOB_SLAVE;
	return codec_stream_init(&config) == CODEC_STREAM_OK &&
	    codec_stream_file_open("MUSIC.QOA", &music) == CODEC_STREAM_OK &&
	    codec_stream_play(&music, &play) == CODEC_STREAM_OK;
}

static bool
_effects_init(void)
{
	codec_qoa_info_t info;
	uint32_t size = 0;
	void * const blast = _file_load("BLAST.QOA", &size);

	if (blast == NULL || codec_qoa_info_get(blast, size, &info) == CODEC_QOA_ERROR ||
	    codec_qoa_pool_init(&_effects) != CODEC_QOA_POOL_OK) {
		return false;
	}
	_shot = _effect(SLOT_SHOT, shot, SHOT_SIZE, SHOT_RATE);
	_coin = _effect(SLOT_COIN, coin, COIN_SIZE, COIN_RATE);
	_hit = _effect(SLOT_HIT, hit, HIT_SIZE, HIT_RATE);
	_blast = _effect(SLOT_BLAST, blast, size, info.rate);
	_engine = _effect(SLOT_ENGINE, engine, ENGINE_SIZE, ENGINE_RATE);
	_engine.play.loop = true;
	return true;
}

static void
_demo(uint32_t frame)
{
	switch (frame % DEMO_FRAMES) {
	case DEMO_ONE:
	case DEMO_AGAIN:
		_play(&_shot);
		break;
	case DEMO_FOUR:
		_play_four();
		break;
	case DEMO_LOOP:
		_play(&_engine);
		break;
	case DEMO_LOOP_END:
		(void)codec_qoa_pool_stop(&_effects, SLOT_ENGINE);
		break;
	default:
		break;
	}
}

static void
_buttons(input_buttons_t pressed, input_buttons_t held)
{
	static uint16_t fns;

	if ((pressed & INPUT_A) != 0) {
		_play(&_shot);
	}
	if ((pressed & INPUT_B) != 0) {
		_play(&_coin);
	}
	if ((pressed & INPUT_C) != 0) {
		_play(&_blast);
	}
	if ((pressed & INPUT_X) != 0) {
		_play_four();
	}
	if ((pressed & INPUT_Y) != 0) {
		if (codec_qoa_pool_playing(&_effects, SLOT_ENGINE)) {
			(void)codec_qoa_pool_stop(&_effects, SLOT_ENGINE);
		} else {
			fns = _engine.play.fns;
			_play(&_engine);
		}
	}
	// The engine speeds up, to almost an octave more, and slows down.
	if ((held & (INPUT_UP | INPUT_DOWN)) != 0) {
		if ((held & INPUT_UP) != 0) {
			fns = (fns + ENGINE_FNS_STEP < 1024) ? fns + ENGINE_FNS_STEP : fns;
		} else {
			fns = (fns >= ENGINE_FNS_STEP) ? fns - ENGINE_FNS_STEP : 0;
		}
		(void)codec_qoa_pool_pitch_set(&_effects, SLOT_ENGINE, _engine.play.oct, fns);
	}
}

static void
_show(uint32_t mean, uint32_t longest, bool demo)
{
	codec_stream_stats_t music;

	codec_stream_stats_get(&music);
	dbgio_printf("\x1b[2J\x1b[1;1Heffects kept as QOA 0.1.0 (#1096)\n\n");
	dbgio_printf("the blast is in %s\n\n", dram_cart_heap_present() ? "the cartridge" : "work RAM");
	dbgio_printf("played      %lu\n", (unsigned long)_effects.stats.plays);
	dbgio_printf(" from the pool, whole %lu\n", (unsigned long)_effects.stats.again);
	dbgio_printf(" refused    %lu\n", (unsigned long)_refused);
	dbgio_printf("decoded     %lu samples\n", (unsigned long)_effects.stats.decoded);
	dbgio_printf("late        %lu\n\n", (unsigned long)_effects.stats.late);
	dbgio_printf("update: %lu us a frame\n", (unsigned long)mean);
	dbgio_printf("        %lu us the longest\n\n", (unsigned long)longest);
	dbgio_printf("music: %lu underruns\n\n", (unsigned long)music.underruns);
	dbgio_printf("A shot  B coin  C blast  X four\n");
	dbgio_printf("Y engine, up and down its pitch\n");
	dbgio_printf("%s\n", demo ? "They play by themselves until then." : "");
	dbgio_flush();
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, BACK_COLOR);
	vdp2_tvmd_display_set();
}

int
main(void)
{
	cpu_perf_t call;
	uint32_t time = 0;
	uint32_t longest = 0;
	bool demo = true;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	input_init();
	cpu_perf_init();
	dram_cart_init();
	scsp_sound_init();

	// The effect's file is read before the music has the drive.
	const bool ready = cd_block_init() == 0 && _effects_init() && _music_start();

	if (!ready) {
		vdp2_scrn_back_color_set(BACK_VRAM, ERROR_COLOR);
	}

	for (uint32_t frame = 0;; frame++) {
		input_update();

		const bool pad = (input_count() != 0);
		const input_buttons_t pressed = pad ? input_get(0)->pressed : 0;

		if (ready) {
			if (demo && pressed != 0) {
				demo = false;
				(void)codec_qoa_pool_stop(&_effects, SLOT_ENGINE);
			}
			if (demo) {
				_demo(frame);
			} else {
				_buttons(pressed, pad ? input_get(0)->held : 0);
			}

			codec_stream_update();

			// Once a frame, the rest is the pool's.
			cpu_perf_clear(&call);
			cpu_perf_start(&call);
			codec_qoa_pool_update(&_effects);
			cpu_perf_stop(&call);

			const uint32_t us = cpu_perf_us_get(&call);

			time += us;
			longest = (us > longest) ? us : longest;
		}
		if ((frame + 1) % SHOW_FRAMES == 0) {
			_show(time / SHOW_FRAMES, longest, demo);
			time = 0;
		}
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}
