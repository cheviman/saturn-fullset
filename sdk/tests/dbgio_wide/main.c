/**
 *    Name:         main.c
 *    Description:  The program of the test of dbgio on a wide screen (#444): dbgio's text on the VDP2 at 352, 640
 *                  or 704 dots (scene.h), which dbgio_wide.py checks dot by dot. CMakeLists.txt gives each disc
 *                  its defines.
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include "scene.h"

#ifndef DBGIO_WIDE_MODE
#define DBGIO_WIDE_MODE		SCENE_MODE_704
#endif
#ifndef DBGIO_WIDE_CASE
#define DBGIO_WIDE_CASE		SCENE_CASE_TEXT
#endif

// The back screen's colour word, the last of VRAM-B1.
#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x1FFFE)
// A switching disc's first mode (scene.h).
#define SWITCH_FROM		((DBGIO_WIDE_MODE == SCENE_MODE_640) ? SCENE_MODE_320 : SCENE_MODE_352)
#define NARROW(mode)		(((mode) == SCENE_MODE_320) || ((mode) == SCENE_MODE_352))
#define RUN_BYTES		65
// A normal scroll screen's map: planes A to D (ST-058-R2 p. 84, Figure 4.15).
#define PLANES			4

static void
_mode_set(int mode)
{
	const vdp2_tvmd_horz_t horz = (mode == SCENE_MODE_320) ? VDP2_TVMD_HORZ_NORMAL_A :
	    (mode == SCENE_MODE_640) ? VDP2_TVMD_HORZ_HIRESO_A :
	    (mode == SCENE_MODE_704) ? VDP2_TVMD_HORZ_HIRESO_B : VDP2_TVMD_HORZ_NORMAL_B;

	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, horz, VDP2_TVMD_VERT_224);
}

static void
_run_print(uint32_t row, uint32_t col, char first, uint32_t count)
{
	char line[RUN_BYTES];

	for (uint32_t i = 0; i < count; i++) {
		line[i] = (char)(first + i);
	}
	line[count] = '\0';
	// The console's cursor escape, ESC [ row ; col H, counts from 1.
	dbgio_printf("\x1b[%u;%uH", (unsigned int)(row + 1), (unsigned int)(col + 1));
	dbgio_puts(line);
}

static void
_text_print(int mode)
{
	_run_print(SCENE_FIRST_ROW, SCENE_FIRST_COL, SCENE_FIRST_CHAR, SCENE_FIRST_COUNT);
	if (!NARROW(mode)) {
		_run_print(SCENE_EDGE_ROW, SCENE_EDGE_COL, SCENE_EDGE_CHAR, SCENE_EDGE_COUNT);
	}
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

#if DBGIO_WIDE_CASE == SCENE_CASE_CONTROL
// NBG3's map as dbgio had it before #444: the four planes on the text's page, VRAM-B1 + 1E000H.
static void
_one_page_map_set(void)
{
	const vdp2_scrn_cell_format_t format = {
		.scroll_screen = VDP2_SCRN_NBG3,
		.ccc = VDP2_SCRN_CCC_PALETTE_16,
		.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
		.pnd_size = 1,
		.aux_mode = VDP2_SCRN_AUX_MODE_1,
		.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
		.cpd_base = VDP2_VRAM_ADDR(3, 0x1C000),
		.palette_base = VDP2_CRAM_ADDR(0)
	};

	for (uint32_t plane = 0; plane < PLANES; plane++) {
		vdp2_scrn_map_plane_set(&format, plane, VDP2_VRAM_ADDR(3, 0x1E000));
	}
	vdp2_sync();
	vdp2_sync_wait();
}
#endif

void
main(void)
{
	volatile uint16_t * const below = (volatile uint16_t *)VDP2_VRAM_ADDR(3, SCENE_BELOW_OFFSET);

	for (uint32_t i = 0; i < (SCENE_BELOW_BYTES / sizeof(uint16_t)); i++) {
		below[i] = SCENE_BELOW_WORD;
	}

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2);
	dbgio_dev_font_load();
	_text_print((DBGIO_WIDE_CASE == SCENE_CASE_SWITCH) ? SWITCH_FROM : DBGIO_WIDE_MODE);

#if DBGIO_WIDE_CASE == SCENE_CASE_SWITCH
	_mode_set(DBGIO_WIDE_MODE);
	vdp2_sync();
	vdp2_sync_wait();
	_text_print(DBGIO_WIDE_MODE);
#elif DBGIO_WIDE_CASE == SCENE_CASE_CONTROL
	_one_page_map_set();
#endif

	while (true) {
	}
}

void
user_init(void)
{
	_mode_set((DBGIO_WIDE_CASE == SCENE_CASE_SWITCH) ? SWITCH_FROM : DBGIO_WIDE_MODE);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, SCENE_BACK_R, SCENE_BACK_G, SCENE_BACK_B));
	vdp2_tvmd_display_set();
}
