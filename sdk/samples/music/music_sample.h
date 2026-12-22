/**
 *    Name:         music_sample.h
 *    Description:  The music sample's numbers (#17): its main.c, and its check, sdk/tests/music_sample.py.
 *    Version:      0.1.1
 *    Created:      30-11-2026
 *    Modified:     22-12-2026 (0.1.1: the voice over the music, #487)
 *    Author:       Sebastian Toyos
 */

#ifndef MUSIC_SAMPLE_H
#define MUSIC_SAMPLE_H

// The sample the loop begins at, right after the introduction (make_music.py's INTRO_STEPS * STEP).
#define MUSIC_LOOP_START	96096
// The control disc's: the loop begins a step of the tune later.
#define MUSIC_WRONG_START	(MUSIC_LOOP_START + 3003)

// music_voice plays voice.wav over the music every this many frames, 4 s (#487).
#define MUSIC_VOICE_EVERY	240

#endif
