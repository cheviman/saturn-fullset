/**
 *    Name:         main.c
 *    Description:  The palette sample (#83): two PNGs the build converts with satasset, shown as VDP2 cells,
 *                  a 16-colour one on NBG0 and a 256-colour one on NBG1, over the back screen. Its frame is
 *                  checked against the PNGs' own pixels.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include "cells16.h"
#include "cells256.h"

// The back screen, which shows through the transparent dots: make_expected.py expects it there.
#define BACK_COLOR RGB1555(1, 8, 8, 8)

// Pattern name data: one page per layer, 64x64 one-word entries, and all four planes point at the same page.
#define MAP_PAGE_SIZE 0x2000
#define MAP_WIDTH     64
#define MAP_HEIGHT    64

// Where each layer's page lives in VRAM-B. The two pages do not overlap: one page each.
#define NBG0_MAP_ADDR VDP2_VRAM_ADDR(2, 0x0000)
#define NBG1_MAP_ADDR VDP2_VRAM_ADDR(2, MAP_PAGE_SIZE)

// Character pattern data in VRAM-A. The blank cell is 64 bytes of 0 (every dot index 0, the transparent
// code) and is also both layers' CPD base, so a cell's CP number is its byte offset in A0 divided by 32.
// 64 bytes cover a 4bpp cell (32) and an 8bpp cell (64) alike.
#define BLANK_CELL_ADDR VDP2_VRAM_ADDR(0, 0x0000)
#define BLANK_CELL_SIZE 64

// A VDP2 cell is 8x8 dots: 32 bytes at 4bpp and 64 bytes at 8bpp.
#define CELL_SIDE 8
#define CELLS16_CELL_SIZE  32
#define CELLS256_CELL_SIZE 64

// A picture 8 pixels wide is a column of 8x8 cells: one cell per 8 rows of the picture.
#define CELLS16_CPD_SIZE  (CELLS16_CELL_SIZE * (CELLS16_HEIGHT / CELL_SIDE))
#define CELLS256_CPD_SIZE (CELLS256_CELL_SIZE * (CELLS256_HEIGHT / CELL_SIDE))

// The cells are copied a long word (4 bytes) at a time.
#define LONG_BYTES 4

#define CELLS16_CPD_ADDR  VDP2_VRAM_ADDR(0, 0x0040)
#define CELLS256_CPD_ADDR VDP2_VRAM_ADDR(0, 0x0100)

// Colour RAM. Mode 1 (RGB555, 2048 colours), so the mode 1 offsets apply: cells16 takes the first
// 16-colour bank, cells256 the second 256-colour bank (palette number 1 in the PND).
#define CELLS16_PALETTE_ADDR  VDP2_CRAM_MODE_1_OFFSET(0, 0, 0)
#define CELLS256_PALETTE_ADDR VDP2_CRAM_MODE_1_OFFSET(1, 0, 0)

// Top-left pixel of each picture on screen, and the cell column and row that pixel falls in.
// make_expected.py uses the same place: change one, change the other.
#define CELLS16_X  128
#define CELLS16_Y  48
#define CELLS256_X 192
#define CELLS256_Y 48

#define CELLS16_CELL_COL  (CELLS16_X / CELL_SIDE)
#define CELLS16_CELL_ROW  (CELLS16_Y / CELL_SIDE)
#define CELLS256_CELL_COL (CELLS256_X / CELL_SIDE)
#define CELLS256_CELL_ROW (CELLS256_Y / CELL_SIDE)

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), BACK_COLOR);
	// Colour RAM mode 1: Janus's init already selects it, but the palette offsets below are the mode 1
	// ones, so it is said here explicitly.
	vdp2_cram_mode_set(1);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp2_scrn_cell_format_t nbg0 = {
		.scroll_screen = VDP2_SCRN_NBG0,
		.ccc = VDP2_SCRN_CCC_PALETTE_16,
		.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
		.pnd_size = 1,
		.aux_mode = VDP2_SCRN_AUX_MODE_1,
		.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
		.cpd_base = BLANK_CELL_ADDR,
		.palette_base = CELLS16_PALETTE_ADDR
	};
	vdp2_scrn_normal_map_t nbg0_map = {
		.plane_a = NBG0_MAP_ADDR,
		.plane_b = NBG0_MAP_ADDR,
		.plane_c = NBG0_MAP_ADDR,
		.plane_d = NBG0_MAP_ADDR
	};
	vdp2_scrn_cell_format_set(&nbg0, &nbg0_map);

	vdp2_scrn_cell_format_t nbg1 = {
		.scroll_screen = VDP2_SCRN_NBG1,
		.ccc = VDP2_SCRN_CCC_PALETTE_256,
		.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
		.pnd_size = 1,
		.aux_mode = VDP2_SCRN_AUX_MODE_1,
		.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
		.cpd_base = BLANK_CELL_ADDR,
		.palette_base = CELLS256_PALETTE_ADDR
	};
	vdp2_scrn_normal_map_t nbg1_map = {
		.plane_a = NBG1_MAP_ADDR,
		.plane_b = NBG1_MAP_ADDR,
		.plane_c = NBG1_MAP_ADDR,
		.plane_d = NBG1_MAP_ADDR
	};
	vdp2_scrn_cell_format_set(&nbg1, &nbg1_map);

	// Character pattern data: the blank cell first, then each picture's cells. Copied 32 bits at a time
	// (cells16[] and cells256[] are aligned(4)), as the asset sample copies its picture.
	volatile uint32_t *blank = (volatile uint32_t *)BLANK_CELL_ADDR;
	for (uint32_t i = 0; i < BLANK_CELL_SIZE / LONG_BYTES; i++) {
		blank[i] = 0;
	}

	volatile uint32_t *cpd16 = (volatile uint32_t *)CELLS16_CPD_ADDR;
	const uint32_t *src16 = (const uint32_t *)cells16;
	for (uint32_t i = 0; i < CELLS16_CPD_SIZE / LONG_BYTES; i++) {
		cpd16[i] = src16[i];
	}

	volatile uint32_t *cpd256 = (volatile uint32_t *)CELLS256_CPD_ADDR;
	const uint32_t *src256 = (const uint32_t *)cells256;
	for (uint32_t i = 0; i < CELLS256_CPD_SIZE / LONG_BYTES; i++) {
		cpd256[i] = src256[i];
	}

	// Palettes: CRAM takes word or long word writes, never bytes; one word a colour.
	volatile uint16_t *cram16 = (volatile uint16_t *)CELLS16_PALETTE_ADDR;
	for (uint32_t i = 0; i < CELLS16_COLORS; i++) {
		cram16[i] = cells16_palette[i];
	}
	volatile uint16_t *cram256 = (volatile uint16_t *)CELLS256_PALETTE_ADDR;
	for (uint32_t i = 0; i < CELLS256_COLORS; i++) {
		cram256[i] = cells256_palette[i];
	}

	// Both maps start as the blank cell, so everything outside the two pictures is transparent and the
	// back screen shows through. 16-bit writes: a PND entry is one word.
	volatile uint16_t *map0 = (volatile uint16_t *)NBG0_MAP_ADDR;
	uint16_t blank0 = VDP2_SCRN_PND_CONFIG_1(1, BLANK_CELL_ADDR, CELLS16_PALETTE_ADDR);
	for (uint32_t i = 0; i < MAP_WIDTH * MAP_HEIGHT; i++) {
		map0[i] = blank0;
	}

	volatile uint16_t *map1 = (volatile uint16_t *)NBG1_MAP_ADDR;
	uint16_t blank1 = VDP2_SCRN_PND_CONFIG_5(1, BLANK_CELL_ADDR, CELLS256_PALETTE_ADDR);
	for (uint32_t i = 0; i < MAP_WIDTH * MAP_HEIGHT; i++) {
		map1[i] = blank1;
	}

	// The pictures themselves: one 8x8 cell per 8 rows of the picture, down a single cell column.
	for (uint32_t i = 0; i < CELLS16_HEIGHT / CELL_SIDE; i++) {
		map0[(CELLS16_CELL_ROW + i) * MAP_WIDTH + CELLS16_CELL_COL] =
		    VDP2_SCRN_PND_CONFIG_1(1, CELLS16_CPD_ADDR + i * CELLS16_CELL_SIZE, CELLS16_PALETTE_ADDR);
	}
	for (uint32_t i = 0; i < CELLS256_HEIGHT / CELL_SIDE; i++) {
		map1[(CELLS256_CELL_ROW + i) * MAP_WIDTH + CELLS256_CELL_COL] =
		    VDP2_SCRN_PND_CONFIG_5(1, CELLS256_CPD_ADDR + i * CELLS256_CELL_SIZE, CELLS256_PALETTE_ADDR);
	}

	//? These cycle patterns are checked in htmlsaturn and not yet on the console, so the slot choice is
	//   unproven on hardware.
	// A0 holds the character pattern data: NBG0's 16-colour reads take one slot and NBG1's 256-colour
	// reads two, as a 256-colour cell holds twice the bytes of a 16-colour one; the rest are no access.
	vdp2_vram_cycp_bank_t cycp_a0 = {
		.raw = (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 0) | (VDP2_VRAM_CYCP_CHPNDR_NBG1 << 4) |
		    (VDP2_VRAM_CYCP_CHPNDR_NBG1 << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
	};
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &cycp_a0);

	// A1 holds nothing: the whole bank is no access.
	vdp2_vram_cycp_bank_t cycp_a1 = {
		.raw = (VDP2_VRAM_CYCP_NO_ACCESS << 0) | (VDP2_VRAM_CYCP_NO_ACCESS << 4) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
	};
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A1, &cycp_a1);

	// B0 holds the two pattern name pages: one read slot each.
	vdp2_vram_cycp_bank_t cycp_b0 = {
		.raw = (VDP2_VRAM_CYCP_PNDR_NBG0 << 0) | (VDP2_VRAM_CYCP_PNDR_NBG1 << 4) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
	};
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_B0, &cycp_b0);

	// B1 holds nothing but the back screen's colour word, which is not read through these slots: the
	// whole bank is no access.
	vdp2_vram_cycp_bank_t cycp_b1 = {
		.raw = (VDP2_VRAM_CYCP_NO_ACCESS << 0) | (VDP2_VRAM_CYCP_NO_ACCESS << 4) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
	};
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_B1, &cycp_b1);

	vdp2_scrn_priority_set(VDP2_SCRN_NBG0, 1);
	vdp2_scrn_priority_set(VDP2_SCRN_NBG1, 1);
	// DISPTP, not DISP: VDP2_SCRN_DISP_NBG0 (0x0101) also sets BGON's N0TPON, which turns the
	// transparent code off and draws the blank cells black instead of letting the back screen through.
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0 | VDP2_SCRN_DISPTP_NBG1);

	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}
