/**
 *    Name:         main.c
 *    Description:  The replay test (#403): a sound played on slot 0, stopped while the slot's CA is past 0, and
 *                  played again on slot 0 (the left) at the same time as on slot 1, which never played (the right),
 *                  through Janus's 68000 driver; sound_replay.py checks in the emulator's audio that both channels
 *                  start from the sound's first sample. What the calls returned and when goes in VDP2 VRAM.
 *    Version:      0.1.0
 *    Created:      02-12-2026
 *    Modified:     02-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Built for SOUND_REPLAY_TEST 1, a sample longer than a slot reaches, streamed through its ring (#175: CA 0 and 1),
 *    and 2, a feed for each slot (#17: CA 0 to FEED_BLOCKS - 1), each with four builds of the driver (CMakeLists.txt). The play is
 *    stopped in the ring's block STOP_BLOCK, so the last CA the driver read of slot 0 is that block's number: what a
 *    console whose CA kept the last play's after a key on would give at the replay's start (driver.c's model).
 */

#include <janus.h>

#ifndef SOUND_REPLAY_TEST
#error "SOUND_REPLAY_TEST must be defined to 1 or 2"
#elif (SOUND_REPLAY_TEST < 1) || (SOUND_REPLAY_TEST > 2)
#error "SOUND_REPLAY_TEST must be 1 or 2"
#endif

// The back screen, which shows through everything: a frame of this colour means the program ran.
#define BACK_COLOR RGB1555(1, 0, 16, 0)

// The back screen's colour word: the last word of VDP2 VRAM.
#define BACK_SCREEN_ADDR VDP2_VRAM_ADDR(3, 0x01FFFE)

// The results, in VDP2 VRAM at VDP2_VRAM_ADDR(2, 0), where sound_replay.py reads them from the emulator's
// vdp2-vram.bin: nothing is shown from there.
#define RESULTS_ADDR VDP2_VRAM_ADDR(2, 0)
#define RESULTS_SIZE 32
#define RESULTS ((volatile uint32_t *)RESULTS_ADDR)

// The results' indices (sound_replay.py's IDX_*).
#define RES_MAGIC 0
#define RES_TEST 1
#define RES_FREE_BEFORE 2
#define RES_FREE_AFTER 3
#define RES_ERR_SETUP 4		// the first error of a load or of the feed's alloc, or SCSP_SOUND_OK
#define RES_FAILED 5		// the calls that returned an error other than SCSP_SOUND_ERROR_NOT_READY
#define RES_FRAME_FIRST 6	// the frame the first play was keyed on (its command sent)
#define RES_FRAME_STOP 7	// the frame it was stopped
#define RES_FRAME_REPLAY 8	// the frame the replay was keyed on
#define RES_PHASE 9
#define RES_FRAME_NOW 10
#define RES_DONE 11		// scsp_sound_done_get()
#define RES_WRITTEN 12		// test 2: the replay's samples written, the fewer of the two feeds'
#define RES_UNDERRUNS 13	// test 2: the replay's underruns while it had samples left to write (after them, the
				// slot coming near the end of what was written counts as one)

// The results' values.
#define MAGIC 0x52504C31	// "RPL1"
#define PHASE_REPLAYED 0x00D0D0D0

// The sound: the LCG's 16-bit samples (sound_stream_analysis.py's lcg_samples with SEED and 16 bits).
#define N_SAMPLES 70000
#define LCG_MUL 1103515245u
#define LCG_ADD 12345u
#define SEED 0x40340340u
// Test 2 writes the first N_FEED of them to the feed, then nothing: the slots play silence after.
#define N_FEED 40000

// The plays' rate, as sound_stream's 16-bit one (ST-077-R2 p. 73: 2^OCT * (1024 + FNS) / 1024 = 0.75): not 1, where
// the interpolated sample and the one at the phase's integer part are the same and sound_replay.py's check couldn't
// tell that the slot interpolates (sound_analysis.model_failures).
#define OCT_PLAY (-1)
#define FNS_PLAY 512

// TL (ST-077-R2 p. 72, Table 4.18) and DIPAN (p. 86, Table 4.28): slot 0 on the left only, slot 1 on the right only,
// so the WAV's two channels are the two slots.
#define LEVEL_FULL 0x00
#define PAN_LEFT_ONLY 0x1F
#define PAN_RIGHT_ONLY 0x0F

#define SLOT_REPLAYED 0
#define SLOT_NEW 1

// Each feed's ring: 6 blocks of SCSP_SOUND_RING_BLOCK samples, CA 0 to 5.
#define FEED_BLOCKS 6

// The frames, counted from the frame loop's first pass. The first play's command goes at FRAME_FIRST (test 2: the
// feed's open, and its key on once the driver has cleared the ring, some frames later). It is stopped STOP_AFTER frames after its key on, in
// the ring's block STOP_BLOCK: test 1 at 11 frames, 8,085 outputs at 0.75, the sample's 6,063rd, block 1 (4,096 to
// 8,191); test 2 at 18 frames, 13,230 outputs, its 9,922nd, block 2 (8,192 to 12,287). Both are 3 frames or more
// from the block's edges. The replay goes REPLAY_AFTER frames after the stop: the stop's release is over by then, so
// the replay starts from silence.
#define FRAME_FIRST 10
#if SOUND_REPLAY_TEST == 1
#define STOP_AFTER 11
#else
#define STOP_AFTER 18
#endif
#define REPLAY_AFTER 6

static uint32_t
_lcg_step(uint32_t *x)
{
	*x = *x * LCG_MUL + LCG_ADD;
	return *x;
}

// The sound, in work RAM's .bss.
static int16_t _samples[N_SAMPLES];

static void
_samples_generate(void)
{
	uint32_t x = SEED;

	for (uint32_t i = 0; i < N_SAMPLES; i++) {
		_samples[i] = (int16_t)(_lcg_step(&x) >> 16);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_SCREEN_ADDR, BACK_COLOR);
	vdp2_tvmd_display_set();
}

static uint32_t _failed;

static void
_count(int32_t error)
{
	if ((error != SCSP_SOUND_OK) && (error != SCSP_SOUND_ERROR_NOT_READY)) {
		_failed++;
	}
}

static void
_play_set(scsp_sound_play_t *play, uint8_t pan)
{
	play->oct = OCT_PLAY;
	play->fns = FNS_PLAY;
	play->level = LEVEL_FULL;
	play->pan = pan;
	play->loop = false;
	play->loop_start = 0;
}

#if SOUND_REPLAY_TEST == 1

// Two copies of the sound, each its own ring: a long sample streams on one slot at a time (scsp.h).
static scsp_sound_sample_t _sample_replayed;
static scsp_sound_sample_t _sample_new;

static int32_t
_setup(void)
{
	const int32_t a = scsp_sound_sample_load(&_sample_replayed, _samples, N_SAMPLES, false);
	const int32_t b = scsp_sound_sample_load(&_sample_new, _samples, N_SAMPLES, false);

	return (a != SCSP_SOUND_OK) ? a : b;
}

// The frame's step of the test: the first play, its stop, the replay beside the new slot's play.
static void
_frame(uint32_t frame, volatile uint32_t *results)
{
	scsp_sound_play_t play;

	if (frame == FRAME_FIRST) {
		_play_set(&play, PAN_LEFT_ONLY);
		_count(scsp_sound_play(SLOT_REPLAYED, &_sample_replayed, &play));
		results[RES_FRAME_FIRST] = frame;
	} else if (frame == FRAME_FIRST + STOP_AFTER) {
		_count(scsp_sound_stop(SLOT_REPLAYED));
		results[RES_FRAME_STOP] = frame;
	} else if (frame == FRAME_FIRST + STOP_AFTER + REPLAY_AFTER) {
		_play_set(&play, PAN_LEFT_ONLY);
		_count(scsp_sound_play(SLOT_REPLAYED, &_sample_replayed, &play));
		_play_set(&play, PAN_RIGHT_ONLY);
		_count(scsp_sound_play(SLOT_NEW, &_sample_new, &play));
		results[RES_FRAME_REPLAY] = frame;
		results[RES_PHASE] = PHASE_REPLAYED;
	}
}

#else

// Two mono feeds, each with its own ring and its own counters: one for slot 0, played and replayed, one for slot 1,
// keyed on beside the replay. Not one stereo feed: the SH-2 writes a feed's channels by its first one's counters
// (scsp_feed.c), so a driver that lost slot 0's blocks would make the writer lose slot 1's too.
typedef struct replay_feed {
	scsp_sound_feed_t feed;
	uint8_t slot;
	uint8_t pan;
	bool open;
	bool keyed;
	uint32_t written;	// the sound's samples written, from its first
} replay_feed_t;

static replay_feed_t _feeds[2] = {
	{ .slot = SLOT_REPLAYED, .pan = PAN_LEFT_ONLY },
	{ .slot = SLOT_NEW, .pan = PAN_RIGHT_ONLY },
};
#define FEED_REPLAYED (&_feeds[0])
#define FEED_NEW (&_feeds[1])

static uint32_t _frame_keyed;

static int32_t
_setup(void)
{
	for (uint32_t i = 0; i < 2; i++) {
		const int32_t error = scsp_sound_feed_alloc(&_feeds[i].feed, 1, FEED_BLOCKS);

		if (error != SCSP_SOUND_OK) {
			return error;
		}
	}
	return SCSP_SOUND_OK;
}

// Write what the feed takes of the sound, up to N_FEED.
static void
_feed_write(replay_feed_t *f)
{
	const int16_t *const from[1] = { &_samples[f->written] };
	uint32_t count = N_FEED - f->written;
	const uint32_t room = scsp_sound_feed_room_get(&f->feed);

	if (count > room) {
		count = room;
	}
	if (count != 0) {
		f->written += scsp_sound_feed_write(&f->feed, from, count);
	}
}

// Open the feed on its slot, from the sound's start.
static void
_feed_open(replay_feed_t *f)
{
	f->written = 0;
	f->keyed = false;
	f->open = true;
	_count(scsp_sound_feed_open(&f->feed, f->slot, 1));
}

// Whether the feed can be keyed on now: two blocks written (scsp.h: with less, what is written after begins two
// blocks past the start) and the ring cleared (room for the whole ring before the key on).
static bool
_feed_ready(replay_feed_t *f)
{
	return f->open && !f->keyed && (f->written >= 2 * SCSP_SOUND_RING_BLOCK)
	    && (f->written + scsp_sound_feed_room_get(&f->feed) >= (uint32_t)FEED_BLOCKS * SCSP_SOUND_RING_BLOCK);
}

static void
_feed_start(replay_feed_t *f)
{
	scsp_sound_play_t play;

	_play_set(&play, f->pan);
	_count(scsp_sound_feed_start(&f->feed, &play));
	f->keyed = true;
}

static void
_frame(uint32_t frame, volatile uint32_t *results)
{
	if (frame == FRAME_FIRST) {
		_feed_open(FEED_REPLAYED);
	}
	if ((results[RES_FRAME_FIRST] != 0) && (results[RES_FRAME_STOP] == 0) && (frame == _frame_keyed + STOP_AFTER)) {
		_count(scsp_sound_feed_stop(&FEED_REPLAYED->feed));
		FEED_REPLAYED->open = false;
		results[RES_FRAME_STOP] = frame;
	} else if ((results[RES_FRAME_STOP] != 0) && (frame == results[RES_FRAME_STOP] + REPLAY_AFTER)) {
		_feed_open(FEED_REPLAYED);
		_feed_open(FEED_NEW);
	}

	const bool more = (FEED_REPLAYED->written < N_FEED);

	for (uint32_t i = 0; i < 2; i++) {
		if (_feeds[i].open) {
			_feed_write(&_feeds[i]);
		}
	}

	if (results[RES_FRAME_STOP] == 0) {
		// The first play, slot 0 alone.
		if (_feed_ready(FEED_REPLAYED)) {
			_feed_start(FEED_REPLAYED);
			_frame_keyed = frame;
			results[RES_FRAME_FIRST] = frame;
		}
	} else if (_feed_ready(FEED_REPLAYED) && _feed_ready(FEED_NEW)) {
		// The replay and the new slot's play, keyed on by two commands one after the other in the same frame.
		_feed_start(FEED_REPLAYED);
		_feed_start(FEED_NEW);
		results[RES_FRAME_REPLAY] = frame;
		results[RES_PHASE] = PHASE_REPLAYED;
	}

	if (FEED_NEW->open) {
		results[RES_WRITTEN] = (FEED_REPLAYED->written < FEED_NEW->written) ? FEED_REPLAYED->written
		    : FEED_NEW->written;
		if (more) {
			results[RES_UNDERRUNS] = FEED_REPLAYED->feed.underruns + FEED_NEW->feed.underruns;
		}
	}
}

#endif

void
main(void)
{
	volatile uint32_t *const results = RESULTS;

	scsp_sound_init();

	for (uint32_t i = 0; i < RESULTS_SIZE; i++) {
		results[i] = 0;
	}
	results[RES_MAGIC] = MAGIC;
	results[RES_TEST] = SOUND_REPLAY_TEST;
	results[RES_FREE_BEFORE] = scsp_sound_free_get();

	_samples_generate();
	results[RES_ERR_SETUP] = (uint32_t)_setup();
	results[RES_FREE_AFTER] = scsp_sound_free_get();

	for (uint32_t frame = 0; ; frame++) {
		vdp2_sync();
		vdp2_sync_wait();

		_frame(frame, results);

		results[RES_FAILED] = _failed;
		results[RES_FRAME_NOW] = frame;
		results[RES_DONE] = scsp_sound_done_get();
	}
}
