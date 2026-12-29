/**
 *    Name:         main.c
 *    Description:  The special colour calculation modes (SFCCMD, ST-058-R2 12.3, p. 245-247) as vdp2_scrn_sf_cc_mode_set
 *                  sets them (#1139): NBG k in mode k, each with the same patch of eight cases over the blue back screen,
 *                  the characters' special bit at 0 and at 1 by colour codes in and out of the special function code and
 *                  colours with their MSB at 0 and at 1. scrn_sf_cc.py says which are blended.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <plane_banks.h>
#include <string.h>

#ifndef SCRN_SF_CC_CONTROL
#define SCRN_SF_CC_CONTROL 0
#endif

#define NBGS			4
// The VDP2 VRAM's four banks of 128 KB (ST-058-R2 Figure 3.1, p. 27).
#define BANK_SIZE		0x20000
// A page of 64 x 64 two-word pattern names (4.6); cells of 8 x 8 dots in 16 colours, 32 bytes.
#define PAGE_CELLS		64
#define PAGE_BYTES		(PAGE_CELLS * PAGE_CELLS * 4)
#define CHAR_BYTES		32
#define CHAR_WORDS		(CHAR_BYTES / 4)
#define CHARS			16
#define DOTS_ONE		0x11111111UL
// Pattern names from two banks, one of A0 and B0 and one of A1 and B1 (3.3, p. 33): NBG0's and NBG2's pages in A0, NBG1's
// and NBG3's in A1. NBG k's characters in bank k, after the room of two pages.
#define PAGE_BANK(k)		((k) % 2)
#define PAGE_VRAM(k)		VDP2_VRAM_ADDR(PAGE_BANK(k), ((k) / 2) * PAGE_BYTES)
#define CHAR_OFFSET		(2 * PAGE_BYTES)
#define CHAR_VRAM(k)		VDP2_VRAM_ADDR(k, CHAR_OFFSET)
// A character number is its address in units of 32 bytes.
#define CHAR_NUMBER(k)		((((k) * BANK_SIZE) + CHAR_OFFSET) / CHAR_BYTES)
// A two-word pattern name's special colour calculation bit (Figure 4.8: bit 28).
#define PND_SPECIAL_CC		(1UL << 28)

#define BACK_BANK		3
#define BACK_OFFSET		0x1F000
#define BACK_RESERVED		0x1000

// The patches, in cells: scrn_sf_cc.py reads these.
#define SCENE_LEFT		2
#define SCENE_PITCH		9
#define SCENE_TOP		4
#define SCENE_CASE_W		2
#define SCENE_CASE_H		4
// The colour codes from SCENE_CODE on: the first two are in the special function code, the other two aren't; the odd ones'
// colours have their MSB at 1.
#define SCENE_CODE		4
#define SCENE_CODES		4
// 16 : 16 as the manual counts it, near enough half and half (p. 244).
#define SCENE_RATIO		15

static const vdp2_scrn_t _nbgs[NBGS] = { VDP2_SCRN_NBG0, VDP2_SCRN_NBG1, VDP2_SCRN_NBG2, VDP2_SCRN_NBG3 };

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}

// NBG k's characters, character c every dot at code c, and its page: the patch, blank around it.
static void
_picture_put(uint32_t k)
{
	volatile uint32_t * const chars = (volatile uint32_t *)CHAR_VRAM(k);
	volatile uint32_t * const page = (volatile uint32_t *)PAGE_VRAM(k);

	for (uint32_t i = 0; i < (CHARS * CHAR_WORDS); i++) {
		chars[i] = (i / CHAR_WORDS) * DOTS_ONE;
	}
	for (uint32_t i = 0; i < (PAGE_CELLS * PAGE_CELLS); i++) {
		page[i] = CHAR_NUMBER(k);
	}
	for (uint32_t y = 0; y < (2 * SCENE_CASE_H); y++) {
		const uint32_t special = (y < SCENE_CASE_H) ? 0 : PND_SPECIAL_CC;

		for (uint32_t x = 0; x < (SCENE_CODES * SCENE_CASE_W); x++) {
			page[((SCENE_TOP + y) * PAGE_CELLS) + SCENE_LEFT + (k * SCENE_PITCH) + x] =
			    special | (CHAR_NUMBER(k) + SCENE_CODE + (x / SCENE_CASE_W));
		}
	}
}

int
main(void)
{
	const vdp2_vram_ctl_t vram_ctl = {
		.coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_VRAM,
		.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH
	};
	plane_banks_screens_t screens;
	plane_banks_plan_t plan;

	vdp2_vram_control_set(&vram_ctl);
	vdp2_cram_mode_set(VDP2_CRAM_MODE_1);
	for (uint32_t i = 0; i < SCENE_CODES; i++) {
		MEMORY_WRITE(16, VDP2_CRAM_ADDR(SCENE_CODE + i), RGB1555(i & 1, 31, 0, 0).raw);
	}
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(BACK_BANK, BACK_OFFSET), RGB1555(1, 0, 0, 31));

	memset(&screens, 0, sizeof(screens));
	for (uint32_t k = 0; k < NBGS; k++) {
		const vdp2_scrn_cell_format_t format = {
			.scroll_screen = _nbgs[k],
			.ccc = VDP2_SCRN_CCC_PALETTE_16,
			.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
			.pnd_size = 2,
			.aux_mode = VDP2_SCRN_AUX_MODE_0,
			.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
			.cpd_base = CHAR_VRAM(k),
			.palette_base = VDP2_CRAM_ADDR(0)
		};
		const vdp2_scrn_normal_map_t map = {
			.plane_a = PAGE_VRAM(k), .plane_b = PAGE_VRAM(k), .plane_c = PAGE_VRAM(k), .plane_d = PAGE_VRAM(k)
		};

		_picture_put(k);
		vdp2_scrn_cell_format_set(&format, &map);
		vdp2_scrn_priority_set(_nbgs[k], 1 + k);
		vdp2_scrn_cc_set(_nbgs[k]);
		vdp2_scrn_cc_ratio_set(_nbgs[k], SCENE_RATIO);
#if !SCRN_SF_CC_CONTROL
		vdp2_scrn_sf_cc_mode_set(_nbgs[k], (vdp2_scrn_sf_cc_mode_t)k);
#endif
		screens.nbg[k] = (plane_banks_screen_t){
			.on = true, .colours = PLANE_BANKS_COLOURS_16, .reduction = 1, .pn_size = PAGE_BYTES,
			.cg_size = CHARS * CHAR_BYTES, .pn_bank = PAGE_BANK(k), .cg_bank = (uint8_t)k
		};
	}
	// Codes 4 and 5, SCENE_CODE's first two; every screen takes code A, SFSEL's value after a reset.
	vdp2_scrn_sf_codes_set(VDP2_SCRN_SF_CODE_A, VDP2_SCRN_SF_CODE_0x04_0x05);
	vdp2_scrn_cc_mode_set(VDP2_SCRN_CC_RATIO_TOP);
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0 | VDP2_SCRN_DISPTP_NBG1 | VDP2_SCRN_DISPTP_NBG2 |
	    VDP2_SCRN_DISPTP_NBG3);
	screens.vcs_bank = PLANE_BANKS_ANY;
	screens.reserved[BACK_BANK] = BACK_RESERVED;
	plane_banks_set(&screens, &plan);

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
