/**
 *    Name:         main.c
 *    Description:  dbgio's erase in line test's program (#383): for each case of cases.h, writes LINE_TEXT on its
 *                  row, moves the cursor to the case's column and erases with ESC [ ps K; dbgio_erase.py reads the
 *                  cells back from VDP2 VRAM.
 *    Version:      0.1.0
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include "cases.h"

// hello's back screen: dbgio_erase.py reads cells, not the picture, so it is for a person looking at the frame.
#define BACKGROUND_COLOR	RGB1555(1, 0, 0, 16)

#ifndef DBGIO_ERASE_CONTROL
#define DBGIO_ERASE_CONTROL	0
#endif

// Two-level macro so CASE_ID(CONTROL_NAME) expands CONTROL_NAME before pasting.
#define CASE_ID_(name)	CASE_ID_##name
#define CASE_ID(name)	CASE_ID_(name)

struct case_entry {
	uint8_t column;
	int8_t ps;
};

enum {
#define CASE_ENTRY(name, column, ps)	CASE_ID_##name,
	CASES(CASE_ENTRY)
#undef CASE_ENTRY
	CASE_COUNT
};

static const struct case_entry cases[] = {
#define CASE_ENTRY(name, column, ps)	{ column, ps },
	CASES(CASE_ENTRY)
#undef CASE_ENTRY
};

// The console's cursor escape, ESC [ row ; col H, counts both from 1.
static void
_cursor_set(uint32_t row, uint32_t column)
{
	dbgio_printf("\x1b[%u;%uH", (unsigned int)(row + 1), (unsigned int)(column + 1));
}

void
main(void)
{
	// The synchronous device, as dbgio_utf8's: the asynchronous one drops what is written while its DMA flush
	// is under way, and every case ends with a dbgio_flush.
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2);
	dbgio_dev_font_load();

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const uint32_t row = CASE_ROW_FIRST + i;

		_cursor_set(row, 0);
		dbgio_puts(LINE_TEXT);
		_cursor_set(row, cases[i].column);

		if (cases[i].ps == CASE_PS_NONE) {
			dbgio_puts("\x1b[K");
		} else {
			dbgio_printf("\x1b[%dK", (int)cases[i].ps);
		}

#if DBGIO_ERASE_CONTROL
		if (i == CASE_ID(CONTROL_NAME)) {
			_cursor_set(row, CONTROL_COLUMN);
			dbgio_printf("%c", CONTROL_CHAR);
		}
#endif

		dbgio_flush();
	}

	_cursor_set(CASE_ROW_FIRST + CASE_COUNT, 0);
	dbgio_puts(DONE_TEXT);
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
