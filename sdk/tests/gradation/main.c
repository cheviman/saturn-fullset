/**
 *    Name:         main.c
 *    Description:  The gradation test's program (#308): draws scene GRADATION_SCENE of scenes.h, Figure 12.4's
 *                  three screens (NBG0 over NBG1 over NBG2 in stripes) with their colour calculation on in add
 *                  mode, and turns the gradation calculation on for one of them through the 2D layer
 *                  (gradation.h), or leaves it off. gradation.py works out each scene's frame from scenes.h alone
 *                  and checks the one this program leaves.
 *    Version:      0.1.2
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *                  13-12-2026 (0.1.1: vdp2_cram_mode_set given the mode, not mode 0's size, #730)
 *                  14-12-2026 (0.1.2: the colour RAM modes by vdp2/cram.h's names, #760)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <gradation.h>
#include "scenes.h"

#ifndef GRADATION_SCENE
#error "GRADATION_SCENE: the scene of scenes.h this disc draws"
#endif

// RAMCTL's colour RAM mode 0, VDP2_CRAM_MODE_0: 1024 colours of 5 bits a channel, the mode the palettes are written
// in (CRMD = 00; ST-058-R2 3.4, Color RAM Mode, p. 43-45). VDP2_CRAM_MODE_0_SIZE, the bytes it fills, was passed before
// #730 and landed as mode 0 only because 800H << 12 is cut to 0 in RAMCTL's 16 bits; the setter asserts on it (#760).

// Field indexes of a row, in scenes.h's order.
#define FIELD_GRADATION 0
#define FIELD_SCREEN 1

// The VDP2 VRAM is four banks of 128 KB (A0, A1, B0, B1); VDP2_VRAM_ADDR takes the bank and the offset in it.
#define VDP2_BANK_SIZE 0x20000
#define SCENE_VDP2_ADDR(offset) VDP2_VRAM_ADDR((offset) / VDP2_BANK_SIZE, (offset) % VDP2_BANK_SIZE)

// A page's pattern name table is 64x64 cells.
#define PAGE_CELLS 64
// A character number counts in 32-byte characters: 8x8 dots, 4 bits a dot, one 32-bit word a row.
#define CHAR_BYTES 32
#define CELL_WORDS 8
#define CELL_DOTS 8
// A 16-colour palette is 16 colour RAM words.
#define PALETTE_WORDS 16
// One 1 in each 4-bit dot: 0x11111111.
#define DOTS_ONE 0x11111111
// The palette number, the high word of a two-word pattern name.
#define SCENE_PALETTE 0
#define PND_PALETTE_SHIFT 16

// A cycle pattern bank's eight timings, four bits each, T0 in bits 3-0.
#define CYCP_SLOT_BITS 4
#define CYCP_SLOTS 8

static const vdp2_scrn_t _screens[SCENE_SCREENS] = { VDP2_SCRN_NBG0, VDP2_SCRN_NBG1, VDP2_SCRN_NBG2 };

static int16_t _field(uint32_t field);
static void _vdp2_set(void);
static void _page_fill(uint32_t n);
static uint32_t _cycp(const uint32_t *first, uint32_t count);

static int16_t
_field(uint32_t field)
{
	return scene_rows[GRADATION_SCENE * SCENE_FIELDS + field];
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(SCENE_VDP2_ADDR(SCENE_BACK_VRAM),
	    RGB1555(1, SCENE_BACK_R, SCENE_BACK_G, SCENE_BACK_B));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	_vdp2_set();

	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

static void
_vdp2_set(void)
{
	// Banks A and B each split in two: the characters in A0, the pages in B0.
	const vdp2_vram_ctl_t vram_ctl = {
		.coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_VRAM,
		.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH
	};
	vdp2_vram_control_set(&vram_ctl);

	// Colour RAM mode 0, which the gradation calculation needs (p. 238), and the palette at entry 0.
	vdp2_cram_mode_set(VDP2_CRAM_MODE_0);
	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(0);
	for (uint32_t i = 0; i < PALETTE_WORDS; i++) {
		cram[i] = scene_palette[i];
	}

	// The characters: every dot of character k at k.
	volatile uint32_t * const chars = (volatile uint32_t *)SCENE_VDP2_ADDR(SCENE_CHAR_VRAM);
	for (uint32_t k = 0; k < SCENE_CHARS; k++) {
		for (uint32_t r = 0; r < CELL_WORDS; r++) {
			chars[k * CELL_WORDS + r] = k * DOTS_ONE;
		}
	}

	for (uint32_t n = 0; n < SCENE_SCREENS; n++) {
		_page_fill(n);

		const uint32_t page = SCENE_VDP2_ADDR(SCENE_PAGE_VRAM + n * SCENE_PAGE_BYTES);
		const vdp2_scrn_cell_format_t format = {
			.scroll_screen = _screens[n],
			.ccc = VDP2_SCRN_CCC_PALETTE_16,
			.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
			.pnd_size = 2,
			.aux_mode = VDP2_SCRN_AUX_MODE_0,
			.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
			.cpd_base = SCENE_VDP2_ADDR(SCENE_CHAR_VRAM),
			.palette_base = VDP2_CRAM_ADDR(SCENE_PALETTE * PALETTE_WORDS)
		};
		const vdp2_scrn_normal_map_t map = {
			.plane_a = page,
			.plane_b = page,
			.plane_c = page,
			.plane_d = page
		};
		vdp2_scrn_cell_format_set(&format, &map);
		vdp2_scrn_scroll_x_set(_screens[n], FIX16(0));
		vdp2_scrn_scroll_y_set(_screens[n], FIX16(0));
		vdp2_scrn_priority_set(_screens[n], (uint8_t)scene_priority[n]);
		// Each screen's colour calculation on, in add mode: the top image plus its second image, exact (p. 235).
		vdp2_scrn_cc_set(_screens[n]);
	}
	vdp2_scrn_cc_mode_set(VDP2_SCRN_CC_ADD);
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0 | VDP2_SCRN_DISPTP_NBG1 | VDP2_SCRN_DISPTP_NBG2);

	// Cycle patterns: screen n reads its characters from A0 and its pattern names from B0, both on timing Tn
	// (one read each for 16 colours, Table 3.3, p. 34).
	const uint32_t chpndr[SCENE_SCREENS] = { VDP2_VRAM_CYCP_CHPNDR_NBG0, VDP2_VRAM_CYCP_CHPNDR_NBG1,
	    VDP2_VRAM_CYCP_CHPNDR_NBG2 };
	const uint32_t pndr[SCENE_SCREENS] = { VDP2_VRAM_CYCP_PNDR_NBG0, VDP2_VRAM_CYCP_PNDR_NBG1,
	    VDP2_VRAM_CYCP_PNDR_NBG2 };
	const vdp2_vram_cycp_bank_t cycp_a0 = { .raw = _cycp(chpndr, SCENE_SCREENS) };
	const vdp2_vram_cycp_bank_t cycp_b0 = { .raw = _cycp(pndr, SCENE_SCREENS) };
	const vdp2_vram_cycp_bank_t cycp_none = { .raw = _cycp(NULL, 0) };
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &cycp_a0);
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A1, &cycp_none);
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_B0, &cycp_b0);
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_B1, &cycp_none);

	if (_field(FIELD_GRADATION) != 0) {
		gradation_set(_screens[_field(FIELD_SCREEN)]);
	} else {
		gradation_clear();
	}
}

// A bank's cycle pattern: first[0..count-1] on T0 onwards, no access on the rest.
static uint32_t
_cycp(const uint32_t *first, uint32_t count)
{
	uint32_t raw = 0;

	for (uint32_t t = 0; t < CYCP_SLOTS; t++) {
		const uint32_t command = (t < count) ? first[t] : VDP2_VRAM_CYCP_NO_ACCESS;
		raw |= command << (t * CYCP_SLOT_BITS);
	}

	return raw;
}

// Writes screen n's page of 64x64 two-word pattern names: the high word the palette number, the low word the
// character number counted in CHAR_BYTES characters from the character base, as scenes.h lays it out.
static void
_page_fill(uint32_t n)
{
	volatile uint32_t * const pnd = (volatile uint32_t *)SCENE_VDP2_ADDR(SCENE_PAGE_VRAM + n * SCENE_PAGE_BYTES);

	for (uint32_t r = 0; r < PAGE_CELLS; r++) {
		for (uint32_t c = 0; c < PAGE_CELLS; c++) {
			const uint32_t x = c * CELL_DOTS;
			uint32_t chr = 0;
			if (x < (uint32_t)scene_right[n]) {
				chr = (uint32_t)(((x / SCENE_STRIPE_DOTS) % 2 == 0) ? scene_char_a[n] : scene_char_b[n]);
			}
			pnd[r * PAGE_CELLS + c] = ((uint32_t)SCENE_PALETTE << PND_PALETTE_SHIFT) |
			    (SCENE_CHAR_VRAM / CHAR_BYTES + chr);
		}
	}
}
