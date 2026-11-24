/**
 *    Name:         main.c
 *    Description:  The stream sample (#175): a WAV longer than a slot reaches (long8.wav, made by make_long.py),
 *                  converted by satasset (FORMAT pcm), played looped by Janus's 68000 sound driver through the
 *                  ring it streams a long sample through.
 *    Version:      0.1.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include "long8.h"

// The back screen, which shows through everything, and its one-colour table: the last word of VRAM bank 3, as the
// pcm sample has it.
#define BACK_COLOR RGB1555(1, 0, 0, 16)
#define BACK_SCREEN_ADDR VDP2_VRAM_ADDR(3, 0x01FFFE)

// If the load or the play fails, the back screen turns this colour, so the frame shows it.
#define ERROR_COLOR RGB1555(1, 31, 0, 0)

// The slot the sample plays on, at TL 0 (no attenuation, ST-077-R2 p. 72) and in the centre (DIPAN 0, p. 86).
#define SLOT 0
#define LEVEL_FULL 0
#define PAN_CENTRE 0

// OCT is a 4-bit two's complement (ST-077-R2 p. 73): 0x0 to 0x7 are 0 to 7, 0x8 to 0xF are -8 to -1.
#define OCT_FIELD_RANGE 16
#define OCT_FIELD_NEGATIVE 8

// The point of the sample: a sound longer than a slot reaches.
#if LONG8_BITS != 8
#error "LONG8_BITS must be 8: the stream sample plays 8-bit samples"
#endif
#if LONG8_SAMPLES <= SCSP_SOUND_SAMPLES_MAX
#error "LONG8_SAMPLES must be more than SCSP_SOUND_SAMPLES_MAX: the stream sample plays a sound longer than a slot reaches"
#endif

// OCT is a 4-bit two's complement (ST-077-R2 p. 73).
static int8_t
oct_signed(uint8_t field)
{
	return field >= OCT_FIELD_NEGATIVE ? (int8_t)(field - OCT_FIELD_RANGE) : (int8_t)field;
}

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
	scsp_sound_sample_t sample;
	scsp_sound_play_t play;
	int32_t err;

	scsp_sound_init();

	err = scsp_sound_sample_load(&sample, long8, LONG8_SAMPLES, true);

	// At the WAV's own rate (satasset's OCT and FNS), looped from the first sample: make_long.py makes the last
	// sample the first again, as a loop needs (scsp.h).
	play.oct = oct_signed(LONG8_OCT);
	play.fns = LONG8_FNS;
	play.level = LEVEL_FULL;
	play.pan = PAN_CENTRE;
	play.loop = true;
	play.loop_start = 0;

#ifdef STREAM_CONTROL
	// The control disc plays the first part only, straight: the sample cut to SCSP_SOUND_SAMPLES_MAX with no
	// ring, as if there were no stream. Its check (sdk/tests/stream_sample.py) must fail on it.
	sample.length = SCSP_SOUND_SAMPLES_MAX;
	sample.ring = 0;
#endif

	if (err == SCSP_SOUND_OK) {
		err = scsp_sound_play(SLOT, &sample, &play);
	}

	if (err != SCSP_SOUND_OK) {
		vdp2_scrn_back_color_set(BACK_SCREEN_ADDR, ERROR_COLOR);
	}

	for (;;) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
