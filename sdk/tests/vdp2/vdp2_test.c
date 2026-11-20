/**
 *    Name:         vdp2_test.c
 *    Description:  Host-side test for Janus's VDP2 scroll screen setters: checks that a scroll screen
 *                  set as cells after being set as a bitmap leaves the same register shadow as a screen
 *                  set as cells from the start, catching issue #78 (a scroll screen not reset going
 *                  from bitmap to cell format).
 *    Version:      0.1.0
 *    Created:      20-11-2026
 *    Modified:     20-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <vdp2/cram.h>
#include <vdp2/map.h>
#include <vdp2/scrn.h>
#include <vdp2/vram.h>

#include "vdp-internal.h"

// Defined here so the setters (linked from vdp2_scrn_cell.c and vdp2_scrn_bitmap.c) find it through
// _state_vdp2().
struct state_vdp2 __state_vdp2;

// Same body as Janus's vdp2_cram.c; that file is not built because its other functions write the
// VDP2's ports and the CPU's DMAC.
vdp2_cram_mode_t vdp2_cram_mode_get(void) {
	return (vdp2_cram_mode_t)((__state_vdp2.shadow_regs.ramctl >> 12) & 0x03);
}

// CRAM mode 1 in RAMCTL bits 12-13, the mode Janus's __vdp2_cram_init() sets at start.
#define RAMCTL_CRAM_MODE_1 0x1000

typedef struct {
	vdp2_scrn_t screen;
	const char *name;
	bool in_chctlb;
	uint16_t bitmap_enable;
} screen_info_t;

// The bit vdp2_scrn_bitmap_ccc_set() sets for the screen (0x0002 in CHCTLA for NBG0, 0x0200 in CHCTLA
// for NBG1, 0x0200 in CHCTLB for RBG0), which the emulator reads as the screen's bitmap enable
// (emu/src/vdp2/vdp2.cpp: N0BMEN, N1BMEN, R0BMEN).
static const screen_info_t screens[] = {
	{ VDP2_SCRN_NBG0,    "NBG0",    false, 0x0002 },
	{ VDP2_SCRN_NBG1,    "NBG1",    false, 0x0200 },
	{ VDP2_SCRN_RBG0,    "RBG0",    true,  0x0200 },
	{ VDP2_SCRN_RBG0_PA, "RBG0_PA", true,  0x0200 },
	{ VDP2_SCRN_RBG0_PB, "RBG0_PB", true,  0x0200 },
};

static const size_t SCREEN_COUNT = sizeof screens / sizeof screens[0];

static void reset_state(void) {
	memset(&__state_vdp2, 0, sizeof __state_vdp2);
	__state_vdp2.shadow_regs.ramctl = RAMCTL_CRAM_MODE_1;
}

// Cells B: the format every case ends with.
static void fill_cells_b(vdp2_scrn_cell_format_t *fmt, vdp2_scrn_normal_map_t *map, vdp2_scrn_t scrn) {
	memset(fmt, 0, sizeof *fmt);
	memset(map, 0, sizeof *map);
	fmt->scroll_screen = scrn;
	fmt->ccc = VDP2_SCRN_CCC_PALETTE_16;
	fmt->char_size = VDP2_SCRN_CHAR_SIZE_1X1;
	fmt->pnd_size = 1;
	fmt->aux_mode = VDP2_SCRN_AUX_MODE_0;
	fmt->plane_size = VDP2_SCRN_PLANE_SIZE_1X1;
	fmt->cpd_base = VDP2_VRAM_ADDR(0, 0x00000);
	fmt->palette_base = VDP2_CRAM_ADDR(0x0100);
	map->plane_a = VDP2_VRAM_ADDR(2, 0x00000);
	map->plane_b = VDP2_VRAM_ADDR(2, 0x00800);
	map->plane_c = VDP2_VRAM_ADDR(2, 0x01000);
	map->plane_d = VDP2_VRAM_ADDR(2, 0x01800);
}

// The three ways RBG0 is named to the setters.
#define SCRN_RBG0_ANY	(VDP2_SCRN_RBG0 | VDP2_SCRN_RBG0_PA | VDP2_SCRN_RBG0_PB)

// Cells A: a different cell format, used to verify that re-setting cells from a different cell format
// also produces the correct shadow.
static void fill_cells_a(vdp2_scrn_cell_format_t *fmt, vdp2_scrn_normal_map_t *map, vdp2_scrn_t scrn) {
	memset(fmt, 0, sizeof *fmt);
	memset(map, 0, sizeof *map);
	fmt->scroll_screen = scrn;
	fmt->ccc = VDP2_SCRN_CCC_PALETTE_256;
	fmt->char_size = VDP2_SCRN_CHAR_SIZE_2X2;
	fmt->pnd_size = 2;
	fmt->aux_mode = VDP2_SCRN_AUX_MODE_1;
	//? #93: vdp2_scrn_plane_size_set writes RBG0's plane size into PLSZ's screen-over bits (10-11,
	//  14-15), which the 1x1 planes of cells B never clear. Until it is fixed RBG0 keeps cells B's 1x1
	//  planes here, so its 'cells after cells' measures what the other fields leave and not #93.
	fmt->plane_size = ((scrn & SCRN_RBG0_ANY) != 0) ? VDP2_SCRN_PLANE_SIZE_1X1 : VDP2_SCRN_PLANE_SIZE_2X2;
	fmt->cpd_base = VDP2_VRAM_ADDR(3, 0x04000);
	fmt->palette_base = VDP2_CRAM_ADDR(0x0300);
	map->plane_a = VDP2_VRAM_ADDR(1, 0x08000);
	map->plane_b = VDP2_VRAM_ADDR(1, 0x0A000);
	map->plane_c = VDP2_VRAM_ADDR(1, 0x0C000);
	map->plane_d = VDP2_VRAM_ADDR(1, 0x0E000);
}

// Bitmap: 512x512 is a size every one of the five screens has; a non-zero palette base so the bitmap
// palette number register gets bits.
static void fill_bitmap(vdp2_scrn_bitmap_format_t *fmt, vdp2_scrn_t scrn) {
	memset(fmt, 0, sizeof *fmt);
	fmt->scroll_screen = scrn;
	fmt->ccc = VDP2_SCRN_CCC_PALETTE_256;
	fmt->bitmap_size = VDP2_SCRN_BITMAP_SIZE_512X512;
	fmt->palette_base = VDP2_CRAM_ADDR(0x0300);
	fmt->bitmap_base = VDP2_VRAM_ADDR(2, 0x00000);
}

// Copies made with memcpy, not by assignment: regs_equal() compares the whole structures with memcmp,
// and assignment may leave their padding (MSVC pads vdp2_ioregs_t to 296 bytes) with any value.
static void cells_from_start(vdp2_scrn_t scrn, vdp2_ioregs_t *out) {
	vdp2_scrn_cell_format_t fmt;
	vdp2_scrn_normal_map_t map;
	reset_state();
	fill_cells_b(&fmt, &map, scrn);
	vdp2_scrn_cell_format_set(&fmt, &map);
	memcpy(out, &__state_vdp2.shadow_regs, sizeof *out);
}

static void bitmap_alone(vdp2_scrn_t scrn, vdp2_ioregs_t *out) {
	vdp2_scrn_bitmap_format_t fmt;
	reset_state();
	fill_bitmap(&fmt, scrn);
	vdp2_scrn_bitmap_format_set(&fmt);
	memcpy(out, &__state_vdp2.shadow_regs, sizeof *out);
}

static void cells_after_cells(vdp2_scrn_t scrn, vdp2_ioregs_t *out) {
	vdp2_scrn_cell_format_t fmt_a, fmt_b;
	vdp2_scrn_normal_map_t map_a, map_b;
	reset_state();
	fill_cells_a(&fmt_a, &map_a, scrn);
	vdp2_scrn_cell_format_set(&fmt_a, &map_a);
	fill_cells_b(&fmt_b, &map_b, scrn);
	vdp2_scrn_cell_format_set(&fmt_b, &map_b);
	memcpy(out, &__state_vdp2.shadow_regs, sizeof *out);
}

static void cells_after_bitmap(vdp2_scrn_t scrn, vdp2_ioregs_t *out) {
	vdp2_scrn_bitmap_format_t bfmt;
	vdp2_scrn_cell_format_t cfmt;
	vdp2_scrn_normal_map_t cmap;
	reset_state();
	fill_bitmap(&bfmt, scrn);
	vdp2_scrn_bitmap_format_set(&bfmt);
	fill_cells_b(&cfmt, &cmap, scrn);
	vdp2_scrn_cell_format_set(&cfmt, &cmap);
	memcpy(out, &__state_vdp2.shadow_regs, sizeof *out);
}

typedef struct {
	const char *name;
	size_t offset;
} reg_entry_t;

// The registers the screen setters write, in the order they appear in vdp2_ioregs_t.
static const reg_entry_t reg_table[] = {
	{ "RAMCTL",  offsetof(vdp2_ioregs_t, ramctl)  },
	{ "BGON",    offsetof(vdp2_ioregs_t, bgon)    },
	{ "CHCTLA",  offsetof(vdp2_ioregs_t, chctla)  },
	{ "CHCTLB",  offsetof(vdp2_ioregs_t, chctlb)  },
	{ "BMPNA",   offsetof(vdp2_ioregs_t, bmpna)   },
	{ "BMPNB",   offsetof(vdp2_ioregs_t, bmpnb)   },
	{ "PNCN0",   offsetof(vdp2_ioregs_t, pncn0)   },
	{ "PNCN1",   offsetof(vdp2_ioregs_t, pncn1)   },
	{ "PNCN2",   offsetof(vdp2_ioregs_t, pncn2)   },
	{ "PNCN3",   offsetof(vdp2_ioregs_t, pncn3)   },
	{ "PNCR",    offsetof(vdp2_ioregs_t, pncr)    },
	{ "PLSZ",    offsetof(vdp2_ioregs_t, plsz)    },
	{ "MPOFN",   offsetof(vdp2_ioregs_t, mpofn)   },
	{ "MPOFR",   offsetof(vdp2_ioregs_t, mpofr)   },
	{ "MPABN0",  offsetof(vdp2_ioregs_t, mpabn0)  },
	{ "MPCDN0",  offsetof(vdp2_ioregs_t, mpcdn0)  },
	{ "MPABN1",  offsetof(vdp2_ioregs_t, mpabn1)  },
	{ "MPCDN1",  offsetof(vdp2_ioregs_t, mpcdn1)  },
	{ "MPABN2",  offsetof(vdp2_ioregs_t, mpabn2)  },
	{ "MPCDN2",  offsetof(vdp2_ioregs_t, mpcdn2)  },
	{ "MPABN3",  offsetof(vdp2_ioregs_t, mpabn3)  },
	{ "MPCDN3",  offsetof(vdp2_ioregs_t, mpcdn3)  },
	{ "MPABRA",  offsetof(vdp2_ioregs_t, mpabra)  },
	{ "MPCDRA",  offsetof(vdp2_ioregs_t, mpcdra)  },
	{ "MPEFRA",  offsetof(vdp2_ioregs_t, mpefra)  },
	{ "MPGHRA",  offsetof(vdp2_ioregs_t, mpghra)  },
	{ "MPIJRA",  offsetof(vdp2_ioregs_t, mpijra)  },
	{ "MPKLRA",  offsetof(vdp2_ioregs_t, mpklra)  },
	{ "MPMNRA",  offsetof(vdp2_ioregs_t, mpmnra)  },
	{ "MPOPRA",  offsetof(vdp2_ioregs_t, mpopra)  },
	{ "MPABRB",  offsetof(vdp2_ioregs_t, mpabrb)  },
	{ "MPCDRB",  offsetof(vdp2_ioregs_t, mpcdrb)  },
	{ "MPEFRB",  offsetof(vdp2_ioregs_t, mpefrb)  },
	{ "MPGHRB",  offsetof(vdp2_ioregs_t, mpghrb)  },
	{ "MPIJRB",  offsetof(vdp2_ioregs_t, mpijrb)  },
	{ "MPKLRB",  offsetof(vdp2_ioregs_t, mpklrb)  },
	{ "MPMNRB",  offsetof(vdp2_ioregs_t, mpmnrb)  },
	{ "MPOPRB",  offsetof(vdp2_ioregs_t, mpoprb)  },
	{ "CRAOFA",  offsetof(vdp2_ioregs_t, craofa)  },
	{ "CRAOFB",  offsetof(vdp2_ioregs_t, craofb)  },
};

static const size_t REG_TABLE_COUNT = sizeof reg_table / sizeof reg_table[0];

static uint16_t read_reg(const vdp2_ioregs_t *regs, size_t offset) {
	uint16_t val;
	memcpy(&val, (const uint8_t *)regs + offset, sizeof val);
	return val;
}

// The whole register file is compared, so a setter writing a register the table doesn't name still
// fails the check; the table only names what differs.
static bool regs_equal(const vdp2_ioregs_t *control, const vdp2_ioregs_t *got) {
	return memcmp(control, got, sizeof *control) == 0;
}

static void print_reg_diffs(const vdp2_ioregs_t *control, const vdp2_ioregs_t *got) {
	bool any_table_diff = false;
	for (size_t i = 0; i < REG_TABLE_COUNT; i++) {
		uint16_t c = read_reg(control, reg_table[i].offset);
		uint16_t g = read_reg(got, reg_table[i].offset);
		if (c != g) {
			any_table_diff = true;
			printf("     %-7s control 0x%04X, got 0x%04X\n", reg_table[i].name, c, g);
		}
	}
	if (memcmp(control, got, sizeof *control) != 0 && !any_table_diff) {
		printf("     a register outside the table differs\n");
	}
}

static int g_checks = 0;
static int g_failures = 0;

static void check(const char *screen_name, const char *what, bool passed) {
	g_checks++;
	if (passed) {
		printf("ok   %s: %s\n", screen_name, what);
	} else {
		printf("FAIL %s: %s\n", screen_name, what);
		g_failures++;
	}
}

int main(void) {
	for (size_t s = 0; s < SCREEN_COUNT; s++) {
		const screen_info_t *info = &screens[s];
		vdp2_scrn_t scrn = info->screen;

		vdp2_ioregs_t from_start;
		vdp2_ioregs_t bmap;
		vdp2_ioregs_t after_cells;
		vdp2_ioregs_t after_bmap;
		cells_from_start(scrn, &from_start);
		bitmap_alone(scrn, &bmap);
		cells_after_cells(scrn, &after_cells);
		cells_after_bitmap(scrn, &after_bmap);

		// Check 1: bitmap alone sets the bitmap bit
		uint16_t bmap_reg = info->in_chctlb ? bmap.chctlb : bmap.chctla;
		uint16_t start_reg = info->in_chctlb ? from_start.chctlb : from_start.chctla;
		bool bit_set = (bmap_reg & info->bitmap_enable) != 0;
		bool bit_clear = (start_reg & info->bitmap_enable) == 0;
		bool passed1 = bit_set && bit_clear;
		check(info->name, "bitmap alone sets the bitmap bit", passed1);
		if (!passed1) {
			printf("     bitmap 0x%04X, cells 0x%04X, mask 0x%04X\n", bmap_reg, start_reg, info->bitmap_enable);
		}

		// Check 2: cells after cells = cells from the start
		bool passed2 = regs_equal(&from_start, &after_cells);
		check(info->name, "cells after cells = cells from the start", passed2);
		if (!passed2) {
			print_reg_diffs(&from_start, &after_cells);
		}

		// Check 3: cells after bitmap = cells from the start
		bool passed3 = regs_equal(&from_start, &after_bmap);
		check(info->name, "cells after bitmap = cells from the start", passed3);
		if (!passed3) {
			print_reg_diffs(&from_start, &after_bmap);
		}
	}

	if (g_failures == 0) {
		printf("all %d checks ok\n", g_checks);
	} else {
		printf("%d of %d checks failed\n", g_failures, g_checks);
	}
	return g_failures ? 1 : 0;
}
