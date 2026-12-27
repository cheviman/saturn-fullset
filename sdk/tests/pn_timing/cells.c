/**
 *    Name:         cells.c
 *    Description:  The third pn_timing disc (cheviman/saturn-chevoz#259): in a same-timing pair whose two screens
 *                  differ, is the B screen's fetch address the OR of the two plane addresses with the B screen's own
 *                  cell (the native today), the OR of the two fetch addresses cell by cell, or something else?
 *                  648c measured two screens alike, where both give the same picture.
 *                  NBG0 (A, pattern names in VRAM-A1) and NBG1 (B, in B1) read their pattern names at T1, as 648b's
 *                  page 1. Every cell of a tag page says what it is: two hex digits, its column (0-63), white on an
 *                  even row and yellow on an odd one, over its slot's colour (slots 1-7 of 16 KB; red 1, green 2,
 *                  blue 3, cyan 4, magenta 5, olive 6, grey 7). So a cell on the screen names the pattern name read
 *                  for it. NBG1 has the higher priority: in the control (NBG0 at T3, apart) it shows its own cells
 *                  of slot 2. NBG0 is at slot 1 (slot 4 for its 2 x 1 plane). The cases scroll A or B by whole cells
 *                  and by part of one, mix 1 and 2 word pattern names, and give A a 2 x 1 plane, 6 s each. The text
 *                  is VDP1 sprites, which no cycle pattern touches. pn_timing_cells.py reads the cells of a row on
 *                  an emulator and says which reading they are.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>

#include <janus.h>
#include <sprite_vram.h>
#include <draw_list.h>
#include <text.h>
#include "font.h"

#define VERSION			"pn_timing_cells 0.1.0"
#define PAGE_FRAMES		360
#define PAGE_CELLS		64
#define SLOT_BYTES		16384
#define SLOTS			8
#define CHARS			64
#define CHAR_BYTES		32
#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x1FFFE)
#define SPRITE_PRIORITY		6
#define TEXT_LINES		3
#define TEXT_SIZE		64

// NBG0 A and NBG1 B: pattern names T1 of A1 and B1, characters T2-T3 of A0 and B0 (pn_timing.h's case 2); the
// control moves A's pattern names to T3 (its case 1).
#define WORD_A0			0xFF44FFFFUL
#define WORD_A1			0xF0FFFFFFUL
#define WORD_A1_APART		0xFFF0FFFFUL
#define WORD_B0			0xFF55FFFFUL
#define WORD_B1			0xF1FFFFFFUL

typedef struct {
	const char *name;
	uint16_t a_scroll;
	uint16_t b_scroll;
	uint8_t a_words;
	uint8_t b_words;
	uint8_t a_wide;		// a 2 x 1 plane
	uint8_t apart;
} cells_case_t;

#define CASES			12

static const cells_case_t _cases[CASES] = {
	{ "control: A apart",       0,   0, 2, 2, 0, 1 },
	{ "both at rest",           0,   0, 2, 2, 0, 0 },
	{ "A scrolled 8",           8,   0, 2, 2, 0, 0 },
	{ "A scrolled 16",          16,  0, 2, 2, 0, 0 },
	{ "A scrolled 3",           3,   0, 2, 2, 0, 0 },
	{ "A scrolled 13",          13,  0, 2, 2, 0, 0 },
	{ "B scrolled 8",           0,   8, 2, 2, 0, 0 },
	{ "B scrolled 3",           0,   3, 2, 2, 0, 0 },
	{ "A 1 word, B 2 words",    0,   0, 1, 2, 0, 0 },
	{ "A 2 words, B 1 word",    0,   0, 2, 1, 0, 0 },
	{ "A 1x1 scrolled 352",     352, 0, 2, 2, 0, 0 },
	{ "A 2x1 scrolled 352",     352, 0, 2, 2, 1, 0 },
};

// The slots' colours and the digits' 3 x 5 dots, a row a nibble (bit 2 the left dot).
static const uint8_t _slot_rgb[SLOTS][3] = {
	{0, 0, 0}, {16, 0, 0}, {0, 14, 0}, {0, 0, 18}, {0, 13, 13}, {14, 0, 14}, {13, 13, 0}, {10, 10, 10}
};
static const uint32_t _digits[16] = {
	0x75557, 0x26227, 0x71747, 0x71717, 0x55711, 0x74717, 0x74757, 0x71111,
	0x75757, 0x75717, 0x75755, 0x65656, 0x74447, 0x65556, 0x74747, 0x74744
};

static const text_font_t _font = TEXT_FONT(font, FONT, font_widths);
static text_vdp1_t _text;
static char _lines[TEXT_LINES][TEXT_SIZE];

// Character c of bank: the column's two hex digits (dot code 2) over dot code 1.
static void
_chars_write(uint32_t bank)
{
	volatile uint32_t * const chars = (volatile uint32_t *)VDP2_VRAM_ADDR(bank, 0);

	for (uint32_t c = 0; c < CHARS; c++) {
		for (uint32_t y = 0; y < 8; y++) {
			uint32_t row = 0;

			for (uint32_t x = 0; x < 8; x++) {
				uint32_t code = 1;
				const uint32_t digit = (x < 4) ? (c >> 4) : (c & 15);
				const uint32_t dx = x & 3;

				if ((dx < 3) && (y >= 1) && (y < 6) &&
				    (((_digits[digit] >> ((5 - y) * 4)) >> (2 - dx)) & 1) != 0) {
					code = 2;
				}
				row = (row << 4) | code;
			}
			chars[(c * (CHAR_BYTES / 4)) + y] = row;
		}
	}
}

static void
_colours_write(void)
{
	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(0);

	// Palette slot * 2 + (row & 1): entry 1 the slot's colour, entry 2 white or yellow.
	for (uint32_t p = 2; p < (SLOTS * 2); p++) {
		cram[(p * 16) + 1] = RGB1555(0, _slot_rgb[p / 2][0], _slot_rgb[p / 2][1], _slot_rgb[p / 2][2]).raw;
		cram[(p * 16) + 2] = ((p & 1) == 0) ? RGB1555(0, 31, 31, 31).raw : RGB1555(0, 31, 31, 0).raw;
	}
}

// The tag pages of slots 1-7 of a bank, their characters in cg_bank, in the screen's pattern name size.
static void
_pages_write(uint32_t bank, uint32_t cg_bank, uint32_t words)
{
	for (uint32_t s = 1; s < SLOTS; s++) {
		volatile uint16_t * const w = (volatile uint16_t *)VDP2_VRAM_ADDR(bank, s * SLOT_BYTES);
		volatile uint32_t * const l = (volatile uint32_t *)w;

		// A 1 word page is half the slot: the other half repeats it, so any address of the slot is a cell.
		for (uint32_t i = 0; i < (SLOT_BYTES / (words * 2)); i++) {
			const uint32_t cell = i % (PAGE_CELLS * PAGE_CELLS);
			const uint32_t column = cell % PAGE_CELLS;
			const uint32_t palette = (s * 2) + ((cell / PAGE_CELLS) & 1);

			if (words == 2) {
				const uint32_t number = (cg_bank * 0x20000) / CHAR_BYTES + column;

				l[i] = (palette << 16) | number;
			} else {
				// Palette in bits 15-12, the character's bits 9-0 (the rest is PNCN's).
				w[i] = (uint16_t)((palette << 12) | (column & 0x3FF));
			}
		}
	}
}

static void
_screen_set(vdp2_scrn_t scrn, uint32_t pn_bank, uint32_t cg_bank, uint32_t slot, uint32_t words, bool wide,
    uint16_t scroll, uint8_t priority)
{
	const vdp2_scrn_cell_format_t format = {
		.scroll_screen = scrn,
		.ccc = VDP2_SCRN_CCC_PALETTE_16,
		.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
		.pnd_size = (uint8_t)words,
		.aux_mode = VDP2_SCRN_AUX_MODE_0,
		.plane_size = wide ? VDP2_SCRN_PLANE_SIZE_2X1 : VDP2_SCRN_PLANE_SIZE_1X1,
		.cpd_base = VDP2_VRAM_ADDR(cg_bank, 0),
		.palette_base = VDP2_CRAM_ADDR(0)
	};
	const vdp2_vram_t page = VDP2_VRAM_ADDR(pn_bank, slot * SLOT_BYTES);
	const vdp2_scrn_normal_map_t map = { .plane_a = page, .plane_b = page, .plane_c = page, .plane_d = page };

	vdp2_scrn_cell_format_set(&format, &map);
	vdp2_scrn_priority_set(scrn, priority);
	vdp2_scrn_scroll_x_set(scrn, fix16_int32_from(scroll));
	vdp2_scrn_scroll_y_set(scrn, fix16_int32_from(0));
}

static void
_case_set(uint32_t c)
{
	const cells_case_t * const cc = &_cases[c];

	vdp2_tvmd_display_clear();
	vdp2_sync();
	vdp2_sync_wait();

	const vdp2_vram_ctl_t vram_ctl = {
		.coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_VRAM,
		.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH
	};

	vdp2_vram_control_set(&vram_ctl);
	vdp2_cram_mode_set(VDP2_CRAM_MODE_0);
	_pages_write(1, 0, cc->a_words);
	_pages_write(3, 2, cc->b_words);

	_screen_set(VDP2_SCRN_NBG0, 1, 0, cc->a_wide ? 4 : 1, cc->a_words, cc->a_wide, cc->a_scroll, 2);
	_screen_set(VDP2_SCRN_NBG1, 3, 2, 2, cc->b_words, false, cc->b_scroll, 3);
	vdp2_scrn_display_set((vdp2_scrn_disp_t)(VDP2_SCRN_DISPTP_NBG0 | VDP2_SCRN_DISPTP_NBG1));

	vdp2_vram_cycp_t cycp;

	cycp.pt[0].raw = WORD_A0;
	cycp.pt[1].raw = cc->apart ? WORD_A1_APART : WORD_A1;
	cycp.pt[2].raw = WORD_B0;
	cycp.pt[3].raw = WORD_B1;
	vdp2_vram_cycp_set(&cycp);

	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	(void)snprintf(_lines[0], TEXT_SIZE, "#259 " VERSION);
	(void)snprintf(_lines[1], TEXT_SIZE, "%lu/%d %s", (unsigned long)(c + 1), CASES, cc->name);
	(void)snprintf(_lines[2], TEXT_SIZE, "N0 A1 s%d  N1 B1 s2", cc->a_wide ? 4 : 1);
}

static void
_frame_draw(void)
{
	draw_list_begin(NULL);
	for (uint32_t i = 0; i < TEXT_LINES; i++) {
		text_vdp1_draw(&_text, _lines[i], 8, (int16_t)(i * 16), 0);
	}
	draw_list_submit();
	vdp1_sync();
	vdp1_sync_wait();
}

int
main(void)
{
	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);
	draw_list_init();
	(void)text_vdp1_load(&_text, &_font, font_palette, 1);

	volatile uint32_t * const vram = (volatile uint32_t *)VDP2_VRAM_ADDR(0, 0);

	for (uint32_t i = 0; i < ((4 * 0x20000) / 4); i++) {
		vram[i] = 0;
	}
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	_chars_write(0);
	_chars_write(2);
	vdp2_cram_mode_set(VDP2_CRAM_MODE_0);
	_colours_write();

	for (;;) {
		for (uint32_t c = 0; c < CASES; c++) {
			_case_set(c);
			for (uint32_t frame = 0; frame < PAGE_FRAMES; frame++) {
				_frame_draw();
				if (frame == 8) {
					(void)printf("cells shown %02lu\n", (unsigned long)c);
				}
			}
		}
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
