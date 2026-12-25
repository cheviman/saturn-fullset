/**
 *    Name:         main.c
 *    Description:  The level of the CD's sound through SGL's functions on libsgl (#935, #1005): plays the disc's audio
 *                  track, with its level left at 0, and keeps what SND_GetAnlTlVl and SND_GetAnlHzVl give in each frame
 *                  in VDP2 VRAM, where sdk/tests/sgl_level.py reads it; then stops the analysis and keeps two more.
 *                  Built with CONTROL_START it never starts the analysis.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     25-12-2026 (0.2.0: high first, and the levels kept after the stop, #1052)
 *    Author:       Sebastian Toyos
 *
 *    The lines on the SCI, numbers decimal: "start <SND_StartVlAnl's>", "play <CDC_CdPlay's>", "done <SND_StopVlAnl's>".
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <sgl.h>
#include <sega_cdc.h>
#include <sega_snd.h>

#define TEST_TV_320X224	0x0000

/* sgl_level.py has the same numbers. The frames are kept in work RAM-H and go to VDP2 VRAM at the end, away from what
 * slInitSystem and slSynch write there. */
#define FRAMES_KEPT	560
#define STOPPED_KEPT	2
#define STOPPED_FRAMES	30
#define RESULTS		((volatile uint16_t *)0x25E40000UL)
#define FRAME_WORDS	8

#define AUDIO_TRACK	2

static uint16_t _kept[FRAMES_KEPT + STOPPED_KEPT][FRAME_WORDS];

static void
keep(uint32_t frame)
{
	uint16_t * const words = _kept[frame];
	SndCdHzSrVl bands;

	SND_GetAnlTlVl(&words[0], &words[4]);
	SND_GetAnlHzVl(&bands);
	words[1] = bands.high.left;
	words[2] = bands.mid.left;
	words[3] = bands.low.left;
	words[5] = bands.high.right;
	words[6] = bands.mid.right;
	words[7] = bands.low.right;
}

int
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, 1);
	SND_Init(NULL);

#ifndef CONTROL_START
	printf("start %d\n", (int)SND_StartVlAnl());
#else
	printf("start 0\n");
#endif

	CdcPos track = { .ptype = CDC_PTYPE_TNO };
	CdcPly range;

	track.pbody.trkidx.tno = AUDIO_TRACK;
	track.pbody.trkidx.idx = 1;
	range.start = track;
	range.end = track;
	range.end.pbody.trkidx.idx = 99;
	range.pmode = CDC_PM_DFL;
	printf("play %d\n", (int)CDC_CdPlay(&range));

	for (uint32_t frame = 0; frame < FRAMES_KEPT; frame++) {
		slSynch();
		keep(frame);
	}

	const int stopped = (int)SND_StopVlAnl();

	keep(FRAMES_KEPT);
	for (uint32_t frame = 0; frame < STOPPED_FRAMES; frame++) {
		slSynch();
	}
	keep(FRAMES_KEPT + 1);
	for (uint32_t i = 0; i < (sizeof(_kept) / sizeof(uint16_t)); i++) {
		RESULTS[i] = ((const uint16_t *)_kept)[i];
	}
	printf("done %d\n", stopped);

	while (1) {
		slSynch();
	}

	return 0;
}
