/**
 *    Name:         main.c
 *    Description:  Four voices of 11,025 Hz in QOA decoded as they play, each through a feed with short blocks in less
 *                  than 8 KB of sound RAM, started one while the others go on (#1221). Each voice stops being written
 *                  after its last sample and its slot stays on: what follows must be silence. FS_SOLO is the voice
 *                  that is heard, the others playing at no level, so that the recording is that voice's alone.
 *                  sdk/tests/feed_short.py reads the recording and the record in VDP2 VRAM.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <codec/qoa.h>

#include <stdbool.h>
#include <stdint.h>

#include "feed_short_test.h"

#include "snd_v0.h"
#include "snd_v1.h"
#include "snd_v2.h"
#include "snd_v3.h"

#ifndef FS_SOLO
#define FS_SOLO		0
#endif

// 11,025 Hz is 44,100 two octaves down (ST-077-R2 p. 73).
#define VOICE_OCT	(-2)
// TL: 0 the loudest, 255 nothing that can be heard (ST-077-R2 p. 72, Table 4.18).
#define LEVEL_HEARD	0
#define LEVEL_MUTE	255

typedef struct voice {
	const uint8_t *file;
	uint32_t size;
	scsp_sound_feed_t feed;
	codec_qoa_channel_t qoa;
	uint32_t next;		// the offset of the next frame
	uint32_t left;		// samples not decoded yet
	uint32_t written;
	uint32_t linger;
	uint32_t start_frame;
	uint32_t error;
	bool open;
	bool started;
	bool stopped;
} voice_t;

static voice_t _voices[FS_VOICES];
static int16_t _samples[FS_SLICES * CODEC_QOA_SLICE_SAMPLES];

static volatile uint32_t * const _record = (volatile uint32_t *)VDP2_VRAM_ADDR(2, 0);

static void
_voice_open(voice_t *voice, uint32_t slot)
{
	codec_qoa_info_t info;
	const int32_t first = codec_qoa_info_get(voice->file, voice->size, &info);

	if (first == CODEC_QOA_ERROR || scsp_sound_feed_open(&voice->feed, (uint8_t)slot, 1) != SCSP_SOUND_OK) {
		voice->error |= 1;
		return;
	}
	voice->next = (uint32_t)first;
	voice->left = info.samples;
	voice->open = true;
}

// What there is room for, up to a frame's slices.
static void
_voice_fill(voice_t *voice)
{
	uint32_t slices = scsp_sound_feed_room_get(&voice->feed) / CODEC_QOA_SLICE_SAMPLES;
	uint32_t count = 0;

	if (slices > FS_SLICES) {
		slices = FS_SLICES;
	}
	while (slices != 0 && voice->left != 0) {
		uint32_t got = codec_qoa_slices_decode(&voice->qoa, &_samples[count], slices);

		if (got == 0) {
			const int32_t size = codec_qoa_frame_begin(&voice->qoa, voice->file + voice->next,
			    voice->size - voice->next, 0);

			if (size == CODEC_QOA_ERROR) {
				voice->error |= 2;
				voice->left = 0;
				break;
			}
			voice->next += (uint32_t)size;
			continue;
		}
		count += got;
		voice->left -= got;
		slices -= (got + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES;
	}

	const int16_t * const channels[1] = { _samples };

	if (scsp_sound_feed_write(&voice->feed, channels, count) != count) {
		voice->error |= 4;
	}
	voice->written += count;
}

static void
_voice_update(voice_t *voice, uint32_t slot, uint32_t frame)
{
	if (voice->stopped || frame < FS_FIRST_FRAME + slot * FS_APART) {
		return;
	}
	if (!voice->open) {
		_voice_open(voice, slot);
		return;
	}
	if (voice->left != 0) {
		_voice_fill(voice);
	}
	if (!voice->started) {
		const scsp_sound_play_t play = {
			.oct = VOICE_OCT,
			.fns = 0,
			.level = (slot == FS_SOLO) ? LEVEL_HEARD : LEVEL_MUTE,
			.pan = 0
		};

		// Until the driver has cleared the ring it isn't ready.
		if (scsp_sound_feed_room_get(&voice->feed) < FS_BLOCK &&
		    scsp_sound_feed_start(&voice->feed, &play) == SCSP_SOUND_OK) {
			voice->started = true;
			voice->start_frame = frame;
		}
		return;
	}
	if (voice->left == 0 && scsp_sound_feed_played_get(&voice->feed) && ++voice->linger == FS_LINGER) {
		(void)scsp_sound_feed_stop(&voice->feed);
		voice->stopped = true;
	}
}

int
main(void)
{
	static const uint8_t * const files[FS_VOICES] = { snd_v0, snd_v1, snd_v2, snd_v3 };
	static const uint32_t sizes[FS_VOICES] = { SND_V0_SIZE, SND_V1_SIZE, SND_V2_SIZE, SND_V3_SIZE };
	uint32_t frame = 0;
	bool done = false;

	scsp_sound_init();
	for (uint32_t v = 0; v < FS_VOICES; v++) {
		_voices[v].file = files[v];
		_voices[v].size = sizes[v];
		if (scsp_sound_feed_short_alloc(&_voices[v].feed, 1, FS_BLOCKS, FS_BLOCK) != SCSP_SOUND_OK) {
			_voices[v].error |= 8;
		}
	}

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();

		bool all = true;

		for (uint32_t v = 0; v < FS_VOICES; v++) {
			_voice_update(&_voices[v], v, frame);
			all = all && _voices[v].stopped;
		}
		frame++;

		if (!done && (all || frame == FS_FRAMES_MAX)) {
			done = true;
			for (uint32_t v = 0; v < FS_VOICES; v++) {
				volatile uint32_t * const words = &_record[FS_W_VOICE + v * FS_VOICE_WORDS];

				words[FS_V_UNDERRUNS] = _voices[v].feed.underruns;
				words[FS_V_WRITTEN] = _voices[v].written;
				words[FS_V_START_FRAME] = _voices[v].start_frame;
				words[FS_V_ERROR] = _voices[v].error;
			}
			_record[FS_W_FRAMES] = frame;
			_record[FS_W_PART_BYTES] = SCSP_SOUND_FEED_SHORT_PART_SIZE(FS_BLOCKS, FS_BLOCK);
			_record[FS_W_DONE] = all ? FS_DONE : 0;
			_record[FS_W_MAGIC] = FS_MAGIC;
		}
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 3, 7));
	vdp2_tvmd_display_set();
}
