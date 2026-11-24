/**
 *    Name:         main.c
 *    Description:  The sound test (#106): generates two samples, loads them into sound RAM after Janus's
 *                  68000 driver and plays them through it with the scsp_sound_* API, recording what the
 *                  calls returned in VDP2 VRAM for sound_pcm.py.
 *    Version:      0.1.1
 *    Created:      23-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Built five times (CMakeLists.txt), SOUND_TEST 1 to 5: 1 a 16-bit sample on slot 0, then its level
 *    and its pan changed, then stopped; 2 the same with an 8-bit sample; 3 both at once on slots 0 and 1,
 *    stopped one after the other; 4 the control, 1 without the play; 5 the control, 1 with the 68000
 *    stopped right after the driver is loaded, so the commands are queued and nobody takes them.
 */

#include <janus.h>

#ifndef SOUND_TEST
#error "SOUND_TEST must be defined to 1, 2, 3, 4, or 5"
#elif (SOUND_TEST < 1) || (SOUND_TEST > 5)
#error "SOUND_TEST must be 1, 2, 3, 4, or 5"
#endif

// The back screen, which shows through everything: the frame is this colour, so a frame that is it means
// the program ran.
#define BACK_COLOR RGB1555(1, 0, 0, 16)

// The back screen's colour word: the last word of VDP2 VRAM, as the pcm sample has it.
#define BACK_SCREEN_ADDR VDP2_VRAM_ADDR(3, 0x01FFFE)

// The results, in VDP2 VRAM at VDP2_VRAM_ADDR(2, 0), where sound_pcm.py reads them from the emulator's
// vdp2-vram.bin: the program shows nothing from VRAM, so they disturb nothing.
#define RESULTS_ADDR VDP2_VRAM_ADDR(2, 0)
#define RESULTS_SIZE 32
#define RESULTS ((volatile uint32_t *)RESULTS_ADDR)

// The results' indices.
#define RES_MAGIC 0
#define RES_TEST 1
#define RES_FREE_BEFORE 2
#define RES_ERR_BIG16 3
#define RES_ERR_BIG8 4
#define RES_FREE_AFTER 5
#define RES_ERR_LOAD16 6
#define RES_ADDR16 7
#define RES_ERR_LOAD8 8
#define RES_ADDR8 9
#define RES_FREE_END 10
#define RES_SENT 11
#define RES_FAILED 12
#define RES_PHASE 13
#define RES_FRAME_NOW 14
#define RES_DONE_AT_END 15
#define RES_EVENT_BASE 16
#define RES_EVENT_COUNT 8
#define RES_EVENTS 24
#define RES_ERR_FILL 25
#define RES_ADDR_FILL 26
#define RES_FREE_FULL 27

// The results' values.
#define MAGIC 0x534E4431 // "SND1"
#define PHASE_DONE 0x00D0D0D0
#define EVENT_NONE 0xFFFFFFFF

// The samples.
#define L16 60000
#define P16 200
#define L8 50000
#define P8 128

// The S16 waveform parameters.
#define S16_RISE_END 150
#define S16_RISE_START -24000
#define S16_RISE_STEP 320
#define S16_FALL_START 24000
#define S16_FALL_STEP 960

// The S8 waveform parameters.
#define S8_RISE_END 96
#define S8_RISE_STEP 2
#define S8_RISE_START -96
#define S8_FALL_START 96
#define S8_FALL_STEP 6

// The plays (ST-077-R2 p. 73: the rate is 2^OCT * (1024 + FNS) / 1024 of the sample's own): S16 at 0.75,
// S8 at 0.625, so each plays for longer than the test's 90 frames before it runs out of samples.
#define OCT_P16 (-1)
#define FNS_P16 512
#define OCT_P8 (-1)
#define FNS_P8 256

// TL (ST-077-R2 p. 72, Table 4.18) and DIPAN (p. 86, Table 4.28).
#define LEVEL_FULL 0x00		// TL 0: no attenuation
#define LEVEL_HALF 0x10		// TL bit 4: 6 dB down, amplitude 1/2
#define PAN_CENTRE 0x00		// both channels at 0 dB
#define PAN_RIGHT_9DB 0x13	// the right 9 dB down, the left at 0 dB
#define PAN_RIGHT_ONLY 0x0F	// the left gets nothing, the right 0 dB

// The slots.
#define SLOT_A 0
#define SLOT_B 1

// The frames (counted from the first pass of the frame loop) of the commands, 30 apart: half a second of
// sound between two changes, for sound_analysis.py's windows.
#define FRAME_PLAY 10
#define FRAME_SECOND 40
#define FRAME_THIRD 70
#define FRAME_FOURTH 100

// The frames after the last command at which PHASE is set to DONE: the release and some silence after it.
#define DONE_DELAY 30

enum command_op {
	COMMAND_PLAY16,
	COMMAND_PLAY8,
	COMMAND_LEVEL,
	COMMAND_STOP
};

struct command {
	uint32_t frame;
	enum command_op op;
	uint8_t slot;
	uint8_t level;
	uint8_t pan;
};

// Each test's commands, in the order they are sent; sound_analysis.py expects these.
static const struct command _commands[] = {
#if SOUND_TEST == 1 || SOUND_TEST == 5
	{ FRAME_PLAY, COMMAND_PLAY16, SLOT_A, LEVEL_FULL, PAN_RIGHT_9DB },
	{ FRAME_SECOND, COMMAND_LEVEL, SLOT_A, LEVEL_HALF, PAN_RIGHT_9DB },
	{ FRAME_THIRD, COMMAND_LEVEL, SLOT_A, LEVEL_HALF, PAN_RIGHT_ONLY },
	{ FRAME_FOURTH, COMMAND_STOP, SLOT_A, 0, 0 },
#elif SOUND_TEST == 2
	{ FRAME_PLAY, COMMAND_PLAY8, SLOT_A, LEVEL_FULL, PAN_RIGHT_9DB },
	{ FRAME_SECOND, COMMAND_LEVEL, SLOT_A, LEVEL_HALF, PAN_RIGHT_9DB },
	{ FRAME_THIRD, COMMAND_LEVEL, SLOT_A, LEVEL_HALF, PAN_RIGHT_ONLY },
	{ FRAME_FOURTH, COMMAND_STOP, SLOT_A, 0, 0 },
#elif SOUND_TEST == 3
	{ FRAME_PLAY, COMMAND_PLAY16, SLOT_A, LEVEL_HALF, PAN_CENTRE },
	{ FRAME_PLAY, COMMAND_PLAY8, SLOT_B, LEVEL_HALF, PAN_CENTRE },
	{ FRAME_SECOND, COMMAND_STOP, SLOT_B, 0, 0 },
	{ FRAME_THIRD, COMMAND_STOP, SLOT_A, 0, 0 },
#elif SOUND_TEST == 4
	// Test 1's, without the play.
	{ FRAME_SECOND, COMMAND_LEVEL, SLOT_A, LEVEL_HALF, PAN_RIGHT_9DB },
	{ FRAME_THIRD, COMMAND_LEVEL, SLOT_A, LEVEL_HALF, PAN_RIGHT_ONLY },
	{ FRAME_FOURTH, COMMAND_STOP, SLOT_A, 0, 0 },
#endif
};

#define COMMAND_COUNT (sizeof(_commands) / sizeof(_commands[0]))

// The fill: one more 8-bit sample, as long as all the sound RAM left after S16 and S8 less the ring the API
// reserves after a sample longer than a slot reaches (scsp.h, #175), so that it fits exactly (the API takes it
// with its ring and leaves 0 bytes free) and covers every byte the DSP's ring buffer can reach:
// the BIOS leaves its DSP program writing at RBP 0x30000 (scsp_sound_init()), which a fill that comes through
// unchanged shows stopped. FILL_MAX is more than the room left after the driver and the two samples (sound
// RAM's 512 KB less 120,000 and 50,000 bytes), and the pattern is sound_analysis.py's.
#define FILL_MAX 0x56000
// The fill's ring: SCSP_SOUND_RING_SAMPLES bytes for an 8-bit sample, rounded up to the 4 bytes the API aligns
// every sample and ring to (scsp_sound_sample_load(), docs/decisions.md #106). It lies past the fill's end, beyond
// the DSP's ring buffer at 0x30000-0x3FFFF.
#define SAMPLE_ALIGN 4
#define FILL_RING_ROOM ((SCSP_SOUND_RING_SAMPLES + (SAMPLE_ALIGN - 1)) & ~(SAMPLE_ALIGN - 1))
#define FILL_MUL 7
#define FILL_ADD 3

// The samples' data, generated here, in .bss (work RAM).
static int16_t _s16[L16];
static int8_t _s8[L8];
static uint8_t _fill[FILL_MAX];

static scsp_sound_sample_t _sample16;
static scsp_sound_sample_t _sample8;
static scsp_sound_sample_t _sample_fill;

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_SCREEN_ADDR, BACK_COLOR);
	vdp2_tvmd_display_set();
}

static void
_samples_generate(void)
{
	// S16: a period of P16 samples, rising for S16_RISE_END and falling for the rest: not symmetric, so a
	// sample played backwards, or with its bytes swapped, has another shape.
	for (uint32_t i = 0; i < L16; i++) {
		const int32_t k = (int32_t)(i % P16);

		_s16[i] = (int16_t)((k < S16_RISE_END) ? S16_RISE_START + S16_RISE_STEP * k :
		    S16_FALL_START - S16_FALL_STEP * (k - S16_RISE_END));
	}

	// S8: the same idea in 8 bits, with another period and slopes.
	for (uint32_t i = 0; i < L8; i++) {
		const int32_t k = (int32_t)(i % P8);

		_s8[i] = (int8_t)((k < S8_RISE_END) ? S8_RISE_START + S8_RISE_STEP * k :
		    S8_FALL_START - S8_FALL_STEP * (k - S8_RISE_END));
	}
}

static int32_t
_command_send(const struct command *command)
{
	scsp_sound_play_t play = {
		.level = command->level,
		.pan = command->pan,
		.loop = false,
		.loop_start = 0
	};

	switch (command->op) {
#if SOUND_TEST != 4
	// The silent control has no play call at all, not only none in its table.
	case COMMAND_PLAY16:
		play.oct = OCT_P16;
		play.fns = FNS_P16;
		return scsp_sound_play(command->slot, &_sample16, &play);
	case COMMAND_PLAY8:
		play.oct = OCT_P8;
		play.fns = FNS_P8;
		return scsp_sound_play(command->slot, &_sample8, &play);
#else
	case COMMAND_PLAY16:
	case COMMAND_PLAY8:
		(void)play;
		break;
#endif
	case COMMAND_LEVEL:
		return scsp_sound_level_set(command->slot, command->level, command->pan);
	case COMMAND_STOP:
		return scsp_sound_stop(command->slot);
	}

	return SCSP_SOUND_ERROR_ARGUMENT;
}

void
main(void)
{
	volatile uint32_t *const results = RESULTS;

	scsp_sound_init();

#if SOUND_TEST == 5
	// The stopped control: the driver is loaded, and the 68000 stops before it can take any command.
	smpc_smc_sndoff_call();
#endif

	for (uint32_t i = 0; i < RESULTS_SIZE; i++) {
		results[i] = 0;
	}
	for (uint32_t i = 0; i < RES_EVENT_COUNT; i++) {
		results[RES_EVENT_BASE + i] = EVENT_NONE;
	}
	results[RES_MAGIC] = MAGIC;
	results[RES_TEST] = SOUND_TEST;
	results[RES_EVENTS] = COMMAND_COUNT;

	// The refusals: one sample more than the room left, in each width. The data is never read: the API
	// refuses before it copies.
	const uint32_t free_before = scsp_sound_free_get();

	results[RES_FREE_BEFORE] = free_before;
	results[RES_ERR_BIG16] = (uint32_t)scsp_sound_sample_load(&_sample16, _s16, free_before / 2 + 1, false);
	results[RES_ERR_BIG8] = (uint32_t)scsp_sound_sample_load(&_sample8, _s16, free_before + 1, true);
	results[RES_FREE_AFTER] = scsp_sound_free_get();

	_samples_generate();
	results[RES_ERR_LOAD16] = (uint32_t)scsp_sound_sample_load(&_sample16, _s16, L16, false);
	results[RES_ADDR16] = _sample16.address;
	results[RES_ERR_LOAD8] = (uint32_t)scsp_sound_sample_load(&_sample8, _s8, L8, true);
	results[RES_ADDR8] = _sample8.address;
	results[RES_FREE_END] = scsp_sound_free_get();

	// The fill, exactly the room left with its ring (FILL_MAX more than it: the load of all of it is refused,
	// and the results show it).
	const uint32_t fill_room = results[RES_FREE_END] - FILL_RING_ROOM;
	const uint32_t fill_length = (fill_room < FILL_MAX) ? fill_room : FILL_MAX;

	for (uint32_t i = 0; i < fill_length; i++) {
		_fill[i] = (uint8_t)(i * FILL_MUL + FILL_ADD);
	}
	results[RES_ERR_FILL] = (uint32_t)scsp_sound_sample_load(&_sample_fill, _fill, fill_length, true);
	results[RES_ADDR_FILL] = _sample_fill.address;
	results[RES_FREE_FULL] = scsp_sound_free_get();

	const uint32_t done_frame = _commands[COMMAND_COUNT - 1].frame + DONE_DELAY;
	uint32_t next = 0;

	for (uint32_t frame = 0; ; frame++) {
		vdp2_sync();
		vdp2_sync_wait();

		while ((next < COMMAND_COUNT) && (_commands[next].frame == frame)) {
			if (_command_send(&_commands[next]) == SCSP_SOUND_OK) {
				results[RES_SENT]++;
			} else {
				results[RES_FAILED]++;
			}
			results[RES_EVENT_BASE + next] = frame;
			next++;
		}

		if (frame == done_frame) {
			results[RES_DONE_AT_END] = scsp_sound_done_get();
			results[RES_PHASE] = PHASE_DONE;
		}
		results[RES_FRAME_NOW] = frame;
	}
}
