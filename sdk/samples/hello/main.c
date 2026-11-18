/**
 *    Name:         main.c
 *    Description:  The SDK's first sample: a hello world that prints two lines of text with libjanus's
 *                  debug console. Taken from libyaul's example cpu-divu.c (libyaul-examples).
 *    Version:      0.1.0
 *    Created:      17-11-2026
 *    Modified:     18-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

// What expected.json checks: change one, change the other. The text is in the default font's colour,
// palette entry 11 of default_font.c, 0x83FF: yellow; the glyphs' background is transparent, so the
// back screen shows between them. 40 columns of 8 pixels: row 13 col 14 centres the 13 characters of
// the first line, row 16 col 8 the 25 of the second.
#define BACKGROUND_COLOR	RGB1555(1, 0, 0, 16)
#define TEXT1_ROW		13
#define TEXT1_COL		14
#define TEXT1			"Hello, world!"
#define TEXT2_ROW		16
#define TEXT2_COL		8
#define TEXT2			"patreon.com/ChevimanPorts"

// The console's cursor escape, ESC [ row ; col H, counts from 1 (libjanus's cons.c:374 subtracts 1).
// The escape is its own literal, so \x1b can't swallow the next character.
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_puts(AT(TEXT1_ROW, TEXT1_COL) TEXT1);
	dbgio_puts(AT(TEXT2_ROW, TEXT2_COL) TEXT2);

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), BACKGROUND_COLOR);
	vdp2_tvmd_display_set();
}
