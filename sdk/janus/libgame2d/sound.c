/**
 *    Name:         sound.c
 *    Description:  libgame2d's sounds (#46): satasset's pcm samples in sound RAM, played by Janus's 68000 sound
 *                  driver (scsp.h, #106), each on a slot of its own while it plays; with every slot taken, the one that
 *                  matters least gives way (#1243).
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     30-12-2026 (0.2.0: priorities, and a slot taken from the sound that matters least, #1243)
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

// The frames after which a release has run whatever the timer says: the first endFrame after the key off may come at
// once, and the one after it is a whole field later, 16.7 ms at the least.
#define FRAMES_RELEASE		2

// A slot's play: the sound by its address in sound RAM (0 none), and the frame it is over at, or looped. priority,
// level (TL) and order, the count of the plays before it, say which gives way to a new one. releasing: the slot was
// keyed off for another sound to take it (#1243), at since (__game2d_sound_release_start) in frame released; the
// sound that takes it, sample and play, is keyed on once its release has run, so it is pending until then.
typedef struct voice {
	uint32_t address;
	uint32_t end;
	uint32_t frames;
	uint32_t order;
	int priority;
	uint8_t level;
	bool loop;
	bool releasing;
	uint16_t since;
	uint32_t released;
	scsp_sound_sample_t sample;
	scsp_sound_play_t play;
} voice_t;

static voice_t _voices[GAME_SOUND_SLOTS];
static uint32_t _plays;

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

	// A pending one hasn't begun, so its end isn't known yet.
	return (voice->address != 0) && (voice->releasing || voice->loop || (__game2d.frame < voice->end));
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

// Gives the slot's sound to the driver: from now on its end is known.
static void
_voice_key_on(uint32_t slot)
{
	voice_t * const voice = &_voices[slot];
	int32_t result;

	do {
		result = scsp_sound_play((uint8_t)slot, &voice->sample, &voice->play);
	} while (__game2d_sound_queue_wait(result));
	assert((result == SCSP_SOUND_OK) && "playSound: a sound loaded before unloadSounds");

	voice->end = __game2d.frame + voice->frames;
}

// endFrame's, once a slot was taken: keys on the sounds whose slot has had its release. A slot whose release isn't
// over yet waits for the next frame's end rather than holding the game.
static void
_voices_frame(void)
{
	for (uint32_t i = 0; i < GAME_SOUND_SLOTS; i++) {
		voice_t * const voice = &_voices[i];

		if (!voice->releasing || (((__game2d.frame - voice->released) < FRAMES_RELEASE) &&
		    !__game2d_sound_release_over(voice->since))) {
			continue;
		}
		voice->releasing = false;
		// 0: stopSound took it back before it began.
		if (voice->address != 0) {
			_voice_key_on(i);
		}
	}
}

// The slot that gives way to a sound of this priority, every one of them taken: of those that may, the one of least
// priority, then the quietest (the greatest TL), then the oldest. A louder sound is the one the player misses, so
// loudness comes before age. A looped one may only to a greater priority, since once cut it doesn't come back.
// GAME_SOUND_SLOTS when none may.
static uint32_t
_slot_give_way(int priority)
{
	uint32_t slot = GAME_SOUND_SLOTS;

	for (uint32_t i = 0; i < __game2d_sound_slots; i++) {
		const voice_t * const voice = &_voices[i];

		if ((voice->priority > priority) || ((voice->priority == priority) && voice->loop)) {
			continue;
		}
		if (slot != GAME_SOUND_SLOTS) {
			const voice_t * const least = &_voices[slot];

			if (voice->priority != least->priority) {
				if (voice->priority > least->priority) {
					continue;
				}
			} else if (voice->level != least->level) {
				if (voice->level < least->level) {
					continue;
				}
			} else if (voice->order > least->order) {
				continue;
			}
		}
		slot = i;
	}
	return slot;
}

void
playSound(Sound sound)
{
	(void)playSoundPriority(sound, GAME_VOLUME_MAX, 0, false, GAME_SOUND_PRIORITY);
}

void
playSoundEx(Sound sound, int volume, int pan, bool loop)
{
	(void)playSoundPriority(sound, volume, pan, loop, GAME_SOUND_PRIORITY);
}

bool
playSoundPriority(Sound sound, int volume, int pan, bool loop, int priority)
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
	// Else one is taken from a sound that matters no more than this one.
	if (slot == GAME_SOUND_SLOTS) {
		slot = _slot_give_way(priority);
		if (slot == GAME_SOUND_SLOTS) {
			return false;
		}

		voice_t * const taken = &_voices[slot];

		// Keyed on over what plays, the slot would jump from one wave to the other, a click: it is keyed off now and
		// the new sound keyed on once it has released (_voices_frame()). One taken twice before that keeps its release.
		if (!taken->releasing) {
			int32_t result;

			do {
				result = scsp_sound_stop((uint8_t)slot);
			} while (__game2d_sound_queue_wait(result));
			// The release runs from when the driver takes the key off.
			scsp_sound_sync();
			taken->since = __game2d_sound_release_start();
			taken->released = __game2d.frame;
			taken->releasing = true;
			__game2d.sound_frame = _voices_frame;
		}
	}

	voice_t * const voice = &_voices[slot];

	voice->address = sound.address;
	voice->frames = _frames(&sound);
	voice->order = _plays++;
	voice->priority = priority;
	voice->level = (uint8_t)(TL_MAX - volume);
	voice->loop = loop;
	voice->sample = (scsp_sound_sample_t){
		.address = sound.address,
		.length = sound.length,
		.pcm8b = sound.bits8,
		.ring = sound.ring
	};
	voice->play = (scsp_sound_play_t){
		.oct = sound.octave,
		.fns = (uint16_t)sound.fns,
		.level = voice->level,
		.pan = (uint8_t)((pan >= 0) ? pan : (DIPAN_LEFT - pan)),
		.loop = loop,
		.loop_start = 0
	};
	if (!voice->releasing) {
		_voice_key_on(slot);
	}
	return true;
}

void
stopSound(Sound sound)
{
	GAME2D_READY("stopSound");

	for (uint32_t i = 0; i < GAME_SOUND_SLOTS; i++) {
		if ((sound.address != 0) && (_voices[i].address == sound.address)) {
			// A pending one has no slot to stop: the slot's key off is sent already, and its release goes on.
			if (!_voices[i].releasing) {
				int32_t result;

				do {
					result = scsp_sound_stop((uint8_t)i);
				} while (__game2d_sound_queue_wait(result));
			}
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
		_voices[i].releasing = false;
	}
}
