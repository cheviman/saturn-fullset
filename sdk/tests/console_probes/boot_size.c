/**
 *    Name:         boot_size.c
 *    Description:  Power-on to main() against the first program's size (#915). The BIOS reads the program while its
 *                  logo shows, and past some size each sector more delays main(). Each disc is this program with
 *                  BOOT_PAD_KB of data linked in and its own colour: a video from the power light to the colour, its
 *                  fields counted, gives the time. The colour is the first thing main() does.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include "probe.h"

#ifndef CONTROL
#define CONTROL			0
#endif

#if !CONTROL && (BOOT_PAD_KB > 0)
#define PAD_BYTES		(BOOT_PAD_KB * 1024)
#else
// The control: the biggest disc's name with the smallest one's program
#define PAD_BYTES		4
#endif

// Not zeros, so that nothing on the way to the disc can leave it out.
static const uint8_t _pad[PAD_BYTES] __used = { [0 ... (PAD_BYTES - 1)] = 0x5A };

int
main(void)
{
	const volatile uint8_t * const pad = _pad;

	vdp2_scrn_back_color_set(PROBE_BACK_VRAM, BOOT_COLOR);
	probe_begin("boot_size 0.1.0 (#915)");
	probe_line("a program of %u KB: %s", BOOT_KB, BOOT_COLOR_NAME);
	probe_line("count the video's frames from the");
	probe_line("power light to this colour");
	// The pad is part of the program, and this is where it is used
	puts((pad[PAD_BYTES - 1] == 0x5A) ? "controls ok" : "the pad is wrong");
	probe_show();
	puts("probe: done");

	for (;;) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	probe_video_init();
}
