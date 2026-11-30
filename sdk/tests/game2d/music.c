/**
 *    Name:         music.c
 *    Description:  libgame2d's music beside its sounds (#46): a song on the last slots, a sound that A plays on the
 *                  first, and START stops the music. features.py reads the SCSP's keys.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>

#include "beep.h"
#include "song.h"

static const SoundAsset _beep_asset = SOUND_ASSET(beep, BEEP);
static const MusicAsset _song_asset = MUSIC_ASSET(song, SONG);

void
main(void)
{
	initGame();

	const Music song_music = loadMusic(&_song_asset);
	const Sound beep_sound = loadSound(&_beep_asset);

	playMusic(song_music, true);

	while (true) {
		if (isButtonPressed(BUTTON_A)) {
			playSound(beep_sound);
		}
		if (isButtonPressed(BUTTON_START)) {
			stopMusic();
		}

		// Green while the sound plays.
		clearBackground(isSoundPlaying(beep_sound) ? COLOR_GREEN : COLOR_BLUE);
		// Another picture every frame, so features.py counts the game's frames whatever fields each one takes.
		drawRectangle(0, 0, 1 + (int)(getFrameCount() % 2), 1, COLOR_RED);
		endFrame();
	}
}
