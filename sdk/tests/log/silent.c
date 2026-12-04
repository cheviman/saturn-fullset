/**
 *    Name:         silent.c
 *    Description:  A program that clears TE silences its log and its stdout, and nothing waits for the SCI (#26):
 *                  with TE back, only the later lines go out; an assert with TE at 0 still reaches the screen
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 *
 *    With TE at 0, TDRE stays at 1 (SH7604 hardware manual, 13.2.6, pp. 339-341), so a wait for it ends at once.
 *    The control, SILENT_CONTROL (CMakeLists.txt), leaves TE at 1: the lines must then be on the SCI.
 */

#include <stdio.h>

#include <janus.h>

// log.py has these same numbers and texts (keep them in step).
#define SILENT_LINES	40	// more than the FIFO holds: waiting for room would never end
#define SETTLE_FIELDS	80

#define BACKGROUND_COLOR	RGB1555(1, 0, 0, 16)

static void
_te_off(void)
{
#if !defined(SILENT_CONTROL)
	cpu_sci_disable();
#endif
}

void
main(void)
{
	log_error("with the transmitter");
	// The line is out, and TIE at 0, before TE is cleared.
	vdp2_tvmd_vblank_in_next_wait(SETTLE_FIELDS);

	_te_off();

	for (int i = 0; i < SILENT_LINES; i++) {
		log_error("silent %02d", i);
	}

	printf("silent stdout\n");
	(void)fflush(stdout);
	vdp2_tvmd_vblank_in_next_wait(SETTLE_FIELDS);

	cpu_sci_enable();

	log_error("transmitter back");
	vdp2_tvmd_vblank_in_next_wait(SETTLE_FIELDS);

	_te_off();

	// libjanus's own assert, which a program built in Release keeps (#103).
	dbgio_dev_default_init(DBGIO_DEV_COUNT);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), BACKGROUND_COLOR);
	vdp2_tvmd_display_set();
}
