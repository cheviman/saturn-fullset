/**
 *    Name:         game.c
 *    Description:  A split screen in a libgame2d frame (vdp2/split.h, #1097): each frame has its own background colour and
 *                  its own line, under which the background has a colour offset. sdk/tests/vdp2_split.py checks that a
 *                  picture never has the line of one frame and the colour of another, in both frame syncs.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <game2d.h>
#include <vdp2/split.h>

#ifndef SPLIT_SYNC
#define SPLIT_SYNC FRAME_SYNC_LIST
#endif

#define COLOURS 31
#define LINE_STEP 7
// One frame in this many has no split
#define NONE_EVERY 5

void
main(void)
{
	initGame();
	setFrameSync(SPLIT_SYNC);

	const vdp2_scrn_coff_rgb_t none = { .r = 0, .g = 0, .b = 0 };
	const vdp2_scrn_coff_rgb_t under = { .r = 0, .g = 0, .b = 200 };

	vdp2_scrn_coff_rgb_set(VDP2_SCRN_COFF_A, &none);
	vdp2_scrn_coff_rgb_set(VDP2_SCRN_COFF_B, &under);
	vdp2_scrn_coff_set(VDP2_SCRN_BACK, VDP2_SCRN_COFF_A);

	for (uint32_t frame = 0;; frame++) {
		const uint32_t colour = 1 + (frame % COLOURS);

		clearBackground(COLOR_RGB(colour, 31 - colour, 0));
		if ((frame % NONE_EVERY) != 0) {
			vdp2_split_begin((uint16_t)(colour * LINE_STEP));
			vdp2_scrn_coff_set(VDP2_SCRN_BACK, VDP2_SCRN_COFF_B);
			vdp2_split_end();
		}
		endFrame();
	}
}
