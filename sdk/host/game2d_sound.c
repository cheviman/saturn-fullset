/**
 *    Name:         game2d_sound.c
 *    Description:  Janus's sound calls that libgame2d's sound.c and music.c make, on the PC (#27): those two
 *                  files are compiled as they are, so a sound takes a slot, lasts its frames and gives way when no
 *                  slot is left as on the Saturn; what goes to the driver there is a line of the trace here
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     30-12-2026 (0.2.0: a taken slot's release, #1243)
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>
#include <string.h>

#include <scsp.h>

#include "host-internal.h"
#include "../janus/libgame2d/sound-internal.h"

// TL is an attenuation (ST-077-R2 p. 72, Table 4.18), and DIPAN's bit 4 is the left (p. 86, Table 4.28): what sound.c
// gave the driver, back to playSoundEx's volume and pan.
#define TL_MAX			255
#define DIPAN_LEFT		0x10

// Sound RAM taken since the driver started. A load's address is its number in the trace, not a place.
//? The driver's own part of sound RAM isn't taken out, so a game that is short of it by less than the driver's size
//? loads here and stops on the Saturn.
static uint32_t _used;

static uint32_t
_be16(const uint8_t *at)
{
	return ((uint32_t)at[0] << 8) | at[1];
}

void
scsp_sound_init(void)
{
	_used = 0;
	host_trace("sound driver started, sound RAM empty");
}

void
scsp_sound_sync(void)
{
	// Nothing waits: no call here says the queue is full.
}

static bool
_take(uint32_t size)
{
	if (size > (SCSP_SOUND_RAM_SIZE - _used)) {
		return false;
	}
	_used += size;
	return true;
}

int32_t
scsp_sound_sample_load(scsp_sound_sample_t *sample, const void *data, uint32_t length, bool pcm8b)
{
	if ((sample == NULL) || (data == NULL) || (length == 0)) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}
	if (!_take(pcm8b ? length : (length * 2))) {
		return SCSP_SOUND_ERROR_NO_ROOM;
	}
	memset(sample, 0, sizeof(*sample));
	sample->address = host_load();
	sample->length = length;
	sample->pcm8b = pcm8b;
	host_trace("loadSound %u: %u samples of %d bits", (unsigned int)sample->address, (unsigned int)length,
	    pcm8b ? 8 : 16);
	return SCSP_SOUND_OK;
}

int32_t
scsp_sound_play(uint8_t slot, const scsp_sound_sample_t *sample, const scsp_sound_play_t *play)
{
	const int pan = ((play->pan & DIPAN_LEFT) != 0) ? -(int)(play->pan - DIPAN_LEFT) : (int)play->pan;

	host_trace("playSound %u volume %d pan %d loop %d slot %d", (unsigned int)sample->address, TL_MAX - play->level, pan,
	    (int)play->loop, (int)slot);
	return SCSP_SOUND_OK;
}

int32_t
scsp_sound_stop(uint8_t slot)
{
	host_trace("stopSound slot %d", (int)slot);
	return SCSP_SOUND_OK;
}

// The PC has no release to wait for: a sound that took a slot starts at the frame's end.
uint16_t
__game2d_sound_release_start(void)
{
	return 0;
}

bool
__game2d_sound_release_over(uint16_t since)
{
	(void)since;
	return true;
}

int32_t
scsp_sound_song_load(scsp_sound_song_t *song, const void *image, uint32_t size)
{
	const uint8_t * const bytes = image;

	// The song image is the Saturn's, big-endian (scsp/song.h).
	if ((size < SCSP_SONG_HEADER_SIZE) || (_be16(&bytes[SCSP_SONG_H_MAGIC]) != SCSP_SONG_MAGIC) ||
	    (_be16(&bytes[SCSP_SONG_H_FORMAT]) != SCSP_SONG_FORMAT)) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}
	if (!_take(size)) {
		return SCSP_SOUND_ERROR_NO_ROOM;
	}
	memset(song, 0, sizeof(*song));
	song->address = host_load();
	song->size = size;
	song->voices = (uint16_t)_be16(&bytes[SCSP_SONG_H_VOICES]);
	song->tracks = (uint16_t)_be16(&bytes[SCSP_SONG_H_TRACKS]);
	host_trace("loadMusic %u: %u bytes, %d voices, %d tracks", (unsigned int)song->address, (unsigned int)size,
	    (int)song->voices, (int)song->tracks);
	return SCSP_SOUND_OK;
}

int32_t
scsp_sound_song_play(const scsp_sound_song_t *song, uint8_t first_slot, bool loop)
{
	host_trace("playMusic %u loop %d slots from %d", (unsigned int)song->address, (int)loop, (int)first_slot);
	return SCSP_SOUND_OK;
}

int32_t
scsp_sound_song_stop(void)
{
	host_trace("stopMusic");
	return SCSP_SOUND_OK;
}
