/**
 *    Name:         screen.c
 *    Description:  log_output_set (#26): lines go to the screen as well as to the SCI, never instead of it, one the
 *                  FIFO discards included, and none once the output is taken away
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The FIFO is filled with the screen not yet an output, so that a line too long for what is left of it is
 *    discarded on the SCI and must be on the screen all the same (sys/log.h). The control, SCREEN_CONTROL
 *    (CMakeLists.txt), never sets the output: the screen must then hold none of the lines.
 */

#include <string.h>

#include <janus.h>

// log.py has these same numbers and texts (keep them in step).
#define FILL_LINES	6	// of 160 characters: 960 of the FIFO's 1024
#define FILL_DIGITS	152	// a line of 160 with "error: " and its newline
#define LONG_DOTS	100	// more than what 960 bytes leave of 1024, with what the SCI takes meanwhile
#define SETTLE_FIELDS	80	// the FIFO's 1024 characters and the overflow line are 66 fields

#define BACKGROUND_COLOR	RGB1555(1, 0, 0, 16)

static char _dots[LONG_DOTS + 1];

void
main(void)
{
	(void)memset(_dots, '.', LONG_DOTS);

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2);
	dbgio_dev_font_load();

	for (int i = 0; i < FILL_LINES; i++) {
		log_error("%0*d", FILL_DIGITS, i);
	}

#if !defined(SCREEN_CONTROL)
	log_output_set(dbgio_puts);
#endif

	log_error("both");
	log_error("only the screen %s", _dots);
	log_trace("below the threshold");
	log_level_set(LOG_LEVEL_ERROR);
	log_warn("raised away");
	log_level_set(LOG_LEVEL_TRACE);

	log_output_set(NULL);

	// The FIFO empties, and the overflow line goes out, before the last line.
	vdp2_tvmd_vblank_in_next_wait(SETTLE_FIELDS);

	log_error("after the output");

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), BACKGROUND_COLOR);
	vdp2_tvmd_display_set();
}
