/**
 *    Name:         main.c
 *    Description:  The song test (#107): loads a song image into sound RAM after Janus's 68000 driver and plays
 *                  it through it with the scsp_sound_song_* API, recording what the calls returned in VDP2 VRAM
 *                  for song.py.
 *    Version:      0.2.0
 *    Created:      25-11-2026
 *    Modified:     05-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Built five times (CMakeLists.txt), SONG_TEST 1 to 5: 1 the song as written; 2 the song with its tempo set to
 *    1.5x at FRAME_TEMPO; 3 the song with track 1 off at FRAME_TRACK_OFF and on again at FRAME_TRACK_ON; 4 the
 *    control, the song loaded but never played; 5 the song as written while a stereo feed plays on two slots the song
 *    doesn't use (#17): the driver clears the feed's blocks in the same loop that answers the song's ticks, so this
 *    is the run that shows whether the notes move when a feed plays.
 */

#include <janus.h>

#include "song.h"

#ifndef SONG_TEST
#error "SONG_TEST must be defined to 1, 2, 3, or 4"
#elif (SONG_TEST < 1) || (SONG_TEST > 5)
#error "SONG_TEST must be 1, 2, 3, 4 or 5"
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
#define RES_FEED_ERR 19		// test 5: the first error of the feed's alloc, open or start, or SCSP_SOUND_OK
#define RES_FRAME_FEED 20	// test 5: the frame the feed was keyed on, EVENT_NONE before
#define RES_FEED_UNDERRUNS 21	// test 5: the times the feed ran out of sound (scsp.h), 0 if it played all along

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

// The feed (test 5): stereo on the last two slots, which the song's voices from FIRST_SLOT don't reach (song.py checks it), 8 blocks a
// channel (scsp.h's own example, 128 KB). Its sound is a sawtooth of FEED_PERIOD samples, FEED_STEP apart, a quarter of
// full scale: what it sounds like doesn't matter to the 68000, which clears every block the same, but a silent feed
// couldn't be told from one that never played in the audio.
#define FEED_SLOT 30
#define FEED_CHANNELS 2
#define FEED_BLOCKS 8
#define FEED_PERIOD 128
#define FEED_STEP 128
#define FEED_LEVEL 0x10
// The most samples one write takes, from a sawtooth buffer this long plus a period. The program fills all the room
// the feed has at every frame, far more than the 735 samples a frame plays, so the feed never runs out.
#define FEED_CHUNK 1024

static scsp_sound_song_t _song;

#if SONG_TEST == 5
static scsp_sound_feed_t _feed;
static int16_t _saw[FEED_CHUNK + FEED_PERIOD];
static uint32_t _saw_phase;
static bool _feed_open;
static bool _feed_keyed;
static uint32_t _feed_written;

// Count the commands a call queued, or keep its error in the results if it is the first.
static void
_feed_count(volatile uint32_t *results, int32_t err, uint32_t *sent, uint32_t commands)
{
	if (err == SCSP_SOUND_OK) {
		*sent += commands;
	} else if (results[RES_FEED_ERR] == SCSP_SOUND_OK) {
		results[RES_FEED_ERR] = (uint32_t)err;
	}
}

// The frame's part of the feed: open it at the first frame, write what it takes, key it on once the driver has
// cleared its ring and two blocks are written (scsp.h).
static void
_feed_frame(uint32_t frame, volatile uint32_t *results, uint32_t *sent)
{
	if (!_feed_open) {
		for (uint32_t i = 0; i < FEED_CHUNK + FEED_PERIOD; i++) {
			_saw[i] = (int16_t)((int32_t)(i % FEED_PERIOD) * FEED_STEP - (FEED_PERIOD * FEED_STEP) / 2);
		}
		// The alloc queues nothing; the open a command a channel (scsp.h).
		_feed_count(results, scsp_sound_feed_alloc(&_feed, FEED_CHANNELS, FEED_BLOCKS), sent, 0);
		_feed_count(results, scsp_sound_feed_open(&_feed, FEED_SLOT, FEED_CHANNELS), sent, FEED_CHANNELS);
		_feed_open = true;
		return;
	}

	uint32_t room = scsp_sound_feed_room_get(&_feed);
	while (room != 0) {
		uint32_t count = (room < FEED_CHUNK) ? room : FEED_CHUNK;
		const int16_t *const from[FEED_CHANNELS] = { &_saw[_saw_phase], &_saw[_saw_phase] };
		const uint32_t took = scsp_sound_feed_write(&_feed, from, count);

		if (took == 0) {
			break;
		}
		_feed_written += took;
		_saw_phase = (_saw_phase + took) % FEED_PERIOD;
		room -= took;
	}

	if (!_feed_keyed && (_feed_written >= 2 * SCSP_SOUND_RING_BLOCK)) {
		scsp_sound_play_t play = {
			.oct = 0, .fns = 0, .level = FEED_LEVEL, .pan = 0, .loop = false, .loop_start = 0
		};
		const int32_t err = scsp_sound_feed_start(&_feed, &play);

		// One command keys both slots on (scsp.h); NOT_READY until the driver has cleared the ring.
		if (err == SCSP_SOUND_OK) {
			_feed_keyed = true;
			results[RES_FRAME_FEED] = frame;
		}
		if (err != SCSP_SOUND_ERROR_NOT_READY) {
			_feed_count(results, err, sent, 1);
		}
	}
	results[RES_FEED_UNDERRUNS] = _feed.underruns;
}
#endif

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
	results[RES_FEED_ERR] = SCSP_SOUND_OK;
	results[RES_FRAME_FEED] = EVENT_NONE;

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

#if SONG_TEST == 5
		_feed_frame(frame, results, &sent);
		// The song starts once the feed plays, at FRAME_PLAY or the first frame after it that it does.
		const bool play_now = (frame >= FRAME_PLAY) && _feed_keyed;
#else
		const bool play_now = (frame == FRAME_PLAY) && (SONG_TEST != 4);
#endif
		if (!play_sent && play_now) {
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

		// Each test's commands: 1 and 5 the play; 2 the play and the tempo; 3 the play, the track off and the track
		// on; 4 none.
		bool all_sent = (SONG_TEST == 4) || (play_sent && (SONG_TEST == 1 || SONG_TEST == 5 || change1_sent) && (SONG_TEST != 3 || change2_sent));
		if (all_sent) {
			results[RES_PHASE] = PHASE_DONE;
		}

		results[RES_SENT] = sent;
		results[RES_FRAME_NOW] = frame;
		results[RES_DONE] = scsp_sound_done_get();
	}
}
