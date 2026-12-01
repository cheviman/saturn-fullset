/**
 *    Name:         main.c
 *    Description:  The sound stream test (#175): generates two samples longer than a slot reaches (100,000
 *                  16-bit and 150,000 8-bit), loads them into sound RAM after Janus's 68000 driver and plays
 *                  them through it with the scsp_sound_* API, recording what the calls returned in VDP2 VRAM
 *                  for sound_stream.py.
 *    Version:      0.2.0
 *    Created:      23-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Built five times (CMakeLists.txt), SOUND_STREAM_TEST 1 to 5: 1 a 16-bit sample in one pass; 2 an 8-bit
 *    sample looped; 3 both at once on slots 0 and 1; 4 the control, the first part of the 16-bit sample only,
 *    played straight; 5 the control of the interpolation (#376), the 16-bit sample in one pass as a slot that
 *    doesn't interpolate would play it.
 */

#include <janus.h>

#ifndef SOUND_STREAM_TEST
#error "SOUND_STREAM_TEST must be defined to 1, 2, 3, 4, or 5"
#elif (SOUND_STREAM_TEST < 1) || (SOUND_STREAM_TEST > 5)
#error "SOUND_STREAM_TEST must be 1, 2, 3, 4, or 5"
#endif

// The back screen, which shows through everything: the frame is this colour, so a frame that is it means
// the program ran.
#define BACK_COLOR RGB1555(1, 0, 0, 16)

// The back screen's colour word: the last word of VDP2 VRAM, as the pcm sample has it.
#define BACK_SCREEN_ADDR VDP2_VRAM_ADDR(3, 0x01FFFE)

// The results, in VDP2 VRAM at VDP2_VRAM_ADDR(2, 0), where sound_stream.py reads them from the emulator's
// vdp2-vram.bin: the program shows nothing from VRAM, so they disturb nothing.
#define RESULTS_ADDR VDP2_VRAM_ADDR(2, 0)
#define RESULTS_SIZE 32
#define RESULTS ((volatile uint32_t *)RESULTS_ADDR)

// The results' indices.
#define RES_MAGIC 0
#define RES_TEST 1
#define RES_FREE_BEFORE 2
#define RES_ERR_LOAD16 3
#define RES_ADDR16 4
#define RES_RING16 5
#define RES_ERR_LOAD8 6
#define RES_ADDR8 7
#define RES_RING8 8
#define RES_FREE_AFTER 9
#define RES_SENT 10
#define RES_FAILED 11
#define RES_EVENT 12
#define RES_PHASE 13
#define RES_FRAME_NOW 14
#define RES_DONE 15

// The results' values.
#define MAGIC 0x53545231 // "STR1"
#define PHASE_DONE 0x00D0D0D0
#define EVENT_NONE 0xFFFFFFFF

// The samples.
#define N16 100000
#define N8 150000
#define LOOP8 100000

// The LCG (sound_stream.py's): x = x * LCG_MUL + LCG_ADD.
#define LCG_MUL 1103515245u
#define LCG_ADD 12345u

// The seeds.
#define SEED16 0x16161616u
#define SEED8 0x08080808u

// The plays (ST-077-R2 p. 73: the rate is 2^OCT * (1024 + FNS) / 1024 of the sample's own): S16 at 0.75,
// S8 at 0.625.
#define OCT_S16 (-1)
#define FNS_S16 512
#define OCT_S8 (-1)
#define FNS_S8 256
// The rate's FNS factor is (FNS_UNIT + FNS) / FNS_UNIT (p. 73).
#define FNS_UNIT 1024
// Test 5 plays a sample an output (OCT 0, FNS 0), so its slot's phase has no fraction to interpolate at.
#define OCT_HELD 0
#define FNS_HELD 0

// TL (ST-077-R2 p. 72, Table 4.18) and DIPAN (p. 86, Table 4.28).
#define LEVEL_FULL 0x00		// TL 0: no attenuation
#define PAN_CENTRE 0x00		// both channels at 0 dB
#define PAN_LEFT_ONLY 0x1F	// the left at 0 dB, nothing on the right
#define PAN_RIGHT_ONLY 0x0F	// the right at 0 dB, nothing on the left

// The slots.
#define SLOT_A 0
#define SLOT_B 1

// The frame (counted from the first pass of the frame loop) at which the plays are sent.
#define FRAME_PLAY 10

static uint32_t
_lcg_step(uint32_t *x)
{
	*x = *x * LCG_MUL + LCG_ADD;
	return *x;
}

// The samples' data, generated here, in .bss (work RAM).
static int16_t _s16[N16];
static int8_t _s8[N8];

static scsp_sound_sample_t _sample16;
static scsp_sound_sample_t _sample8;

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
	uint32_t x = SEED16;

	if (SOUND_STREAM_TEST == 5) {
		// What a slot that doesn't interpolate plays at OCT_S16 and FNS_S16, an output each: the sample at the
		// integer part of the phase.
		int16_t sample = 0;
		uint32_t generated = 0;

		for (uint32_t i = 0; i < N16; i++) {
			const uint32_t position = (i * (FNS_UNIT + FNS_S16)) / (FNS_UNIT << -OCT_S16);

			while (generated <= position) {
				sample = (int16_t)(_lcg_step(&x) >> 16);
				generated++;
			}
			_s16[i] = sample;
		}
	} else {
		for (uint32_t i = 0; i < N16; i++) {
			_s16[i] = (int16_t)(_lcg_step(&x) >> 16);
		}
	}

	x = SEED8;
	for (uint32_t i = 0; i < N8; i++) {
		_s8[i] = (int8_t)(_lcg_step(&x) >> 24);
	}
	// With a loop, the sample's last sample is the loop's first again (scsp.h).
	_s8[N8 - 1] = _s8[LOOP8];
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
	results[RES_TEST] = SOUND_STREAM_TEST;
	results[RES_EVENT] = EVENT_NONE;

	const uint32_t free_before = scsp_sound_free_get();
	results[RES_FREE_BEFORE] = free_before;

	_samples_generate();

	results[RES_ERR_LOAD16] = (uint32_t)scsp_sound_sample_load(&_sample16, _s16, N16, false);
	results[RES_ADDR16] = _sample16.address;
	results[RES_RING16] = _sample16.ring;

	results[RES_ERR_LOAD8] = (uint32_t)scsp_sound_sample_load(&_sample8, _s8, N8, true);
	results[RES_ADDR8] = _sample8.address;
	results[RES_RING8] = _sample8.ring;

	results[RES_FREE_AFTER] = scsp_sound_free_get();

	uint32_t sent = 0;
	uint32_t failed = 0;
	bool plays_sent = false;

	for (uint32_t frame = 0; ; frame++) {
		vdp2_sync();
		vdp2_sync_wait();

		if (!plays_sent && (frame == FRAME_PLAY)) {
			scsp_sound_play_t play;

			switch (SOUND_STREAM_TEST) {
			case 1:
			case 5:
				play.oct = (SOUND_STREAM_TEST == 5) ? OCT_HELD : OCT_S16;
				play.fns = (SOUND_STREAM_TEST == 5) ? FNS_HELD : FNS_S16;
				play.level = LEVEL_FULL;
				play.pan = PAN_CENTRE;
				play.loop = false;
				play.loop_start = 0;
				if (scsp_sound_play(SLOT_A, &_sample16, &play) == SCSP_SOUND_OK) {
					sent++;
				} else {
					failed++;
				}
				break;
			case 2:
				play.oct = OCT_S8;
				play.fns = FNS_S8;
				play.level = LEVEL_FULL;
				play.pan = PAN_CENTRE;
				play.loop = true;
				play.loop_start = LOOP8;
				if (scsp_sound_play(SLOT_A, &_sample8, &play) == SCSP_SOUND_OK) {
					sent++;
				} else {
					failed++;
				}
				break;
			case 3:
				play.oct = OCT_S16;
				play.fns = FNS_S16;
				play.level = LEVEL_FULL;
				play.pan = PAN_LEFT_ONLY;
				play.loop = false;
				play.loop_start = 0;
				if (scsp_sound_play(SLOT_A, &_sample16, &play) == SCSP_SOUND_OK) {
					sent++;
				} else {
					failed++;
				}

				play.oct = OCT_S8;
				play.fns = FNS_S8;
				play.level = LEVEL_FULL;
				play.pan = PAN_RIGHT_ONLY;
				play.loop = false;
				play.loop_start = 0;
				if (scsp_sound_play(SLOT_B, &_sample8, &play) == SCSP_SOUND_OK) {
					sent++;
				} else {
					failed++;
				}
				break;
			case 4: {
				scsp_sound_sample_t sample_part;

				sample_part.address = _sample16.address;
				sample_part.length = SCSP_SOUND_SAMPLES_MAX;
				sample_part.pcm8b = false;
				sample_part.ring = 0;

				play.oct = OCT_S16;
				play.fns = FNS_S16;
				play.level = LEVEL_FULL;
				play.pan = PAN_CENTRE;
				play.loop = false;
				play.loop_start = 0;
				if (scsp_sound_play(SLOT_A, &sample_part, &play) == SCSP_SOUND_OK) {
					sent++;
				} else {
					failed++;
				}
				break;
			}
			}

			results[RES_SENT] = sent;
			results[RES_FAILED] = failed;
			results[RES_EVENT] = frame;
			results[RES_PHASE] = PHASE_DONE;
			plays_sent = true;
		}

		results[RES_FRAME_NOW] = frame;
		results[RES_DONE] = scsp_sound_done_get();
	}
}