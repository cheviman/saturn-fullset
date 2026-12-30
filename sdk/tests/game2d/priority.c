/**
 *    Name:         priority.c
 *    Description:  libgame2d's sounds with every slot taken (#1243), which priority.py reads from the SCSP's keys and
 *                  its sound. SCENARIO 1 asks for more sounds than there are slots and checks what each call says;
 *                  its screen is green when every one said what the rule says. With TURNED every priority is given
 *                  the other way round, and priority.py must fail on it. SCENARIO 2 takes one audible slot from a
 *                  sine again and again, for the click; SCENARIO 3, its control, plays over the slot with no release,
 *                  which clicks. SCENARIO 4 never fills the slots: its sound is compared between two builds.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>

#include <scsp.h>

#include "priority_a.h"
#include "priority_b.h"
#include "priority_long.h"

#define SCENARIO_RULES		1
#define SCENARIO_TAKES		2
#define SCENARIO_OVER		3
#define SCENARIO_FIT		4

#ifndef SCENARIO
#define SCENARIO		SCENARIO_RULES
#endif
#ifndef TURNED
#define TURNED			0
#endif

// The slots of the rules that are asked about: 0 loops, 1 to 3 are one-shots. The rest loop, matter more than any
// request but the last, and each has its own volume, FILL_VOLUME and its slot, by which priority.py tells it.
#define SPECIALS		4
#define FILL_VOLUME		100
#define FILL_PRIORITY		9
// The requests, one-shots too, and priority.py's volumes for them: REQUEST_VOLUME and the request's number.
#define REQUESTS		10
#define REQUEST_VOLUME		209
// Frames between two requests, so each has begun before the next: a taken slot's sound begins within two.
#define REQUEST_FRAMES		4
// The takes of the click scenarios, and the frames between two: not a whole number of either sine's periods, so the
// cuts fall anywhere in the wave.
#define TAKES			30
#define TAKE_FRAMES		7
#define TAKE_FILL_PRIORITY	1000
// SCENARIO_FIT's sounds: the looped ones that aren't heard, and those heard in turn.
#define FIT_SILENT		10
#define FIT_HEARD		8

#define PRIORITY(priority)	(TURNED ? -(priority) : (priority))

static const SoundAsset _a_asset = SOUND_ASSET(priority_a, PRIORITY_A);
#if SCENARIO != SCENARIO_RULES
static const SoundAsset _b_asset = SOUND_ASSET(priority_b, PRIORITY_B);
#endif
#if SCENARIO == SCENARIO_RULES
static const SoundAsset _long_asset = SOUND_ASSET(priority_long, PRIORITY_LONG);
#endif

static bool _right = true;

static void
_expect(bool is)
{
	_right = _right && is;
}

static void
_frames(int count)
{
	for (int i = 0; i < count; i++) {
		clearBackground(_right ? COLOR_GREEN : COLOR_RED);
		endFrame();
	}
}

#if SCENARIO == SCENARIO_RULES
static void
_rules(void)
{
	static const int special_volume[SPECIALS] = { 200, 180, 150, 150 };
	static const int special_priority[SPECIALS] = { 2, 1, 1, 1 };
	static const int request_priority[REQUESTS] = { 1, 1, 1, 0, 2, 3, -1, 3, 3, 9 };
	static Sound specials[SPECIALS];
	static Sound fillers[GAME_SOUND_SLOTS - SPECIALS];
	static Sound requests[REQUESTS];

	for (int i = 0; i < SPECIALS; i++) {
		specials[i] = loadSound((i == 0) ? &_a_asset : &_long_asset);
	}
	for (int i = 0; i < GAME_SOUND_SLOTS - SPECIALS; i++) {
		fillers[i] = loadSound(&_a_asset);
	}
	// Request 7 is no sound: the two stops of what gave way are there.
	for (int i = 0; i < REQUESTS; i++) {
		requests[i] = loadSound(&_long_asset);
	}

	for (int i = 0; i < SPECIALS; i++) {
		_expect(playSoundPriority(specials[i], special_volume[i], 0, i == 0, PRIORITY(special_priority[i])));
	}
	for (int i = SPECIALS; i < GAME_SOUND_SLOTS; i++) {
		_expect(playSoundPriority(fillers[i - SPECIALS], FILL_VOLUME + i, 0, true, PRIORITY(FILL_PRIORITY)));
	}
	_frames(REQUEST_FRAMES);

	for (int i = 0; i < REQUESTS; i++) {
		// 1-based, as the text of priority.py names them.
		const int number = i + 1;

		if (number == 7) {
			// Sounds that gave way: slot 2's first one, to request 1, and request 1, to request 5.
			stopSound(specials[2]);
			stopSound(requests[0]);
			_expect(!isSoundPlaying(specials[2]) && !isSoundPlaying(requests[0]));
			_expect(isSoundPlaying(requests[4]) && isSoundPlaying(requests[5]));
		} else {
			// Request 4 matters less than every sound that plays.
			const bool played = playSoundPriority(requests[i], REQUEST_VOLUME + number, 0, false,
			    PRIORITY(request_priority[i]));

			_expect(played == (number != 4));
			_expect(isSoundPlaying(requests[i]) == (number != 4));
			if (number == 1) {
				_expect(!isSoundPlaying(specials[2]) && isSoundPlaying(specials[1]));
			}
			if (number == REQUESTS) {
				// Taken back before its slot has released: it never begins, and the slot stays quiet.
				stopSound(requests[i]);
				_expect(!isSoundPlaying(requests[i]));
			}
		}
		_frames(REQUEST_FRAMES);
	}
}
#endif

#if (SCENARIO == SCENARIO_TAKES) || (SCENARIO == SCENARIO_OVER)
static void
_takes(void)
{
	static Sound fillers[GAME_SOUND_SLOTS - 1];
	static Sound turns[2];

	turns[0] = loadSound(&_a_asset);
	turns[1] = loadSound(&_b_asset);
	for (int i = 0; i < GAME_SOUND_SLOTS - 1; i++) {
		fillers[i] = loadSound(&_a_asset);
	}

	// Slot 0 is the one heard: the rest play at volume 0.
	_expect(playSoundPriority(turns[0], GAME_VOLUME_MAX, 0, true, 1));
	for (int i = 0; i < GAME_SOUND_SLOTS - 1; i++) {
		_expect(playSoundPriority(fillers[i], 0, 0, true, TAKE_FILL_PRIORITY));
	}
	_frames(TAKE_FRAMES);

	for (int i = 1; i <= TAKES; i++) {
		const Sound sound = turns[i % 2];

#if SCENARIO == SCENARIO_TAKES
		_expect(playSoundPriority(sound, GAME_VOLUME_MAX, 0, true, i + 1));
#else
		const scsp_sound_sample_t sample = {
			.address = sound.address, .length = sound.length, .pcm8b = sound.bits8, .ring = sound.ring
		};
		const scsp_sound_play_t play = { .oct = sound.octave, .fns = (uint16_t)sound.fns, .loop = true };

		_expect(scsp_sound_play(0, &sample, &play) == SCSP_SOUND_OK);
#endif
		_frames(TAKE_FRAMES);
	}
}
#endif

#if SCENARIO == SCENARIO_FIT
// Fewer sounds than slots, played, started over and stopped: what a program that never fills them does. FIT_SILENT of
// them loop at volume 0 and the rest are heard one at a time, so two builds' recordings can be compared sample by
// sample from each key to the next: two voices together would add up by where each one began.
static void
_fit(void)
{
	static Sound silent[FIT_SILENT];
	static Sound sounds[FIT_HEARD];

	for (int i = 0; i < FIT_SILENT; i++) {
		silent[i] = loadSound(&_a_asset);
		playSoundEx(silent[i], 0, 0, true);
	}
	for (int i = 0; i < FIT_HEARD; i++) {
		sounds[i] = loadSound((i % 2 == 0) ? &_a_asset : &_b_asset);
	}
	for (int i = 0; i < TAKES * 2; i++) {
		const Sound sound = sounds[i % FIT_HEARD];
		const bool loop = (i % 4) == 0;

		playSoundEx(sound, GAME_VOLUME_MAX - (i % FIT_HEARD), (i % 5) - 2, loop);
		_expect(isSoundPlaying(sound));
		_frames(TAKE_FRAMES);
		// Every third one starts over before it is stopped.
		if (i % 3 == 0) {
			playSoundEx(sound, GAME_VOLUME_MAX, 0, loop);
			_frames(TAKE_FRAMES);
		}
		stopSound(sound);
		_expect(!isSoundPlaying(sound));
		_frames(1);
	}
}
#endif

void
main(void)
{
	initGame();

#if SCENARIO == SCENARIO_RULES
	_rules();
#elif SCENARIO == SCENARIO_FIT
	_fit();
#else
	_takes();
#endif

	while (true) {
		_frames(1);
	}
}
