/**
 *    Name:         main.c
 *    Description:  The song test (#107): loads a song image into sound RAM after Janus's 68000 driver and plays
 *                  it through it with the scsp_sound_song_* API, recording what the calls returned in VDP2 VRAM
 *                  for song.py.
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Built four times (CMakeLists.txt), SONG_TEST 1 to 4: 1 the song as written; 2 the song with its tempo set to
 *    1.5x at FRAME_TEMPO; 3 the song with track 1 off at FRAME_TRACK_OFF and on again at FRAME_TRACK_ON; 4 the
 *    control, the song loaded but never played.
 */

#include <janus.h>

#include "song.h"

#ifndef SONG_TEST
#error "SONG_TEST must be defined to 1, 2, 3, or 4"
#elif (SONG_TEST < 1) || (SONG_TEST > 4)
#error "SONG_TEST must be 1, 2, 3, or 4"
#endif

// The back screen, which shows through everything: the frame is this colour, so a frame that is it means
// the program ran.
#define BACK_COLOR RGB1555(1, 0, 0, 16)

// The back screen's colour word: the last word of VDP2 VRAM, as the pcm sample has it.
#define BACK_SCREEN_ADDR VDP2_VRAM_ADDR(3, 0x01FFFE)

// The results, in VDP2 VRAM at VDP2_VRAM_ADDR(2, 0), where song.py reads them from the emulator's vdp2-vram.bin:
// the program shows nothing from VRAM, so they disturb nothing.
#define RESULTS_ADDR VDP2_VRAM_ADDR(2, 0)
#define RESULTS_SIZE 32
#define RESULTS ((volatile uint32_t *)RESULTS_ADDR)

// The results' indices.
#define RES_MAGIC 0
#define RES_TEST 1
#define RES_FREE_BEFORE 2
#define RES_ERR_LOAD 3
#define RES_SONG_ADDR 4
#define RES_SONG_SIZE 5
#define RES_VOICES 6
#define RES_TRACKS 7
#define RES_FREE_AFTER 8
#define RES_FRAME_PLAY 9
#define RES_FRAME_CHANGE1 10
#define RES_FRAME_CHANGE2 11
#define RES_ERR_PLAY 12
#define RES_ERR_CHANGE1 13
#define RES_ERR_CHANGE2 14
#define RES_SENT 15
#define RES_PHASE 16
#define RES_FRAME_NOW 17
#define RES_DONE 18

// The results' values.
#define MAGIC 0x534E4731 // "SNG1"
#define PHASE_DONE 0x00D0D0D0
#define EVENT_NONE 0xFFFFFFFF

// The frames (counted from the first pass of the frame loop) at which the commands are sent.
#define FRAME_PLAY 10
#define FRAME_TEMPO (FRAME_PLAY + 240)	// 4 s after the play at 60 frames a second: the song's middle, past its first tempo change
#define FRAME_TRACK_OFF (FRAME_PLAY + 200)	// in the middle of the lead's note at ticks 2880-3840, so a note is cut
#define FRAME_TRACK_ON (FRAME_PLAY + 300)	// while the lead's note at ticks 4800-5760 plays, which stays silent: a track turned on plays from its next note

// The song's play.
#define FIRST_SLOT 0

// The tempo change (test 2): 8.8 fixed point, 1.5 times as fast (scsp/song.h).
#define TEMPO_FAST 0x0180

// The track change (test 3): track 1, the lead of make_song.py.
#define TRACK_LEAD 1

static scsp_sound_song_t _song;

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_SCREEN_ADDR, BACK_COLOR);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	volatile uint32_t *const results = RESULTS;

	scsp_sound_init();

	for (uint32_t i = 0; i < RESULTS_SIZE; i++) {
		results[i] = 0;
	}
	results[RES_MAGIC] = MAGIC;
	results[RES_TEST] = SONG_TEST;
	results[RES_FRAME_PLAY] = EVENT_NONE;
	results[RES_FRAME_CHANGE1] = EVENT_NONE;
	results[RES_FRAME_CHANGE2] = EVENT_NONE;

	results[RES_FREE_BEFORE] = scsp_sound_free_get();

	results[RES_ERR_LOAD] = (uint32_t)scsp_sound_song_load(&_song, song, SONG_SIZE);
	results[RES_SONG_ADDR] = _song.address;
	results[RES_SONG_SIZE] = _song.size;
	results[RES_VOICES] = _song.voices;
	results[RES_TRACKS] = _song.tracks;
	results[RES_FREE_AFTER] = scsp_sound_free_get();

	uint32_t sent = 0;
	bool play_sent = false;
	bool change1_sent = false;
	bool change2_sent = false;

	for (uint32_t frame = 0; ; frame++) {
		vdp2_sync();
		vdp2_sync_wait();

		if (!play_sent && (frame == FRAME_PLAY) && (SONG_TEST != 4)) {
			int32_t err = scsp_sound_song_play(&_song, FIRST_SLOT, false);

			results[RES_FRAME_PLAY] = frame;
			results[RES_ERR_PLAY] = (uint32_t)err;
			if (err == SCSP_SOUND_OK) {
				sent++;
			}
			play_sent = true;
		}

		if (!change1_sent && (SONG_TEST == 2) && (frame == FRAME_TEMPO)) {
			int32_t err = scsp_sound_song_tempo_set(TEMPO_FAST);

			results[RES_FRAME_CHANGE1] = frame;
			results[RES_ERR_CHANGE1] = (uint32_t)err;
			if (err == SCSP_SOUND_OK) {
				sent++;
			}
			change1_sent = true;
		} else if (!change1_sent && (SONG_TEST == 3) && (frame == FRAME_TRACK_OFF)) {
			int32_t err = scsp_sound_song_tracks_set(1u << TRACK_LEAD);

			results[RES_FRAME_CHANGE1] = frame;
			results[RES_ERR_CHANGE1] = (uint32_t)err;
			if (err == SCSP_SOUND_OK) {
				sent++;
			}
			change1_sent = true;
		}

		if (!change2_sent && (SONG_TEST == 3) && (frame == FRAME_TRACK_ON)) {
			int32_t err = scsp_sound_song_tracks_set(0);

			results[RES_FRAME_CHANGE2] = frame;
			results[RES_ERR_CHANGE2] = (uint32_t)err;
			if (err == SCSP_SOUND_OK) {
				sent++;
			}
			change2_sent = true;
		}

		// Each test's commands: 1 the play; 2 the play and the tempo; 3 the play, the track off and the track on;
		// 4 none.
		bool all_sent = (SONG_TEST == 4) || (play_sent && (SONG_TEST == 1 || change1_sent) && (SONG_TEST != 3 || change2_sent));
		if (all_sent) {
			results[RES_PHASE] = PHASE_DONE;
		}

		results[RES_SENT] = sent;
		results[RES_FRAME_NOW] = frame;
		results[RES_DONE] = scsp_sound_done_get();
	}
}
