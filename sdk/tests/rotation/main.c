/**
 *    Name:         main.c
 *    Description:  The rotation planes test's program (#124): draws scene ROTATION_SCENE of scenes.h through the 2D
 *                  layer's rotation planes (rotation_plane.h) and holds it. rotation.py works out each scene's
 *                  registers, VRAM, colour RAM and frame from scenes.h alone and checks the ones this program leaves.
 *                  ROTATION_CONTROL_TRANSPOSED draws scene SCENE_CONTROL_SCENE with the matrix transposed: parameter
 *                  A's B and D swapped in VRAM after the layer wrote them. The #131 controls draw scene
 *                  SCENE_CONTROL_REREAD_SCENE without RAXSTRE (ROTATION_CONTROL_REREAD_OFF) and scene
 *                  SCENE_CONTROL_LINES_SCENE without RAKLCE (ROTATION_CONTROL_LINES_OFF). #309: each scene sets its
 *                  colour RAM mode, and tile sets 3 and 4 give their palettes as 32-bit colours (mode 2).
 *    Version:      0.1.2
 *    Created:      24-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <rotation_plane.h>
#include <window.h>
#include "scenes.h"

#define ROTATION_CONTROL_NONE 0
#define ROTATION_CONTROL_TRANSPOSED 1
#define ROTATION_CONTROL_REREAD_OFF 2
#define ROTATION_CONTROL_LINES_OFF 3
#ifndef ROTATION_CONTROL
#define ROTATION_CONTROL ROTATION_CONTROL_NONE
#endif

#if ROTATION_CONTROL == ROTATION_CONTROL_TRANSPOSED
#define ROTATION_DRAWN SCENE_CONTROL_SCENE
#elif ROTATION_CONTROL == ROTATION_CONTROL_REREAD_OFF
#define ROTATION_DRAWN SCENE_CONTROL_REREAD_SCENE
#elif ROTATION_CONTROL == ROTATION_CONTROL_LINES_OFF
#define ROTATION_DRAWN SCENE_CONTROL_LINES_SCENE
#else
#ifndef ROTATION_SCENE
#error "ROTATION_SCENE: the scene of scenes.h this disc draws"
#endif
#define ROTATION_DRAWN ROTATION_SCENE
#endif

// The VDP2 VRAM is four banks of 128 KB (ST-058-R2 Figure 3.1, p. 27).
#define VDP2_BANK_SIZE 0x20000
#define SCENE_VDP2_ADDR(offset) VDP2_VRAM_ADDR((offset) / VDP2_BANK_SIZE, (offset) % VDP2_BANK_SIZE)
// The parameter table's matrix fields B and D (Figure 6.3, p. 156).
#define TABLE_B 0x20
#define TABLE_D 0x28

// The scene's defines, reached by token pasting: two levels so ROTATION_DRAWN expands first.
#define _F(n, field) __CONCAT(__CONCAT(SCENE_S, n), __CONCAT(_, field))
#define F(field) _F(ROTATION_DRAWN, field)

#if !F(R0_BITMAP)
// The cell tables, by number.
static const uint32_t * const _cells[SCENE_CELLS_COUNT] = { scene_cells0, scene_cells1, scene_cells2, scene_cells3 };
static const uint32_t _cells_len[SCENE_CELLS_COUNT] = {
	SCENE_CELLS0_LEN, SCENE_CELLS1_LEN, SCENE_CELLS2_LEN, SCENE_CELLS3_LEN
};
#endif

// The maps, built in main from the scene's cell tables: map entry (x, y) is table[(x * STEP_X + y * STEP_Y) mod its
// length].
#if F(A_ON) && !F(R0_BITMAP)
static plane_cell_t _map_a[F(A_MAP_W) * F(A_MAP_H)];
#endif
#if F(B_ON) && !F(R0_BITMAP)
static plane_cell_t _map_b[F(B_MAP_W) * F(B_MAP_H)];
#endif

static rotation_plane_t _planes[2];
static rotation_layer_t _layer;
#if F(LINES_ON)
static uint8_t _line_colours[224];
#endif

#if !F(R0_BITMAP)
static void
_map_build(plane_cell_t *map, uint32_t w, uint32_t h, uint32_t cells, uint32_t sx, uint32_t sy)
{
	for (uint32_t y = 0; y < h; y++) {
		for (uint32_t x = 0; x < w; x++) {
			map[y * w + x] = _cells[cells][(x * sx + y * sy) % _cells_len[cells]];
		}
	}
}
#endif

static void
_tileset(rotation_plane_t *plane, uint32_t tileset)
{
	if (tileset == 0) {
		plane->colours = PLANE_BANKS_COLOURS_16;
		plane->tiles = scene_tiles0;
		plane->tile_count = SCENE_TILES0_COUNT;
		plane->big = false;
		plane->palettes = scene_pal0;
		plane->palette_count = SCENE_PAL0_COUNT;
	} else if (tileset == 2) {
		plane->colours = PLANE_BANKS_COLOURS_16;
		plane->tiles = scene_tiles0;
		plane->tile_count = SCENE_TILES2_COUNT;
		plane->big = false;
		plane->palettes = scene_pal2;
		plane->palette_count = SCENE_PAL2_COUNT;
	} else if (tileset == 3) {
		// #309: tile set 0's tiles, 32-bit colours.
		plane->colours = PLANE_BANKS_COLOURS_16;
		plane->tiles = scene_tiles0;
		plane->tile_count = SCENE_TILES3_COUNT;
		plane->big = false;
		plane->palettes32 = scene_pal3;
		plane->palette_count = SCENE_PAL3_COUNT;
	} else if (tileset == 4) {
		// #309: tile set 1's tiles, 32-bit colours.
		plane->colours = PLANE_BANKS_COLOURS_256;
		plane->tiles = scene_tiles1;
		plane->tile_count = SCENE_TILES4_COUNT;
		plane->big = true;
		plane->palettes32 = scene_pal4;
		plane->palette_count = SCENE_PAL4_COUNT;
	} else {
		plane->colours = PLANE_BANKS_COLOURS_256;
		plane->tiles = scene_tiles1;
		plane->tile_count = SCENE_TILES1_COUNT;
		plane->big = true;
		plane->palettes = scene_pal1;
		plane->palette_count = SCENE_PAL1_COUNT;
	}
}

#if F(REREAD_X)
// The SCU's timer 0 at line CHANGE_LINE: parameter A's Xst moves for the lines below.
static void
_change(void)
{
	rotation_start_set(&_layer, ROTATION_PARAM_A, F(CHANGE_XST), 0);
}
#endif

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(SCENE_VDP2_ADDR(SCENE_BACK_VRAM), RGB1555(1, SCENE_BACK_R, SCENE_BACK_G, SCENE_BACK_B));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	uint8_t count = 0;
	rotation_plane_t * const r0 = &_planes[count++];

	// #309: the scene's colour RAM mode, before the layer places the palettes.
	vdp2_cram_mode_set(F(CRAM_MODE));

	r0->screen = ROTATION_SCREEN_RBG0;
	_tileset(r0, F(R0_TILESET));
	r0->priority = F(R0_PRIORITY);
	r0->mode = (rotation_mode_t)F(R0_MODE);
#if F(R0_BITMAP)
	r0->bitmap = true;
	r0->tiles = NULL;
	r0->tile_count = 0;
	r0->picture = NULL;
	r0->picture_width = SCENE_BITMAP_W;
	r0->picture_height = SCENE_BITMAP_H;
	r0->image[ROTATION_PARAM_A].over = (rotation_over_t)F(A_OVER);
#else
#if F(A_ON)
	_map_build(_map_a, F(A_MAP_W), F(A_MAP_H), F(A_CELLS), F(A_STEP_X), F(A_STEP_Y));
	r0->image[ROTATION_PARAM_A] = (rotation_image_t){ .map = _map_a, .map_width = F(A_MAP_W),
	    .map_height = F(A_MAP_H), .over = (rotation_over_t)F(A_OVER), .over_cell = F(A_OVER_CELL) };
#endif
#if F(B_ON)
	_map_build(_map_b, F(B_MAP_W), F(B_MAP_H), F(B_CELLS), F(B_STEP_X), F(B_STEP_Y));
	const rotation_image_t image_b = { .map = _map_b, .map_width = F(B_MAP_W), .map_height = F(B_MAP_H),
	    .over = (rotation_over_t)F(B_OVER), .over_cell = F(B_OVER_CELL) };
#if F(R1_ON)
	rotation_plane_t * const r1 = &_planes[count++];

	r1->screen = ROTATION_SCREEN_RBG1;
	_tileset(r1, F(R1_TILESET));
	r1->priority = F(R1_PRIORITY);
	r1->image[ROTATION_PARAM_B] = image_b;
#else
	r0->image[ROTATION_PARAM_B] = image_b;
#endif
#endif
#endif

	rotation_layer_t * const layer_p = &_layer;
#define layer (*layer_p)

	rotation_layer_set(&layer, _planes, count, &ROTATION_LAYER_CONFIG_DEFAULT);

#if F(R0_BITMAP)
	// The bit map: dot (x, y) is code 1 + ((x / BLOCK) STEP_X + (y / BLOCK) STEP_Y) mod MOD, a byte a dot, written
	// two dots a 16-bit word.
	{
		volatile uint16_t * const dots = (volatile uint16_t *)(uintptr_t)rotation_vram_get(&layer, ROTATION_SCREEN_RBG0);

		for (uint32_t y = 0; y < SCENE_BITMAP_H; y++) {
			for (uint32_t x = 0; x < SCENE_BITMAP_W; x += 2) {
				const uint32_t c0 = 1 + ((x / SCENE_BITMAP_BLOCK) * SCENE_BITMAP_STEP_X +
				    (y / SCENE_BITMAP_BLOCK) * SCENE_BITMAP_STEP_Y) % SCENE_BITMAP_MOD;
				const uint32_t c1 = 1 + (((x + 1) / SCENE_BITMAP_BLOCK) * SCENE_BITMAP_STEP_X +
				    (y / SCENE_BITMAP_BLOCK) * SCENE_BITMAP_STEP_Y) % SCENE_BITMAP_MOD;

				dots[(y * SCENE_BITMAP_W + x) / 2] = (uint16_t)((c0 << 8) | c1);
			}
		}
	}
#endif

	// The views and floors.
#if F(VA_KIND) == 1
	{
		const rotation_view_t v = {
			.angle_x = (angle_t)F(VA_AX), .angle_y = (angle_t)F(VA_AY), .angle_z = (angle_t)F(VA_AZ),
			.scale_x = F(VA_KX), .scale_y = F(VA_KY),
			.centre_x = F(VA_CX), .centre_y = F(VA_CY), .centre_z = F(VA_CZ),
			.view_x = F(VA_PX), .view_y = F(VA_PY), .view_z = F(VA_PZ),
			.shift_x = F(VA_MX), .shift_y = F(VA_MY)
		};
		rotation_view_set(&layer, ROTATION_PARAM_A, &v);
	}
#elif F(VA_KIND) == 2
	{
		const rotation_floor_t fl = {
			.yaw = (angle_t)F(VA_YAW), .height = F(VA_HEIGHT), .horizon = F(VA_HORIZON),
			.focal = F(VA_FOCAL), .centre_x = F(VA_FCENTRE), .x = F(VA_FX), .y = F(VA_FY),
#if F(LINES_ON)
			// Line V's 7 bits: (V x STEP) mod 128.
			.line_colours = _line_colours,
			.line_colours_used = (ROTATION_CONTROL != ROTATION_CONTROL_LINES_OFF)
#else
			.line_colours = NULL, .line_colours_used = false
#endif
		};
#if F(LINES_ON)
		for (uint32_t v = 0; v < 224; v++) {
			_line_colours[v] = (uint8_t)((v * F(LINES_STEP)) % SCENE_LINE_COLOURS);
		}
#endif
		rotation_floor_set(&layer, ROTATION_PARAM_A, &fl);
	}
#endif
#if F(VB_KIND) == 1
	{
		const rotation_view_t v = {
			.angle_x = (angle_t)F(VB_AX), .angle_y = (angle_t)F(VB_AY), .angle_z = (angle_t)F(VB_AZ),
			.scale_x = F(VB_KX), .scale_y = F(VB_KY),
			.centre_x = F(VB_CX), .centre_y = F(VB_CY), .centre_z = F(VB_CZ),
			.view_x = F(VB_PX), .view_y = F(VB_PY), .view_z = F(VB_PZ),
			.shift_x = F(VB_MX), .shift_y = F(VB_MY)
		};
		rotation_view_set(&layer, ROTATION_PARAM_B, &v);
	}
#endif

#if F(WIN_ON)
	window_rect_set(WINDOW_W0, F(WIN_X0), F(WIN_Y0), F(WIN_X1), F(WIN_Y1));
	const window_use_t use = { .w0 = true, .w0_area = WINDOW_AREA_INSIDE };
	window_screen_set(WINDOW_SCREEN_ROTATION, &use);
#endif

#if F(LINES_ON)
	// The line colours' palette, the line colour screen's one entry (its bits 10-7; the coefficient gives 6-0) put
	// under RBG0, and RBG0's dots added to it as they are.
	{
		volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(SCENE_LINE_CRAM);

		for (uint32_t i = 0; i < SCENE_LINE_COLOURS; i++) {
			cram[i] = scene_pal_lines[i];
		}
		vdp2_scrn_lncl_color_set(SCENE_VDP2_ADDR(SCENE_LINE_TABLE_VRAM), SCENE_LINE_CRAM);
		vdp2_scrn_lncl_set(VDP2_SCRN_RBG0);
		// RBG0's colour calculation, the second image (the line colour screen) added as it is (CCCTL R0CCEN
		// and CCMD, ST-058-R2 pp. 240-241), through Janus's setters (#69).
		vdp2_scrn_cc_set(VDP2_SCRN_RBG0);
		vdp2_scrn_cc_mode_set(VDP2_SCRN_CC_ADD);
	}
#endif
#if F(REREAD_X)
#if ROTATION_CONTROL != ROTATION_CONTROL_REREAD_OFF
	rotation_reread_set(ROTATION_PARAM_A, true, false, false);
#endif
	scu_timer_t0_value_set(F(CHANGE_LINE));
	scu_timer_t0_set(_change);
	scu_timer_enable();
#endif

	// The control: parameter A's matrix transposed, B and D swapped.
#if ROTATION_CONTROL == ROTATION_CONTROL_TRANSPOSED
	{
		volatile uint32_t * const b = (volatile uint32_t *)SCENE_VDP2_ADDR(layer.table_vram + TABLE_B);
		volatile uint32_t * const d = (volatile uint32_t *)SCENE_VDP2_ADDR(layer.table_vram + TABLE_D);
		const uint32_t t = *b;

		*b = *d;
		*d = t;
	}
#endif

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
#if F(REREAD_X)
		// Back to Xst 0 in the vertical blank, for the lines above the change.
		rotation_start_set(&layer, ROTATION_PARAM_A, 0, 0);
#endif
	}
}
