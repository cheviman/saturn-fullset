/**
 *    Name:         music.c
 *    Description:  libgame2d's music (#46): satasset's songs, played by Janus's 68000 sound driver (scsp.h, #107) on
 *                  the slots the sounds leave.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>

#include <scsp.h>

#include "game2d-internal.h"
#include "sound-internal.h"

Music
loadMusic(const MusicAsset *asset)
{
	GAME2D_READY("loadMusic");
	assert((asset != NULL) && (asset->data != NULL) && "loadMusic: no music");
	__game2d_sound_start();

	scsp_sound_song_t song = { 0 };
	const int32_t result = scsp_sound_song_load(&song, asset->data, asset->size);

	assert((result != SCSP_SOUND_ERROR_NO_ROOM) && "loadMusic: no sound RAM for the music");
	assert((result == SCSP_SOUND_OK) && "loadMusic: not a song this driver plays");
	(void)result;

	// The music takes the last slots, as many as the loaded song with the most voices, so no song lands on a sound:
	// one that plays there now would be cut.
	const uint8_t slots = (uint8_t)(GAME_SOUND_SLOTS - song.voices);

	for (uint32_t i = slots; i < __game2d_sound_slots; i++) {
		assert(!__game2d_sound_voice_busy(i) &&
		    "loadMusic: a sound plays on a slot the music takes (load the music first)");
	}
	if (slots < __game2d_sound_slots) {
		__game2d_sound_slots = slots;
	}

	return (Music){
		.address = song.address,
		.size = song.size,
		.voices = (short)song.voices,
		.tracks = (short)song.tracks
	};
}

void
playMusic(Music music, bool loop)
{
	GAME2D_READY("playMusic");
	assert((music.address != 0) && "playMusic: music that isn't loaded (loadMusic)");

	const scsp_sound_song_t song = {
		.address = music.address,
		.size = music.size,
		.voices = (uint16_t)music.voices,
		.tracks = (uint16_t)music.tracks
	};
	int32_t result;

	do {
		result = scsp_sound_song_play(&song, (uint8_t)(GAME_SOUND_SLOTS - music.voices), loop);
	} while (__game2d_sound_queue_wait(result));
	assert((result == SCSP_SOUND_OK) && "playMusic: music loaded before unloadSounds");
}

void
stopMusic(void)
{
	GAME2D_READY("stopMusic");
	__game2d_sound_start();

	while (__game2d_sound_queue_wait(scsp_sound_song_stop())) {
	}
}
