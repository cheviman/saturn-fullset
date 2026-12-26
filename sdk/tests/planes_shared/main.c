/**
 *    Name:         main.c
 *    Description:  The planes_shared test's program (#1057): two screens that read the same characters, the set the
 *                  Saturn port of a 2D game needed (NBG0 and NBG1 over 256 KB of 256-colour tiles), planned by
 *                  plane_banks_set with cg_shared and placed where its plan says. planes_shared.py checks the cycle
 *                  patterns and the frame it leaves. Two controls: the set with nothing shared, which must stop on the
 *                  assert, and NBG1 without character reads of its own, whose frame must fail.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <plane_banks.h>

#include "scene.h"

#define CONTROL_NONE		0
// NBG1's characters are its own, of the same size: the four banks are full of tiles and the names fit in none.
#define CONTROL_APART		1
// NBG1's character reads left out, as if NBG0's served both. Out of the two banks: the native counts a screen's reads
// over every bank (saturn-chevoz's vdp2.cpp, _checkCycles), so one bank's missing alone wouldn't show in its frame;
// that each bank needs them is plane_banks_test's to check.
#define CONTROL_UNREAD		2
#ifndef PLANES_SHARED_CONTROL
#define PLANES_SHARED_CONTROL	CONTROL_NONE
#endif

#define SCREENS			2
// A page is 32 x 32 tiles of 16x16 dots, two words a pattern name (Table 4.4, p. 64).
#define PAGE_TILES		32
#define PAGE_WORDS		(PAGE_TILES * PAGE_TILES)
#define PAGE_BYTES		(PAGE_WORDS * sizeof(uint32_t))
// A tile is four cells of 8x8 dots, a byte a dot, top left, top right, bottom left, bottom right (Figure 4.7, p. 59).
#define TILE_CELLS		4
#define CELL_DOTS		8
#define TILE_BYTES		(TILE_CELLS * CELL_DOTS * CELL_DOTS)
// A character number counts 20H bytes (Table 4.2, p. 53).
#define CHAR_UNIT		0x20
#define COLOURS			256

// Table 3.5 (p. 40): NBG1's character read, and no access.
#define CMD_CG_NBG1		0x5
#define CMD_NA			0xF
#define CMD_BITS		4
#define WORD_BITS		32

// The back screen's word: the last of VRAM-B1, which holds nothing else.
#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x1FFFE)

static uint8_t
_code(uint32_t tile, uint32_t x, uint32_t y)
{
	if (tile == 0) {
		return 0;
	}
	return (uint8_t)(1 + (tile * SCENE_CODE_T + x * SCENE_CODE_X + y * SCENE_CODE_Y) % SCENE_CODES);
}

static void
_tiles_write(uint8_t bank)
{
	// VDP2 VRAM is written in words (1.2, p. 3).
	volatile uint16_t *vram = (volatile uint16_t *)VDP2_VRAM_ADDR(bank, 0);

	for (uint32_t t = 0; t < SCENE_TILES; t++) {
		for (uint32_t c = 0; c < TILE_CELLS; c++) {
			const uint32_t left = (c & 1) * CELL_DOTS;
			const uint32_t top = (c >> 1) * CELL_DOTS;

			for (uint32_t d = 0; d < CELL_DOTS * CELL_DOTS; d += 2) {
				const uint32_t x = left + (d % CELL_DOTS);
				const uint32_t y = top + (d / CELL_DOTS);

				*vram++ = (uint16_t)((_code(t, x, y) << 8) | _code(t, x + 1, y));
			}
		}
	}
}

static uint32_t
_tile_at(int screen, uint32_t x, uint32_t y)
{
	if (screen == 0) {
		return (((x + y) & 1) != 0) ? 0 :
		    1 + (x * SCENE_NBG0_X + y * SCENE_NBG0_Y + SCENE_NBG0_FIRST) % (SCENE_TILES - 1);
	}
	return 1 + (x * SCENE_NBG1_X + y * SCENE_NBG1_Y + SCENE_NBG1_FIRST) % (SCENE_TILES - 1);
}

static void
_screen_show(int k, vdp2_scrn_t screen, const plane_banks_plan_t *plan)
{
	const uint32_t chars = plan->cg_bank[k] * PLANE_BANKS_BANK_SIZE;
	const vdp2_vram_t page = VDP2_VRAM_ADDR(plan->pn_bank[k], k * PAGE_BYTES);
	volatile uint32_t * const names = (volatile uint32_t *)page;

	for (uint32_t i = 0; i < PAGE_WORDS; i++) {
		names[i] = (chars + _tile_at(k, i % PAGE_TILES, i / PAGE_TILES) * TILE_BYTES) / CHAR_UNIT;
	}
	const vdp2_scrn_cell_format_t format = {
		.scroll_screen = screen,
		.ccc = VDP2_SCRN_CCC_PALETTE_256,
		.char_size = VDP2_SCRN_CHAR_SIZE_2X2,
		.pnd_size = 2,
		.aux_mode = VDP2_SCRN_AUX_MODE_0,
		.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
		.cpd_base = VDP2_VRAM_ADDR(plan->cg_bank[k], 0),
		.palette_base = VDP2_CRAM_ADDR(0)
	};
	const vdp2_scrn_normal_map_t map = { .plane_a = page, .plane_b = page, .plane_c = page, .plane_d = page };

	vdp2_scrn_cell_format_set(&format, &map);
	vdp2_scrn_scroll_x_set(screen, FIX16(0));
	vdp2_scrn_scroll_y_set(screen, FIX16(0));
	vdp2_scrn_priority_set(screen, (uint8_t)(SCREENS - k));
}

#if PLANES_SHARED_CONTROL == CONTROL_UNREAD
static void
_unread(const plane_banks_plan_t *plan)
{
	vdp2_vram_cycp_t cycp = plan->cycp;

	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		for (int at = 0; at < WORD_BITS; at += CMD_BITS) {
			if (((cycp.pt[b].raw >> at) & CMD_NA) == CMD_CG_NBG1) {
				cycp.pt[b].raw |= (uint32_t)CMD_NA << at;
			}
		}
	}
	vdp2_vram_cycp_set(&cycp);
}
#endif

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	plane_banks_screens_t screens = { .vcs_bank = PLANE_BANKS_ANY };
	plane_banks_plan_t plan;

	for (int k = 0; k < SCREENS; k++) {
		screens.nbg[k] = (plane_banks_screen_t){
			.on = true,
			.colours = PLANE_BANKS_COLOURS_256,
			.reduction = 1,
			.pn_size = PAGE_BYTES,
			.cg_size = SCENE_TILES * TILE_BYTES,
			.pn_bank = PLANE_BANKS_ANY,
			.cg_bank = PLANE_BANKS_ANY
		};
	}
#if PLANES_SHARED_CONTROL != CONTROL_APART
	screens.nbg[1].cg_shared = PLANE_BANKS_CG_SHARED(0);
#endif
	(void)plane_banks_set(&screens, &plan);
	assert(plane_banks_check(&screens, &plan));

	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(0);

	for (uint32_t c = 0; c < COLOURS; c++) {
		cram[c] = RGB1555(1, c % 32, (c * SCENE_GREEN_NUM / SCENE_GREEN_DEN) % 32, 31 - (c / SCENE_BLUE_DEN)).raw;
	}
	_tiles_write(plan.cg_bank[0]);
	_screen_show(0, VDP2_SCRN_NBG0, &plan);
	_screen_show(1, VDP2_SCRN_NBG1, &plan);
#if PLANES_SHARED_CONTROL == CONTROL_UNREAD
	_unread(&plan);
#endif
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0 | VDP2_SCRN_DISPTP_NBG1);
	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
