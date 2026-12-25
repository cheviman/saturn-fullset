/**
 *    Name:         main.c
 *    Description:  The dbgio_planes test's program (#345): dbgio's text on the VDP2 beside three planes of the
 *                  program's own (scene.h), dbgio started before the planes or after them, in the TV mode the
 *                  disc asks. dbgio_planes.py checks the cycle patterns and the frame it leaves. A control asks
 *                  what the manual (ST-058-R2) doesn't allow, or what dbgio and the plan don't agree on, and
 *                  must stop on the assert that says why. CMakeLists.txt gives each disc its defines.
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     25-12-2026 (0.2.0: VRAM-B0 the CPU's, #1039); 30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <rotation_plane.h>
#include <scroll_plane.h>

#include "scene.h"

// DBGIO_PLANES_ORDER: which of the two starts first.
#define ORDER_DBGIO_FIRST	0
#define ORDER_PLANES_FIRST	1
// dbgio, the planes, dbgio closed, and then dbgio again, on its other device, beside the planes.
#define ORDER_DBGIO_AGAIN	2
// dbgio with no planes, started before the TV mode is set, with text on both sides of the change.
#define ORDER_DBGIO_ALONE	3
// dbgio with its text, the planes, and then dbgio closed.
#define ORDER_DBGIO_CLOSED	4
#ifndef DBGIO_PLANES_ORDER
#define DBGIO_PLANES_ORDER	ORDER_DBGIO_FIRST
#endif

// DBGIO_PLANES_MODE: 320x224, 640x224 (hi-res) and 320x480 (the exclusive monitor).
#define MODE_NORMAL		0
#define MODE_HIRES		1
#define MODE_EXCLUSIVE		2
#ifndef DBGIO_PLANES_MODE
#define DBGIO_PLANES_MODE	MODE_NORMAL
#endif

// DBGIO_PLANES_BANKS: where the planes' data can go.
#define BANKS_ANY		0
// The program keeps VRAM-A0 whole, so a plan without dbgio's reads puts the planes' pattern names in VRAM-A1.
#define BANKS_KEEP_A0		1
// NBG0 and NBG1 are fixed in VRAM-B1. Their five reads (Tables 3.2 and 3.3) take T3, dbgio's timing when it is
// alone.
#define BANKS_IN_B1		2
// The CPU has VRAM-B0 during the display. A plan made without dbgio gives it every timing of B0, and each takes the
// read VRAM-B1 has there (#1039): dbgio started after must stop, and started before it the plan leaves it two.
#define BANKS_CPU_B0		3
#ifndef DBGIO_PLANES_BANKS
#define DBGIO_PLANES_BANKS	BANKS_ANY
#endif

#define CONTROL_NONE		0
// NBG0's pattern names fixed in VRAM-A1, which a cycle can't read beside VRAM-B1's (Figure 3.3, p. 33).
#define CONTROL_A1		1
// A plane on NBG3.
#define CONTROL_NBG3		2
// Hi-res's four timings of VRAM-B1 (p. 31), all read by planes fixed there.
#define CONTROL_FULL		3
// NBG1 at 2048 colours, which takes NBG3 off the display (p. 61).
#define CONTROL_2048		4
// RBG0's characters in VRAM-B1, whose cycle pattern the VDP2 then ignores (p. 31, p. 149).
#define CONTROL_ROTATION	5
// RBG0 and RBG1: with both on, no normal scroll screen is displayed (p. 49).
#define CONTROL_RBG1		6
// The program clears the cycle patterns while dbgio is started, and dbgio's reads with them.
#define CONTROL_REMOVED		7
// plane_banks_set with a set that doesn't say dbgio is started, and with one that says it when it is not.
#define CONTROL_SET		8
#define CONTROL_SET_NOT_STARTED	9
#ifndef DBGIO_PLANES_CONTROL
#define DBGIO_PLANES_CONTROL	CONTROL_NONE
#endif

// A cell's dots a side, and its bytes at 4 and 8 bits a dot (Table 4.1, p. 53).
#define CELL_DOTS		8
#define CELL_BYTES_16		32
#define CELL_BYTES_256		64
// A palette holds 16 or 256 colours: the larger, for both.
#define PALETTE_COLOURS		256
#define CHANNELS		3
// The back screen table's word, VRAM-B1's last: no row of dbgio's page that is on the screen has it.
#define BACK_OFFSET		0x1FFFE

static uint8_t _tiles_16[SCENE_TILES * CELL_BYTES_16] __aligned(4);
static uint8_t _tiles_256[SCENE_TILES * CELL_BYTES_256] __aligned(4);
static plane_cell_t _maps[SCENE_PLANES][SCENE_MAP * SCENE_MAP];
static uint16_t _palettes[SCENE_PLANES][PALETTE_COLOURS];
static plane_t _planes[SCENE_PLANES];
static plane_layer_t _layer;

static void
_scene_make(void)
{
	static const vdp2_scrn_t screens[SCENE_PLANES] = { VDP2_SCRN_NBG0, VDP2_SCRN_NBG1, VDP2_SCRN_NBG2 };

	for (uint32_t t = 1; t < SCENE_TILES; t++) {
		for (uint32_t i = 0; i < (CELL_DOTS * CELL_DOTS); i++) {
			const uint32_t x = i % CELL_DOTS;
			const uint32_t y = i / CELL_DOTS;
			const uint8_t code = (uint8_t)(1 + (((x * t) + y) % SCENE_CODES));

			_tiles_256[(t * CELL_BYTES_256) + i] = code;
			// Two dots a byte, the left one in the high four bits (Figure 4.5, p. 55).
			_tiles_16[(t * CELL_BYTES_16) + (i / 2)] |= (uint8_t)(((i & 1) == 0) ? (code << 4) : code);
		}
	}
	for (uint32_t k = 0; k < SCENE_PLANES; k++) {
		for (uint32_t i = 0; i < (SCENE_MAP * SCENE_MAP); i++) {
			const uint32_t tile = (((i % SCENE_MAP) * SCENE_MAP_STEP_X) +
			    ((i / SCENE_MAP) * SCENE_MAP_STEP_Y * (k + 1)) + k) % SCENE_TILES;

			_maps[k][i] = PLANE_CELL(tile, 0, 0);
		}
		for (uint32_t c = 0; c < SCENE_CODES; c++) {
			const uint8_t * const rgb = &scene_colours[((k * SCENE_CODES) + c) * CHANNELS];

			_palettes[k][c + 1] = RGB1555(1, rgb[0], rgb[1], rgb[2]).raw;
		}
		_planes[k] = (plane_t){
			.screen = screens[k],
			.colours = (k == 1) ? PLANE_BANKS_COLOURS_256 : PLANE_BANKS_COLOURS_16,
			.tiles = (k == 1) ? _tiles_256 : _tiles_16,
			.tile_count = SCENE_TILES,
			.map = _maps[k],
			.map_width = SCENE_MAP,
			.map_height = SCENE_MAP,
			.palettes = _palettes[k],
			.palette_count = 1,
			.priority = (uint8_t)(SCENE_PLANES - k),
			.pn_bank = PLANE_BANKS_ANY,
			.cg_bank = PLANE_BANKS_ANY
		};
	}
#if DBGIO_PLANES_BANKS == BANKS_IN_B1
	for (uint32_t k = 0; k < 2; k++) {
		_planes[k].pn_bank = VDP2_VRAM_BANK_B1;
		_planes[k].cg_bank = VDP2_VRAM_BANK_B1;
	}
#endif
#if DBGIO_PLANES_CONTROL == CONTROL_A1
	_planes[0].pn_bank = VDP2_VRAM_BANK_A1;
#elif DBGIO_PLANES_CONTROL == CONTROL_NBG3
	_planes[SCENE_PLANES - 1].screen = VDP2_SCRN_NBG3;
#elif DBGIO_PLANES_CONTROL == CONTROL_FULL
	// One pattern name read and one character read each (Tables 3.2 and 3.3): four in all.
	_planes[0].pn_bank = VDP2_VRAM_BANK_B1;
	_planes[0].cg_bank = VDP2_VRAM_BANK_B1;
	_planes[SCENE_PLANES - 1].pn_bank = VDP2_VRAM_BANK_B1;
	_planes[SCENE_PLANES - 1].cg_bank = VDP2_VRAM_BANK_B1;
#endif
}

static void
_mode_set(void)
{
#if DBGIO_PLANES_MODE == MODE_HIRES
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_HIRESO_A, VDP2_TVMD_VERT_224);
#elif DBGIO_PLANES_MODE == MODE_EXCLUSIVE
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_AE, VDP2_TVMD_VERT_224);
#endif
}

static __unused void
_planes_set(void)
{
	plane_layer_config_t config = PLANE_LAYER_CONFIG_DEFAULT;

#if DBGIO_PLANES_BANKS == BANKS_KEEP_A0
	config.reserved[VDP2_VRAM_BANK_A0] = PLANE_BANKS_BANK_SIZE;
#elif DBGIO_PLANES_BANKS == BANKS_CPU_B0
	config.cpu_banks = 1U << VDP2_VRAM_BANK_B0;
#endif
	plane_layer_set(&_layer, _planes, SCENE_PLANES, &config);
}

static void
_dbgio_start(dbgio_dev_t dev)
{
	dbgio_init();
	dbgio_dev_default_init(dev);
	dbgio_dev_font_load();
}

static void
_text_print(void)
{
	char line[SCENE_TEXT_COLS + 1];

	line[SCENE_TEXT_COLS] = '\0';
	for (uint32_t r = 0; r < SCENE_TEXT_ROWS; r++) {
		for (uint32_t c = 0; c < SCENE_TEXT_COLS; c++) {
			line[c] = (char)(SCENE_TEXT_FIRST + (r * SCENE_TEXT_COLS) + c);
		}
		// The console's cursor escape, ESC [ row ; col H, counts from 1.
		dbgio_printf("\x1b[%u;%uH", (unsigned int)(SCENE_TEXT_ROW + r + 1), (unsigned int)(SCENE_TEXT_COL + 1));
		dbgio_puts(line);
	}
	dbgio_flush();
}

// What the program displays of its own: the scene's planes, or what a control asks.
#if (DBGIO_PLANES_CONTROL == CONTROL_ROTATION) || (DBGIO_PLANES_CONTROL == CONTROL_RBG1)
static void
_program_set(void)
{
	static rotation_plane_t planes[ROTATION_SCREENS];
	static plane_cell_t map[PLANE_PAGE_CELLS * PLANE_PAGE_CELLS];
	static rotation_layer_t layer;
	rotation_layer_config_t config = ROTATION_LAYER_CONFIG_DEFAULT;
	uint8_t count = ROTATION_SCREENS;

#if DBGIO_PLANES_CONTROL == CONTROL_ROTATION
	config.rbg0_cg_bank = VDP2_VRAM_BANK_B1;
	count = 1;
#endif
	for (uint32_t s = 0; s < ROTATION_SCREENS; s++) {
		planes[s] = (rotation_plane_t){
			.screen = (rotation_screen_t)s,
			.colours = PLANE_BANKS_COLOURS_16,
			.tiles = _tiles_16,
			.tile_count = SCENE_TILES,
			.palettes = _palettes[0],
			.palette_count = 1,
			.priority = 1,
			.mode = ROTATION_MODE_A
		};
		// RBG0 shows parameter A here, and RBG1 always parameter B (p. 151).
		planes[s].image[(s == ROTATION_SCREEN_RBG0) ? ROTATION_PARAM_A : ROTATION_PARAM_B] = (rotation_image_t){
			.map = map,
			.map_width = PLANE_PAGE_CELLS,
			.map_height = PLANE_PAGE_CELLS,
			.over = ROTATION_OVER_REPEAT
		};
	}
	rotation_layer_set(&layer, planes, count, &config);
}
#elif DBGIO_PLANES_CONTROL == CONTROL_2048
// The screen is set without the layer. With dbgio started, the layer's plan would refuse it.
static void
_program_set(void)
{
	const vdp2_scrn_cell_format_t format = {
		.scroll_screen = VDP2_SCRN_NBG1,
		.ccc = VDP2_SCRN_CCC_PALETTE_2048,
		.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
		.pnd_size = 1,
		.aux_mode = VDP2_SCRN_AUX_MODE_0,
		.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
		.cpd_base = VDP2_VRAM_ADDR(VDP2_VRAM_BANK_A0, 0),
		.palette_base = VDP2_CRAM_MODE_1_OFFSET(0, 0, 0)
	};
	const vdp2_scrn_normal_map_t map = {
		.plane_a = VDP2_VRAM_ADDR(VDP2_VRAM_BANK_B0, 0),
		.plane_b = VDP2_VRAM_ADDR(VDP2_VRAM_BANK_B0, 0),
		.plane_c = VDP2_VRAM_ADDR(VDP2_VRAM_BANK_B0, 0),
		.plane_d = VDP2_VRAM_ADDR(VDP2_VRAM_BANK_B0, 0)
	};

	vdp2_scrn_cell_format_set(&format, &map);
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG1);
}
#elif DBGIO_PLANES_CONTROL == CONTROL_REMOVED
static void
_program_set(void)
{
	_text_print();
	vdp2_vram_cycp_clear();
}
#elif (DBGIO_PLANES_CONTROL == CONTROL_SET) || (DBGIO_PLANES_CONTROL == CONTROL_SET_NOT_STARTED)
static void
_program_set(void)
{
	plane_banks_plan_t plan;
	plane_banks_screens_t screens = {
		.dbgio = (DBGIO_PLANES_CONTROL == CONTROL_SET_NOT_STARTED)
	};

	screens.nbg[0] = (plane_banks_screen_t){
		.on = true,
		.colours = PLANE_BANKS_COLOURS_16,
		.reduction = 1,
		.pn_bank = PLANE_BANKS_ANY,
		.cg_bank = PLANE_BANKS_ANY
	};
	(void)plane_banks_set(&screens, &plan);
}
#else
static __unused void
_program_set(void)
{
	_planes_set();
}
#endif

void
main(void)
{
	_scene_make();
#if DBGIO_PLANES_ORDER == ORDER_DBGIO_FIRST
	_dbgio_start(DBGIO_DEV_VDP2);
	_program_set();
#elif DBGIO_PLANES_ORDER == ORDER_PLANES_FIRST
	_program_set();
	_dbgio_start(DBGIO_DEV_VDP2);
#elif DBGIO_PLANES_ORDER == ORDER_DBGIO_AGAIN
	_dbgio_start(DBGIO_DEV_VDP2);
	_planes_set();
	dbgio_dev_deinit();
	_dbgio_start(DBGIO_DEV_VDP2_ASYNC);
#elif DBGIO_PLANES_ORDER == ORDER_DBGIO_CLOSED
	_dbgio_start(DBGIO_DEV_VDP2);
	_planes_set();
#else
	_dbgio_start(DBGIO_DEV_VDP2);
	_text_print();
	_mode_set();
#endif
	_text_print();
#if DBGIO_PLANES_ORDER == ORDER_DBGIO_CLOSED
	dbgio_dev_deinit();
#endif
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
#if DBGIO_PLANES_ORDER != ORDER_DBGIO_ALONE
	_mode_set();
#endif
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(VDP2_VRAM_BANK_B1, BACK_OFFSET),
	    RGB1555(1, SCENE_BACK_R, SCENE_BACK_G, SCENE_BACK_B));
	vdp2_tvmd_display_set();
}
