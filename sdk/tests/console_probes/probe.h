/**
 *    Name:         probe.h
 *    Description:  What the console probes share: the text screen, each line of it also sent through the SCI, so that
 *                  console_probes.py reads on the native emulator what a photo of the console's screen shows, and the
 *                  screen's last line with its back colour.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CONSOLE_PROBE_H
#define CONSOLE_PROBE_H

#include <stdarg.h>
#include <stdio.h>

#include <janus.h>

// A line of the 40 columns dbgio has in 320 x 224, its end apart.
#define PROBE_COLUMNS		40
#define PROBE_LINE_BYTES	(PROBE_COLUMNS + 2)

// The back screen's one colour, in the last long word of VDP2 VRAM's bank A1, which dbgio doesn't use
// (kernel/dbgio/dbgio.h: its bank is B1).
#define PROBE_BACK_VRAM		VDP2_VRAM_ADDR(2, 0x01FFFC)
#define PROBE_BACK_RUNNING	RGB1555(1, 0, 0, 8)
#define PROBE_BACK_DONE		RGB1555(1, 0, 8, 0)
#define PROBE_BACK_BAD		RGB1555(1, 12, 0, 0)

// The FRT's divider and the CPU cycles of a tick: 16 bits are 524,288 cycles, 19.5 ms at 26.8 MHz.
#define PROBE_FRT_DIV		CPU_FRT_CLOCK_DIV_8
#define PROBE_TICK_CYCLES	8

static inline void
probe_video_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(PROBE_BACK_VRAM, PROBE_BACK_RUNNING);
	vdp2_tvmd_display_set();
}

static inline void
probe_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

/// The text screen and its first line, the probe's name: the photo says which disc it is.
static inline void
probe_begin(const char *name)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_puts(name);
	dbgio_puts("\n");
	puts(name);
	probe_show();
}

/// One line, on the screen and through the SCI. Longer than the screen's row, it is cut in both.
static inline void __printflike(1, 2)
probe_line(const char *format, ...)
{
	char line[PROBE_LINE_BYTES];
	va_list args;

	va_start(args, format);
	(void)vsnprintf(line, PROBE_COLUMNS, format, args);
	va_end(args);
	dbgio_puts(line);
	dbgio_puts("\n");
	puts(line);
}

/// The last line and the back colour: green when the controls gave what they must, red when one didn't and nothing on
/// the screen counts. Never returns.
static inline void __noreturn
probe_end(bool controls)
{
	probe_line(controls ? "controls ok" : "CONTROLS BAD: no figure counts");
	vdp2_scrn_back_color_set(PROBE_BACK_VRAM, controls ? PROBE_BACK_DONE : PROBE_BACK_BAD);
	probe_show();
	puts("probe: done");

	for (;;) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

#endif /* !CONSOLE_PROBE_H */
