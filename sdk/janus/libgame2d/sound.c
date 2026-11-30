/**
 *    Name:         sound.c
 *    Description:  libgame2d's sounds (#46): satasset's pcm samples in sound RAM, played by Janus's 68000 sound
 *                  driver (scsp.h, #106), each on a slot of its own while it plays.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the SCSP User's Manual (ST-077-R2).
 */

#include <stddef.h>

#include <scsp.h>

#include "game2d-internal.h"
#include "sound-internal.h"

// The SCSP's samples a second (p. 10), and the most frames endFrame closes in one: NTSC's 60. A PAL console closes
// fewer, so a sound counted in NTSC's frames is over by then too.
#define SCSP_RATE		44100
#define FRAMES_SECOND		60
// FNS's unit (p. 73): the rate is 2^OCT * (1024 + FNS) / 1024 of SCSP_RATE.
#define FNS_UNIT		1024
// Frames past a sound's last sample before its slot is free: the driver takes a command within a frame, and a
// sample longer than a slot reaches starts after its ring is filled (scsp.h).
//? How long the driver takes to fill a ring before it keys a long sample on isn't measured; 4 frames is 66 ms.
#define FRAMES_LATE		4

// OCT is a 4-bit two's complement (p. 73), as satasset writes it: 8 to 15 are -8 to -1.
#define OCT_NEGATIVE		8
#define OCT_RANGE		16

#define BITS_8			8

// TL is an attenuation (p. 72, Table 4.18): 0 the loudest.
#define TL_MAX			255
// DIPAN (p. 86, Table 4.28): 01H to 0FH the right, 11H to 1FH the left.
#define DIPAN_LEFT		0x10

// A slot's play: the sound by its address in sound RAM (0 none), and the frame it is over at, or looped.
typedef struct voice {
	uint32_t address;
	uint32_t end;
	bool loop;
} voice_t;

static voice_t _voices[GAME_SOUND_SLOTS];

uint8_t __game2d_sound_slots = GAME_SOUND_SLOTS;

static bool _started;

void
__game2d_sound_start(void)
{
	if (!_started) {
		scsp_sound_init();
		_started = true;
	}
}

bool
__game2d_sound_voice_busy(unsigned int slot)
{
	const voice_t * const voice = &_voices[slot];

	return (voice->address != 0) && (voice->loop || (__game2d.frame < voice->end));
}

bool
__game2d_sound_queue_wait(int32_t result)
{
	if (result != SCSP_SOUND_ERROR_QUEUE_FULL) {
		return false;
	}
	scsp_sound_sync();
	return true;
}

// The frames the sound lasts, rounded up, and FRAMES_LATE.
static uint32_t
_frames(const Sound *sound)
{
	// samples / (SCSP_RATE * 2^oct * (FNS_UNIT + fns) / FNS_UNIT) seconds, the octave taken into whichever side
	// keeps it whole. 64 bits: a sound is up to 512 KB of samples.
	uint64_t over = (uint64_t)sound->length * FNS_UNIT * FRAMES_SECOND;
	uint64_t under = (uint64_t)SCSP_RATE * (uint32_t)(FNS_UNIT + sound->fns);

	if (sound->octave < 0) {
		over <<= -sound->octave;
	} else {
		under <<= sound->octave;
	}
	return (uint32_t)((over + under - 1) / under) + FRAMES_LATE;
}

Sound
loadSound(const SoundAsset *asset)
{
	GAME2D_READY("loadSound");
	assert((asset != NULL) && (asset->data != NULL) && "loadSound: no sound");
	__game2d_sound_start();

	scsp_sound_sample_t sample = { 0 };
	const int32_t result = scsp_sound_sample_load(&sample, asset->data, asset->samples, asset->bits == BITS_8);

	assert((result != SCSP_SOUND_ERROR_NO_ROOM) && "loadSound: no sound RAM for the sound");
	assert((result == SCSP_SOUND_OK) && "loadSound: a sound with no samples or at an odd address");
	(void)result;

	return (Sound){
		.address = sample.address,
		.length = sample.length,
		.ring = sample.ring,
		.fns = (short)asset->fns,
		.octave = (signed char)((asset->octave >= OCT_NEGATIVE) ? (asset->octave - OCT_RANGE) : asset->octave),
		.bits8 = sample.pcm8b
	};
}

void
playSound(Sound sound)
{
	playSoundEx(sound, GAME_VOLUME_MAX, 0, false);
}

void
playSoundEx(Sound sound, int volume, int pan, bool loop)
{
	GAME2D_READY("playSound");
	assert((sound.address != 0) && "playSound: a sound that isn't loaded (loadSound)");
	assert((volume >= 0) && (volume <= GAME_VOLUME_MAX) && "playSound: a volume outside 0..GAME_VOLUME_MAX");
	assert((pan >= -GAME_PAN_MAX) && (pan <= GAME_PAN_MAX) && "playSound: a pan outside the left's or the right's");

	// The slot it plays on already, so it starts over there, else the first one that plays nothing.
	uint32_t slot = GAME_SOUND_SLOTS;

	for (uint32_t i = 0; i < __game2d_sound_slots; i++) {
		if (_voices[i].address == sound.address) {
			slot = i;
			break;
		}
		if ((slot == GAME_SOUND_SLOTS) && !__game2d_sound_voice_busy(i)) {
			slot = i;
		}
	}
	assert((slot < GAME_SOUND_SLOTS) && "playSound: more sounds at once than the slots the music leaves");

	const scsp_sound_sample_t sample = {
		.address = sound.address,
		.length = sound.length,
		.pcm8b = sound.bits8,
		.ring = sound.ring
	};
	const scsp_sound_play_t play = {
		.oct = sound.octave,
		.fns = (uint16_t)sound.fns,
		.level = (uint8_t)(TL_MAX - volume),
		.pan = (uint8_t)((pan >= 0) ? pan : (DIPAN_LEFT - pan)),
		.loop = loop,
		.loop_start = 0
	};
	int32_t result;

	do {
		result = scsp_sound_play((uint8_t)slot, &sample, &play);
	} while (__game2d_sound_queue_wait(result));
	assert((result == SCSP_SOUND_OK) && "playSound: a sound loaded before unloadSounds");

	_voices[slot].address = sound.address;
	_voices[slot].loop = loop;
	_voices[slot].end = __game2d.frame + _frames(&sound);
}

void
stopSound(Sound sound)
{
	GAME2D_READY("stopSound");

	for (uint32_t i = 0; i < GAME_SOUND_SLOTS; i++) {
		if ((sound.address != 0) && (_voices[i].address == sound.address)) {
			int32_t result;

			do {
				result = scsp_sound_stop((uint8_t)i);
			} while (__game2d_sound_queue_wait(result));
			_voices[i].address = 0;
		}
	}
}

bool
isSoundPlaying(Sound sound)
{
	for (uint32_t i = 0; i < GAME_SOUND_SLOTS; i++) {
		if ((sound.address != 0) && (_voices[i].address == sound.address)) {
			return __game2d_sound_voice_busy(i);
		}
	}
	return false;
}

void
unloadSounds(void)
{
	GAME2D_READY("unloadSounds");

	// The driver starts again with every slot keyed off and the sound RAM after it free.
	scsp_sound_init();
	_started = true;
	__game2d_sound_slots = GAME_SOUND_SLOTS;
	for (uint32_t i = 0; i < GAME_SOUND_SLOTS; i++) {
		_voices[i].address = 0;
	}
}
