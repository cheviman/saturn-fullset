/**
 *    Name:         main.c
 *    Description:  The level of the CD's sound (#1005): plays the disc's audio track, with nothing let through to the
 *                  speakers, and keeps what scsp_cdda_meter_get() gives in each field in VDP2 VRAM, where
 *                  sdk/tests/cdda_meter.py reads it; then stops the meter and keeps one more. Built with
 *                  METER_CONTROL it never starts the meter.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines on the SCI, numbers decimal: "init <error>", "play <error>", "done".
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

// cdda_meter.py has the same numbers.
#define FIELDS		520
#define RESULTS		((volatile uint16_t *)VDP2_VRAM_ADDR(2, 0))
#define FIELD_WORDS	8

#define AUDIO_TRACK	2

static void
_field(uint32_t field)
{
	volatile uint16_t * const words = &RESULTS[field * FIELD_WORDS];
	scsp_cdda_meter_t left;
	scsp_cdda_meter_t right;

	scsp_cdda_meter_get(&left, &right);
	words[0] = left.whole;
	words[1] = left.low;
	words[2] = left.mid;
	words[3] = left.high;
	words[4] = right.whole;
	words[5] = right.low;
	words[6] = right.mid;
	words[7] = right.high;
}

int
main(void)
{
	printf("init %d\n", cd_block_init());
	scsp_sound_init();
#ifndef METER_CONTROL
	scsp_cdda_meter_start();
#endif
	printf("play %d\n", cd_block_cdda_play(AUDIO_TRACK, AUDIO_TRACK, 0));

	for (uint32_t field = 0; field < FIELDS; field++) {
		vdp2_sync();
		vdp2_sync_wait();
		_field(field);
	}

	scsp_cdda_meter_stop();
	vdp2_sync();
	vdp2_sync_wait();
	_field(FIELDS);
	printf("done\n");

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 3, 7));
	vdp2_tvmd_display_set();
}
