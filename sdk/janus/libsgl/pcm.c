/**
 *    Name:         pcm.c
 *    Description:  SGL's PCM functions (#935): sounds of the program's memory by channel, from spec/sgl/sound.md
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A sound is Janus's scsp_sound_pcm_t (scsp.h), fed in every V-blank from system.c. What is SGL's here is that there
 *    are two of them, the PCM structure's mode, level, pan and pitch, and what each call returns. PCM_Work isn't used: the
 *    sounds' rings are in the sound RAM Janus's driver gives. slPCMOff and slPCMParmChange leave no truth value in R0
 *    with SGL (addresses, 1 and negative numbers), and never 0: true, for the header's bool.
 *
 *    //? Not in spec/: the effect fields, whether SGL's word at 0CH (0070H after a change) is a level, and a level or a
 *    pan besides the ones pcm.txt has: the rules here are the ones that give all of those.
 */

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

#include <scsp.h>

#include "include/sl_def.h"
#include "sgl_internal.h"

/* SGL plays two sounds, from the two halves of PCM_Work. */
#define VOICES			2
/* With no room, or a sound on the channel already. */
#define PCM_NO_ROOM		(-2)

/* The slot's registers, as pcm.txt's words have them: level's upper 3 bits are DISDL, 7 at 127 and 3 at 60, whose steps are
 * 6 dB (ST-077-R2, 4.2), 16 of TL's; the pan's upper 4 are DIPAN's, whose sign is its bit 4 (10 gives 1 and -10 gives
 * 11H); the pitch is the word at 10H, OCT and FNS. */
#define LEVEL_SHIFT		4
#define DISDL_MAX		7
#define DISDL_TL		16
#define TL_SILENT		255
#define PAN_SHIFT		3
#define PAN_NEGATIVE		0x10
#define PITCH_OCT_SHIFT		11
#define PITCH_OCT_MASK		0x0F
#define PITCH_OCT_NEGATIVE	0x08
#define PITCH_FNS_MASK		0x03FF

static struct {
	scsp_sound_pcm_t pcm;
	uint8_t channel;
} _voices[VOICES];

static scsp_sound_play_t
_play_get(const PCM *pcm)
{
	const uint32_t disdl = (pcm->level >> LEVEL_SHIFT) & DISDL_MAX;
	const uint32_t pan = (uint32_t)((pcm->pan < 0) ? -pcm->pan : pcm->pan) >> PAN_SHIFT;
	const int32_t oct = (pcm->pitch >> PITCH_OCT_SHIFT) & PITCH_OCT_MASK;

	return (scsp_sound_play_t) {
		.oct = (int8_t)(oct - (((oct & PITCH_OCT_NEGATIVE) != 0) ? (2 * PITCH_OCT_NEGATIVE) : 0)),
		.fns = pcm->pitch & PITCH_FNS_MASK,
		.level = (uint8_t)((disdl == 0) ? TL_SILENT : ((DISDL_MAX - disdl) * DISDL_TL)),
		.pan = (uint8_t)(((pan > SCSP_SOUND_FEED_PAN_RIGHT) ? SCSP_SOUND_FEED_PAN_RIGHT : pan) |
		    ((pcm->pan < 0) ? PAN_NEGATIVE : 0))
	};
}

/* The sound that plays on the PCM's channel, or VOICES. */
static uint32_t
_voice_get(const PCM *pcm)
{
	uint32_t i = 0;

	while ((i < VOICES) && !((_voices[i].channel == pcm->channel) && scsp_sound_pcm_playing(&_voices[i].pcm))) {
		i++;
	}
	return i;
}

/* In the V-blank, by _sgl_pcm_frame. */
static void
_frame(void)
{
	for (uint32_t i = 0; i < VOICES; i++) {
		scsp_sound_pcm_update(&_voices[i].pcm);
	}
}

int8_t
slPCMOn(PCM *pcm, void *samples, uint32_t size)
{
	if (_voice_get(pcm) != VOICES) {
		return PCM_NO_ROOM;
	}

	/* The channel's lowest bit first: channel 9 alone gave 1, and 0 and 1 gave 0 and 1 (pcm.txt). //? An even channel
	 * with the first one taken and the second free isn't measured: it takes the second. */
	uint32_t i = pcm->channel % VOICES;

	if (scsp_sound_pcm_playing(&_voices[i].pcm)) {
		i = (i + 1) % VOICES;
		if (scsp_sound_pcm_playing(&_voices[i].pcm)) {
			return PCM_NO_ROOM;
		}
	}

	const bool stereo = (pcm->mode & _Stereo) != 0;
	const bool pcm8b = (pcm->mode & _PCM8Bit) != 0;
	const uint32_t channels = stereo ? 2 : 1;
	const uint32_t bytes = size / channels;
	/* SGL sends each half of a stereo sound with a transfer of its own (pcm_end.txt), so each is one channel's, whole. The
	 * first one's slot has DIPAN 0FH and the second one's 1FH, right and left (ST-077-R2, Table 4.28; sound.md calls them
	 * the other way): Janus's first is the one at 1FH. //? Which half goes to which slot isn't in spec/. */
	const scsp_sound_pcm_data_t data = {
		.samples = { stereo ? (const void *)((const uint8_t *)samples + bytes) : samples, samples },
		.count = pcm8b ? bytes : (bytes / sizeof(int16_t)),
		.pcm8b = pcm8b
	};
	const scsp_sound_play_t play = _play_get(pcm);

	_voices[i].channel = pcm->channel;
	if (scsp_sound_pcm_play(&_voices[i].pcm, (uint8_t)(2 * i), (uint8_t)channels, &data, &play) != SCSP_SOUND_OK) {
		return PCM_NO_ROOM;
	}
	_sgl_pcm_frame = _frame;
	return (int8_t)i;
}

bool
slPCMOff(PCM *pcm)
{
	const uint32_t i = _voice_get(pcm);

	/* A full queue is the driver's, which empties it by itself. */
	while ((i < VOICES) && (scsp_sound_pcm_stop(&_voices[i].pcm) == SCSP_SOUND_ERROR_QUEUE_FULL)) {
		scsp_sound_sync();
	}
	return true;
}

bool
slPCMParmChange(PCM *pcm)
{
	const uint32_t i = _voice_get(pcm);
	const scsp_sound_play_t play = _play_get(pcm);

	while ((i < VOICES) && (scsp_sound_pcm_change(&_voices[i].pcm, &play) == SCSP_SOUND_ERROR_QUEUE_FULL)) {
		scsp_sound_sync();
	}
	return true;
}

bool
slPCMStat(PCM *pcm)
{
	return _voice_get(pcm) != VOICES;
}
