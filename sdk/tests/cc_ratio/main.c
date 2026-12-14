/**
 *    Name:         main.c
 *    Description:  The colour calculation ratio sweep (#169): which blend the console makes of each ratio register
 *                  value, for the console to judge against the manual's table and the native emulator. A layer
 *                  sweep (NBG0 to NBG2, a ratio each, two pages: 0, 1, 15, then 16, 30, 31) and a sprite sweep
 *                  (sprite ratio registers 0 to 5: 0, 1, 15, 16, 30, 31), each patch the top image over the back
 *                  screen, the second image, in two rows: white over black and black over white. Beside each
 *                  patch, drawn by NBG3 with no colour calculation, a strip of what each reading predicts: the
 *                  manual's on the left, the native's on the right (cc_ratio.h has both and their numbers); the
 *                  patch matches one of them, or neither. NBG3 also draws a row of greys (0, 128, 248, 255) for
 *                  the white balance and, in the top left corner, page + 1 white squares. Colour RAM mode 2, so
 *                  every top image and strip is an exact 8-bit value. CC_RATIO_CONTROL leaves every colour
 *                  calculation off: its patches show the top image whole, and cc_ratio.py checks that.
 *                  CC_RATIO_SWAPPED breaks the pattern name bank rule on purpose (p. 33), to see on the console
 *                  which screens lose their pattern names; it is not a measurement of the ratio.
 *    Version:      0.2.1
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *                  14-12-2026 (0.2.1: the colour RAM modes by vdp2/cram.h's names, #760)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <draw_list.h>
#include <plane_banks.h>
#include "cc_ratio.h"

#ifndef CC_RATIO_CONTROL
#define CC_RATIO_CONTROL 0
#endif
#ifndef CC_RATIO_SWAPPED
#define CC_RATIO_SWAPPED 0
#endif

// The VDP2 VRAM's four banks of 128 KB (A0, A1, B0, B1, Figure 3.1, p. 27), split as Janus leaves them.
#define VDP2_BANK_SIZE 0x20000
#define SCENE_VDP2_ADDR(offset) VDP2_VRAM_ADDR((offset) / VDP2_BANK_SIZE, (offset) % VDP2_BANK_SIZE)

// Each NBG has one page of 64 x 64 two-word pattern names (4.6 Pattern Name Table) and 8 x 8 cells of 16
// colours, 32 bytes each (the tiles sample's layout). Character c has every dot at code c: 0 is transparent
// (DISPTP), 1 to 15 a palette's colours.
#define NBGS 4
#define NBG_STRIPS 3
#define PAGE_CELLS 64
#define PAGE_BYTES (PAGE_CELLS * PAGE_CELLS * 4)
#define CELL_DOTS 8
#define CHAR_BYTES 32
#define CHAR_WORDS (CHAR_BYTES / 4)
#define CHARS 16
#define DOTS_ONE 0x11111111UL
#define CHAR_BLANK 0
// Pattern names are read from two banks at most, one of A0 and B0 and one of A1 and B1 (ST-058-R2 3.3, p. 33,
// Figure 3.3). 0.1.x read them from all four, NBG k's from bank k, and the console lost NBG0's and NBG1's, in
// A0 and A1 (photos 29-11-2026). The stripes it drew, dots 2 and 5 of every cell, are 00200200H, the blank
// pattern name at VRAM address 0, read as dots: character 0 of an NBG0 whose every pattern name is 0.
//? What the console does with pattern names in more banks than that is not in the manual: that the names read
//? as 0 is what the photos fit, and the swapped build asks whether B0 and B1 win or NBG2 and NBG3 do.
#if CC_RATIO_SWAPPED
// The four-bank layout of 0.1.x with VRAM-A and VRAM-B swapped: NBG0 in B0, NBG1 in B1, NBG2 in A0, NBG3 in A1,
// each page at its bank's start and its characters after it.
#define BANK_SWAP 2
#define BANK_PAGES 1
#define NBG_PAGE_BANK(k) ((k) ^ BANK_SWAP)
#define NBG_PAGE_SLOT(k) 0
#define NBG_CHAR_BANK(k) ((k) ^ BANK_SWAP)
#else
// The rule kept: NBG0's and NBG2's pages in A0, NBG1's and NBG3's in A1. NBG k's characters are in bank k,
// after the space of two pages, so every bank is laid out the same.
#define PN_BANKS 2
#define BANK_PAGES 2
#define NBG_PAGE_BANK(k) ((k) % PN_BANKS)
#define NBG_PAGE_SLOT(k) ((k) / PN_BANKS)
#define NBG_CHAR_BANK(k) (k)
#endif
#define NBG_PAGE_VRAM(k) ((NBG_PAGE_BANK(k) * VDP2_BANK_SIZE) + (NBG_PAGE_SLOT(k) * PAGE_BYTES))
#define NBG_CHAR_VRAM(k) ((NBG_CHAR_BANK(k) * VDP2_BANK_SIZE) + (BANK_PAGES * PAGE_BYTES))
// A two-word pattern name: the palette number in the upper word, the character number (the address in
// 32-byte units) in the lower, as the tiles sample writes them.
#define PND_PALETTE_SHIFT 16

// The back screen table: a word a line (Figure 7.4, p. 175), at the end of bank B1, kept from the plan.
#define BACK_VRAM 0x7F000
#define BACK_RESERVED 0x1000
#define BACK_BANK 3
// Two timings of no access (VDP2_VRAM_CYCP_NO_ACCESS, Table 3.5, p. 40), a byte of a cycle pattern register.
#define CYCP_NO_ACCESS_BYTE ((VDP2_VRAM_CYCP_NO_ACCESS << 4) | VDP2_VRAM_CYCP_NO_ACCESS)

// Colour RAM mode 2 (VDP2_CRAM_MODE_2): RGB 8 bits each, 1024 colours (3.4, p. 42), a long word each, R in bits
// 7-0, G 15-8, B 23-16, as RGB555 puts R lowest (the native's colorFromCram, proved on the FMV Sonic). VDP2_CRAM_ADDR
// takes a word index, so entry e is at word 2e.
#define CRAM_LONG(entry) ((volatile uint32_t *)VDP2_CRAM_ADDR((entry) * 2))
#define RGB888_GREY(g) (((uint32_t)(g) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(g))
#define PALETTE_WORDS 16
// The sweep NBGs' palette (32: entries 512 to 527), code 1 row A's top, code 2 row B's. NBG3's items (strips,
// greys, marker squares) one colour each, ITEMS_A_PALETTE a palette from palette 33 on (codes 1 to 15). The
// sprites' dots are colour RAM entries from 0 (sprite colour RAM offset 0, p. 217), below all of them.
#define NBG_PALETTE 32
#define ITEM_PALETTE_FIRST 33
#define ITEMS_A_PALETTE 15
// NBG3's items in order: the layer strips (this page's), the sprite strips, the greys, the marker squares.
#define ITEM_LAYER_STRIPS 0
#define ITEM_SPRITE_STRIPS (ITEM_LAYER_STRIPS + (CC_RATIO_LAYERS * CC_RATIO_ROWS * 2))
#define ITEM_WB (ITEM_SPRITE_STRIPS + (CC_RATIO_SPRITES * CC_RATIO_ROWS * 2))
#define ITEM_MARK (ITEM_WB + CC_RATIO_WB_COUNT)
#define ITEMS (ITEM_MARK + CC_RATIO_PAGES)
#define READING_MANUAL 0
#define READING_NATIVE 1
#define GREY_BLACK 0
#define GREY_WHITE 255

// Sprite type 0: PR1-PR0 in bits 15-14, CC2-CC0 in bits 13-11, the dot colour in bits 10-0 (Figure 9.1,
// p. 201). Priority register 0 holds the sweep's priority; the colour calculation takes it (priority <=
// condition number, p. 205). The sweep's two tops are colour RAM entries 1 and 2.
#define SPRITE_TYPE 0
#define SPRITE_PR_SHIFT 14
#define SPRITE_CC_SHIFT 11
#define SPRITE_PR_SWEEP 0
#define SPRITE_PRIORITY_SWEEP 6
#define SPRITE_WORD(pr, cc, dot) ((uint16_t)(((pr) << SPRITE_PR_SHIFT) | ((cc) << SPRITE_CC_SHIFT) | (dot)))
#define DOT_SWEEP_A 1
#define DOT_SWEEP_B 2
// The sweep NBGs' codes for the two tops in their palette.
#define TOP_CODE_A 1
#define TOP_CODE_B 2
// The NBGs under the sprites (they never overlap them).
#define NBG_PRIORITY 3

// The native's reading (Vdp2::_alphaOfRatio and colorCalc): a 6-bit alpha, 3FH opaque, and its 8-bit form;
// each term truncated in 255ths.
#define NATIVE_ALPHA6_OPAQUE 0x3F
#define NATIVE_ALPHA8_SHIFT 2
#define NATIVE_ALPHA8_LOW 3
#define CHANNEL_MAX 255

static const uint8_t _layer_ratios[CC_RATIO_PAGES][CC_RATIO_LAYERS] = {
	{ CC_RATIO_PAGE0_NBG0, CC_RATIO_PAGE0_NBG1, CC_RATIO_PAGE0_NBG2 },
	{ CC_RATIO_PAGE1_NBG0, CC_RATIO_PAGE1_NBG1, CC_RATIO_PAGE1_NBG2 }
};
static const uint8_t _sprite_ratios[CC_RATIO_SPRITES] = {
	CC_RATIO_SPRITE0, CC_RATIO_SPRITE1, CC_RATIO_SPRITE2, CC_RATIO_SPRITE3, CC_RATIO_SPRITE4, CC_RATIO_SPRITE5
};
static const vdp2_scrn_t _nbgs[NBGS] = { VDP2_SCRN_NBG0, VDP2_SCRN_NBG1, VDP2_SCRN_NBG2, VDP2_SCRN_NBG3 };
static const uint8_t _tops[CC_RATIO_ROWS] = { CC_RATIO_TOP_A, CC_RATIO_TOP_B };
static const uint8_t _backs5[CC_RATIO_ROWS] = { CC_RATIO_BACK5_A, CC_RATIO_BACK5_B };
static const uint8_t _top_codes[CC_RATIO_ROWS] = { TOP_CODE_A, TOP_CODE_B };
static const int16_t _layer_rows_y[CC_RATIO_ROWS] = { CC_RATIO_LAYER_A_Y, CC_RATIO_LAYER_B_Y };
static const int16_t _sprite_rows_y[CC_RATIO_ROWS] = { CC_RATIO_SPRITE_A_Y, CC_RATIO_SPRITE_B_Y };
static const uint8_t _wb[CC_RATIO_WB_COUNT] = { CC_RATIO_WB0, CC_RATIO_WB1, CC_RATIO_WB2, CC_RATIO_WB3 };
static const uint16_t _sweep_dots[CC_RATIO_ROWS] = { DOT_SWEEP_A, DOT_SWEEP_B };

static rgb1555_t _back_lines[CC_RATIO_HEIGHT];

static void _vdp2_set(void);
static void _page_set(uint32_t page);
static void _frame_draw(void);

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}

// The MANUAL reading of p. 244's table, to the nearest level: top : second = (31 - n) : (n + 1).
static uint8_t
_manual(uint8_t top, uint8_t second, uint8_t ratio)
{
	const uint32_t sum = ((uint32_t)top * (CC_RATIO_MAX - ratio)) + ((uint32_t)second * (ratio + 1U));

	return (uint8_t)((sum + (CC_RATIO_STEPS / 2)) / CC_RATIO_STEPS);
}

// The NATIVE reading, as the emulator computes it.
static uint8_t
_native(uint8_t top, uint8_t second, uint8_t ratio)
{
	const uint32_t alpha6 = ((uint32_t)(CC_RATIO_MAX - ratio) << 1) + 1;

	if (alpha6 >= NATIVE_ALPHA6_OPAQUE) {
		return top;
	}
	const uint32_t a = (alpha6 << NATIVE_ALPHA8_SHIFT) + NATIVE_ALPHA8_LOW;

	return (uint8_t)(((top * a) / CHANNEL_MAX) + ((second * (CHANNEL_MAX - a)) / CHANNEL_MAX));
}

// A row's second image: the back screen's 5 bits widened by three 0 bits (p. 42).
static uint8_t
_second(uint32_t row)
{
	return (uint8_t)(_backs5[row] << CC_RATIO_BACK_WIDEN_SHIFT);
}

static uint32_t
_strip_item(uint32_t first, uint32_t col, uint32_t row, uint32_t reading)
{
	return first + (((col * CC_RATIO_ROWS) + row) * 2) + reading;
}

// NBG3's item i: its colour RAM entry, and its pattern name in NBG3's page.
static uint32_t
_item_entry(uint32_t item)
{
	return ((ITEM_PALETTE_FIRST + (item / ITEMS_A_PALETTE)) * PALETTE_WORDS) + 1 + (item % ITEMS_A_PALETTE);
}

static uint32_t
_item_pnd(uint32_t item)
{
	return ((uint32_t)(ITEM_PALETTE_FIRST + (item / ITEMS_A_PALETTE)) << PND_PALETTE_SHIFT) |
	    ((NBG_CHAR_VRAM(NBG_STRIPS) / CHAR_BYTES) + 1 + (item % ITEMS_A_PALETTE));
}

static void
_item_colour_set(uint32_t item, uint8_t grey)
{
	*CRAM_LONG(_item_entry(item)) = RGB888_GREY(grey);
}

// Fills a box of NBG3's page, in cells, with an item.
static void
_item_box(uint32_t item, int16_t x, int16_t y, int16_t w, int16_t h)
{
	volatile uint32_t * const pnd = (volatile uint32_t *)SCENE_VDP2_ADDR(NBG_PAGE_VRAM(NBG_STRIPS));

	for (int16_t cy = (int16_t)(y / CELL_DOTS); cy < ((y + h) / CELL_DOTS); cy++) {
		for (int16_t cx = (int16_t)(x / CELL_DOTS); cx < ((x + w) / CELL_DOTS); cx++) {
			pnd[(cy * PAGE_CELLS) + cx] = _item_pnd(item);
		}
	}
}

void
main(void)
{
	_vdp2_set();
	_page_set(0);
	draw_list_init();

	vdp2_sync();
	vdp2_sync_wait();

	// One pass a frame: the page turns every CC_RATIO_PAGE_FRAMES passes.
	uint32_t shown = 0;

	for (uint32_t frame = 0; ; frame++) {
		const uint32_t page = (frame / CC_RATIO_PAGE_FRAMES) % CC_RATIO_PAGES;

		if (page != shown) {
			_page_set(page);
			vdp2_sync();
			vdp2_sync_wait();
			shown = page;
		}
		_frame_draw();
	}
}

static void
_vdp2_set(void)
{
	// Banks A and B each split in two (RAMCTL VRAMD and VRBMD, p. 45), what plane_banks plans for.
	const vdp2_vram_ctl_t vram_ctl = {
		.coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_VRAM,
		.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH
	};
	vdp2_vram_control_set(&vram_ctl);

	// The colours that don't change with the page: the tops, the sprite strips, the greys.
	vdp2_cram_mode_set(VDP2_CRAM_MODE_2);
	for (uint32_t row = 0; row < CC_RATIO_ROWS; row++) {
		const uint8_t top = _tops[row];
		const uint8_t second = _second(row);

		*CRAM_LONG((NBG_PALETTE * PALETTE_WORDS) + _top_codes[row]) = RGB888_GREY(top);
		*CRAM_LONG(_sweep_dots[row]) = RGB888_GREY(top);
		for (uint32_t col = 0; col < CC_RATIO_SPRITES; col++) {
			const uint8_t n = _sprite_ratios[col];

			_item_colour_set(_strip_item(ITEM_SPRITE_STRIPS, col, row, READING_MANUAL), _manual(top, second, n));
			_item_colour_set(_strip_item(ITEM_SPRITE_STRIPS, col, row, READING_NATIVE), _native(top, second, n));
		}
	}
	for (uint32_t i = 0; i < CC_RATIO_WB_COUNT; i++) {
		_item_colour_set(ITEM_WB + i, _wb[i]);
	}

	// The back screen a colour a line: rows B white, every other line black.
	for (uint32_t y = 0; y < CC_RATIO_HEIGHT; y++) {
		const bool in_b = ((y >= CC_RATIO_LAYER_B_Y) && (y < (CC_RATIO_LAYER_B_Y + CC_RATIO_ROW_H))) ||
		    ((y >= CC_RATIO_SPRITE_B_Y) && (y < (CC_RATIO_SPRITE_B_Y + CC_RATIO_ROW_H)));
		const uint8_t back5 = in_b ? CC_RATIO_BACK5_B : CC_RATIO_BACK5_A;

		_back_lines[y] = RGB1555(1, back5, back5, back5);
	}
	vdp2_scrn_back_buffer_set(SCENE_VDP2_ADDR(BACK_VRAM), _back_lines, CC_RATIO_HEIGHT);
	vdp2_scrn_back_sync();

	plane_banks_screens_t screens;
	memset(&screens, 0, sizeof(screens));

	for (uint32_t k = 0; k < NBGS; k++) {
		// The characters: character c every dot c.
		volatile uint32_t * const chars = (volatile uint32_t *)SCENE_VDP2_ADDR(NBG_CHAR_VRAM(k));

		for (uint32_t c = 0; c < CHARS; c++) {
			for (uint32_t w = 0; w < CHAR_WORDS; w++) {
				chars[(c * CHAR_WORDS) + w] = c * DOTS_ONE;
			}
		}

		// The page: blank everywhere, then a sweep NBG's patch of column k in rows A and B.
		volatile uint32_t * const pnd = (volatile uint32_t *)SCENE_VDP2_ADDR(NBG_PAGE_VRAM(k));
		const uint32_t first = NBG_CHAR_VRAM(k) / CHAR_BYTES;
		const uint32_t palette = (uint32_t)NBG_PALETTE << PND_PALETTE_SHIFT;

		for (uint32_t i = 0; i < (PAGE_CELLS * PAGE_CELLS); i++) {
			pnd[i] = palette | (first + CHAR_BLANK);
		}
		if (k < CC_RATIO_LAYERS) {
			const uint32_t x0 = (CC_RATIO_LAYER_LEFT + (k * CC_RATIO_LAYER_PITCH) + CC_RATIO_STRIP_W) / CELL_DOTS;

			for (uint32_t row = 0; row < CC_RATIO_ROWS; row++) {
				const uint32_t y0 = (uint32_t)_layer_rows_y[row] / CELL_DOTS;

				for (uint32_t y = 0; y < (CC_RATIO_ROW_H / CELL_DOTS); y++) {
					for (uint32_t x = 0; x < (CC_RATIO_PATCH_W / CELL_DOTS); x++) {
						pnd[((y0 + y) * PAGE_CELLS) + x0 + x] = palette | (first + _top_codes[row]);
					}
				}
			}
		}

		const vdp2_scrn_cell_format_t format = {
			.scroll_screen = _nbgs[k],
			.ccc = VDP2_SCRN_CCC_PALETTE_16,
			.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
			.pnd_size = 2,
			.aux_mode = VDP2_SCRN_AUX_MODE_0,
			.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
			.cpd_base = SCENE_VDP2_ADDR(NBG_CHAR_VRAM(k)),
			.palette_base = VDP2_CRAM_ADDR(NBG_PALETTE * PALETTE_WORDS * 2)
		};
		const vdp2_scrn_normal_map_t map = {
			.plane_a = SCENE_VDP2_ADDR(NBG_PAGE_VRAM(k)),
			.plane_b = SCENE_VDP2_ADDR(NBG_PAGE_VRAM(k)),
			.plane_c = SCENE_VDP2_ADDR(NBG_PAGE_VRAM(k)),
			.plane_d = SCENE_VDP2_ADDR(NBG_PAGE_VRAM(k))
		};
		vdp2_scrn_cell_format_set(&format, &map);
		vdp2_scrn_priority_set(_nbgs[k], NBG_PRIORITY);

		screens.nbg[k] = (plane_banks_screen_t){
			.on = true,
			.colours = PLANE_BANKS_COLOURS_16,
			.reduction = 1,
			.pn_size = PAGE_BYTES,
			.cg_size = CHARS * CHAR_BYTES,
			.pn_bank = (uint8_t)NBG_PAGE_BANK(k),
			.cg_bank = (uint8_t)NBG_CHAR_BANK(k)
		};
	}

	// NBG3's items: every strip beside its patch, the greys, the marker squares.
	for (uint32_t row = 0; row < CC_RATIO_ROWS; row++) {
		for (uint32_t col = 0; col < CC_RATIO_LAYERS; col++) {
			const int16_t x = (int16_t)(CC_RATIO_LAYER_LEFT + (col * CC_RATIO_LAYER_PITCH));

			_item_box(_strip_item(ITEM_LAYER_STRIPS, col, row, READING_MANUAL), x, _layer_rows_y[row],
			    CC_RATIO_STRIP_W, CC_RATIO_ROW_H);
			_item_box(_strip_item(ITEM_LAYER_STRIPS, col, row, READING_NATIVE),
			    (int16_t)(x + CC_RATIO_STRIP_W + CC_RATIO_PATCH_W), _layer_rows_y[row], CC_RATIO_STRIP_W,
			    CC_RATIO_ROW_H);
		}
		for (uint32_t col = 0; col < CC_RATIO_SPRITES; col++) {
			const int16_t x = (int16_t)(CC_RATIO_SPRITE_LEFT + (col * CC_RATIO_SPRITE_PITCH));

			_item_box(_strip_item(ITEM_SPRITE_STRIPS, col, row, READING_MANUAL), x, _sprite_rows_y[row],
			    CC_RATIO_STRIP_W, CC_RATIO_ROW_H);
			_item_box(_strip_item(ITEM_SPRITE_STRIPS, col, row, READING_NATIVE),
			    (int16_t)(x + CC_RATIO_STRIP_W + CC_RATIO_PATCH_W), _sprite_rows_y[row], CC_RATIO_STRIP_W,
			    CC_RATIO_ROW_H);
		}
	}
	for (uint32_t i = 0; i < CC_RATIO_WB_COUNT; i++) {
		_item_box(ITEM_WB + i, (int16_t)(CC_RATIO_WB_LEFT + (i * CC_RATIO_WB_PITCH)), CC_RATIO_WB_Y,
		    CC_RATIO_COLUMN_W, CC_RATIO_WB_H);
	}
	for (uint32_t m = 0; m < CC_RATIO_PAGES; m++) {
		_item_box(ITEM_MARK + m, (int16_t)(CC_RATIO_MARK_X + (m * CC_RATIO_MARK_PITCH)), CC_RATIO_MARK_Y,
		    CC_RATIO_MARK_SIDE, CC_RATIO_MARK_SIDE);
	}

	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0 | VDP2_SCRN_DISPTP_NBG1 | VDP2_SCRN_DISPTP_NBG2 |
	    VDP2_SCRN_DISPTP_NBG3);
#if CC_RATIO_SWAPPED
	// By hand: no valid plan reads pattern names from four banks. NBG k's bank reads its pattern names in T0
	// and its characters in T1, as 0.1.x's plan did, and nothing else.
	vdp2_vram_cycp_t cycp;

	memset(&cycp, CYCP_NO_ACCESS_BYTE, sizeof(cycp));
	for (uint32_t k = 0; k < NBGS; k++) {
		cycp.pt[NBG_PAGE_BANK(k)].t0 = VDP2_VRAM_CYCP_PNDR(k);
		cycp.pt[NBG_PAGE_BANK(k)].t1 = VDP2_VRAM_CYCP_CHPNDR(k);
	}
	vdp2_vram_cycp_set(&cycp);
#else
	screens.vcs_bank = PLANE_BANKS_ANY;
	screens.reserved[BACK_BANK] = BACK_RESERVED;
	plane_banks_plan_t plan;
	plane_banks_set(&screens, &plan);
#endif

	// The sprite layer: palette dots only (SPCLMD 0), type 0, a 16-bit frame buffer.
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.bpp = VDP1_ENV_BPP_16;
	env.color_mode = VDP1_ENV_COLOR_MODE_PALETTE;
	env.sprite_type = SPRITE_TYPE;
	env.erase_points[0] = (int16_vec2_t){ .x = 0, .y = 0 };
	env.erase_points[1] = (int16_vec2_t){ .x = CC_RATIO_WIDTH - 1, .y = CC_RATIO_HEIGHT - 1 };
	vdp1_env_set(&env);

	vdp2_sprite_priority_set(SPRITE_PR_SWEEP, SPRITE_PRIORITY_SWEEP);
	for (uint32_t i = 0; i < CC_RATIO_SPRITES; i++) {
		vdp2_sprite_cc_ratio_set(i, _sprite_ratios[i]);
	}
	vdp2_sprite_cc_condition_set(VDP2_SPRITE_CC_PRIORITY_LE, SPRITE_PRIORITY_SWEEP);

	// The colour calculation: the top image's ratio (CCRTMD 0), by ratio (CCMD 0), on the sweep NBGs and the
	// sprite; NBG3's enable stays 0.
	vdp2_scrn_cc_mode_set(VDP2_SCRN_CC_RATIO_TOP);
#if !CC_RATIO_CONTROL
	for (uint32_t k = 0; k < CC_RATIO_LAYERS; k++) {
		vdp2_scrn_cc_set(_nbgs[k]);
	}
	vdp2_scrn_cc_set(VDP2_SCRN_SPRITE);
#endif
}

// A page: the sweep NBGs' ratios, their strips' colours and the marker's.
static void
_page_set(uint32_t page)
{
	for (uint32_t k = 0; k < CC_RATIO_LAYERS; k++) {
		vdp2_scrn_cc_ratio_set(_nbgs[k], _layer_ratios[page][k]);
	}
	for (uint32_t row = 0; row < CC_RATIO_ROWS; row++) {
		const uint8_t top = _tops[row];
		const uint8_t second = _second(row);

		for (uint32_t col = 0; col < CC_RATIO_LAYERS; col++) {
			const uint8_t n = _layer_ratios[page][col];

			_item_colour_set(_strip_item(ITEM_LAYER_STRIPS, col, row, READING_MANUAL), _manual(top, second, n));
			_item_colour_set(_strip_item(ITEM_LAYER_STRIPS, col, row, READING_NATIVE), _native(top, second, n));
		}
	}
	for (uint32_t m = 0; m < CC_RATIO_PAGES; m++) {
		_item_colour_set(ITEM_MARK + m, (m <= page) ? GREY_WHITE : GREY_BLACK);
	}
}

// The sprite sweep: column k's patch takes ratio register k.
static void
_frame_draw(void)
{
	draw_list_begin(NULL);
	for (uint32_t col = 0; col < CC_RATIO_SPRITES; col++) {
		const int16_t x = (int16_t)(CC_RATIO_SPRITE_LEFT + (col * CC_RATIO_SPRITE_PITCH) + CC_RATIO_STRIP_W);

		for (uint32_t row = 0; row < CC_RATIO_ROWS; row++) {
			const int16_t y = _sprite_rows_y[row];
			const int16_t right = (int16_t)(x + CC_RATIO_PATCH_W - 1);
			const int16_t bottom = (int16_t)(y + CC_RATIO_ROW_H - 1);
			// A polygon's CMDCOLR is the dot it draws (Table 6.3, VDP1 manual): the sprite type's word as is.
			draw_list_shape_t shape = {
				.kind = DRAW_LIST_SHAPE_POLYGON,
				.color = SPRITE_WORD(SPRITE_PR_SWEEP, col, _sweep_dots[row]),
				.draw_mode = { .cc_mode = VDP1_CMDT_CC_REPLACE }
			};

			shape.points[0] = (int16_vec2_t){ .x = x, .y = y };
			shape.points[1] = (int16_vec2_t){ .x = right, .y = y };
			shape.points[2] = (int16_vec2_t){ .x = right, .y = bottom };
			shape.points[3] = (int16_vec2_t){ .x = x, .y = bottom };
			draw_list_shape_add(&shape, (uint16_t)((col * CC_RATIO_ROWS) + row + 1));
		}
	}
	draw_list_submit();
	vdp1_sync();
	vdp1_sync_wait();
}
