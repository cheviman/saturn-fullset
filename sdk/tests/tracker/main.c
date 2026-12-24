/**
 *    Name:         main.c
 *    Description:  A tracker's module as the game's music (#707): loads the song satasset made of it into sound RAM after
 *                  Janus's 68000 driver and plays it. sdk/tests/tracker.py records what it sounds like and compares it with
 *                  libopenmpt's render of the module.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Built once for each module (CMakeLists.txt). The screen is green once the song plays and red if a call failed.
 */

#include <janus.h>

#include "song.h"

#ifndef TRACKER_LOOP
#error "TRACKER_LOOP must be defined: whether the song starts again at its end"
#endif

#define COLOR_PLAYS	RGB1555(1, 0, 16, 0)
#define COLOR_FAILS	RGB1555(1, 16, 0, 0)

// The back screen's colour word: the last word of VDP2 VRAM, as the pcm sample has it.
#define BACK_SCREEN_ADDR VDP2_VRAM_ADDR(3, 0x01FFFE)

// The results, in VDP2 VRAM where nothing is shown from: tracker.py reads them from the emulator's vdp2-vram.bin.
#define RESULTS ((volatile uint32_t *)VDP2_VRAM_ADDR(2, 0))
#define MAGIC 0x54524B31 // "TRK1"

// The song's voices are the slots from this one on.
#define FIRST_SLOT 0

static scsp_sound_song_t _song;

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	scsp_sound_init();

	const int32_t loaded = scsp_sound_song_load(&_song, song, SONG_SIZE);
	const int32_t played = (loaded == SCSP_SOUND_OK) ? scsp_sound_song_play(&_song, FIRST_SLOT, TRACKER_LOOP) : loaded;

	vdp2_scrn_back_color_set(BACK_SCREEN_ADDR, (played == SCSP_SOUND_OK) ? COLOR_PLAYS : COLOR_FAILS);
	RESULTS[0] = MAGIC;
	RESULTS[1] = (uint32_t)loaded;
	RESULTS[2] = (uint32_t)played;
	RESULTS[3] = _song.voices;
	RESULTS[4] = _song.tracks;

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
