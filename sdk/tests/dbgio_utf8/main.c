/**
 *    Name:         main.c
 *    Description:  The dbgio UTF-8 test's program (#38): prints cases.h's cases one a console row and
 *                  dbgio_utf8.py reads the cells back.
 *    Version:      0.1.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include "cases.h"

// hello's back screen: dbgio_utf8.py reads cells in VDP2 VRAM, not the picture, so it is for a person
// looking at the frame.
#define BACKGROUND_COLOR	RGB1555(1, 0, 0, 16)

#ifndef DBGIO_UTF8_CONTROL
#define DBGIO_UTF8_CONTROL	0
#endif

// Two-level macro so CASE_ID(CASE_CONTROL_NAME) expands CASE_CONTROL_NAME before pasting.
#define CASE_ID_(name)	CASE_ID_##name
#define CASE_ID(name)	CASE_ID_(name)

// The cases: one entry a case, holding the case's mode and its text.
struct case_entry {
	uint8_t mode;
	const char *text;
};

enum {
#define CASE_ENTRY(name, mode, text)	CASE_ID_##name,
	CASES(CASE_ENTRY)
#undef CASE_ENTRY
	CASE_COUNT
};

static const struct case_entry cases[] = {
#define CASE_ENTRY(name, mode, text)	{ mode, text },
	CASES(CASE_ENTRY)
#undef CASE_ENTRY
};

void
main(void)
{
	// The synchronous device: the asynchronous one drops what is written while its DMA flush is under
	// way, and every case ends with a dbgio_flush.
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2);
	dbgio_dev_font_load();

	for (uint32_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		// The console's cursor escape, ESC [ row ; col H, counts from 1.
		dbgio_printf("\x1b[%u;%uH", (unsigned int)(CASE_ROW_FIRST + i + 1), 1U);

		// In control mode, the entry whose id is CASE_ID(CASE_CONTROL_NAME) uses CASE_CONTROL_TEXT.
		const char *text = cases[i].text;
#if DBGIO_UTF8_CONTROL
		if (i == CASE_ID(CASE_CONTROL_NAME)) {
			text = CASE_CONTROL_TEXT;
		}
#endif

		if (cases[i].mode == CASE_WHOLE) {
			dbgio_puts(text);
		} else {
			// CASE_BYTES: one dbgio_puts per byte, so a sequence arrives split.
			const char *p = text;
			while (*p) {
				char one[2] = { *p, '\0' };
				dbgio_puts(one);
				p++;
			}
		}

		dbgio_flush();
	}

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
