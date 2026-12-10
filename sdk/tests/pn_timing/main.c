/**
 *    Name:         main.c
 *    Description:  #648's probe for the console: which pattern name reads does the VDP2 lose when both banks of a
 *                  pair (A0/B0, A1/B1) hold pattern name reads? #342 measured the same timing (T0 in both banks):
 *                  the A bank's are lost. The first disc (648a, 0.1.0) found that at different timings none is, and
 *                  that its control, two same-timing pairs at T0 and T1, lost the B bank's screen at T1 too. This
 *                  one (648b, 0.2.0) asks which same-timing pairs lose both screens: pn_timing.h has its thirteen
 *                  cases and how a page is read. A case a page, 8 s each, in turn: NBGk draws a checker of its
 *                  colour in column k (NBG0 red, NBG1 green, NBG2 cyan, NBG3 yellow) when its pattern names are
 *                  read; nothing, magenta lines every 8 lines (the character a pattern name of 0 points to), or grey
 *                  (a colour RAM entry no character uses) when they are not.
 *                  The text (the disc, the case, its cycle pattern words, each NBG's reads) and the case marker are
 *                  VDP1 sprites: the VDP1's frame buffer is not VDP2 VRAM, so the cycle patterns under test can't
 *                  take them away. pn_timing.py runs the disc on an emulator and reads every block.
 *    Version:      0.2.0
 *    Created:      10-12-2026
 *    Modified:     10-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>
#include <sprite_vram.h>
#include <draw_list.h>
#include <text.h>
#include "font.h"
#include "pn_timing.h"

#define VERSION "0.2.0"

// The VDP2 VRAM divided in four banks of 128 KB, in the order of the cycle pattern registers and of
// VDP2_VRAM_ADDR's bank: A0, A1, B0, B1 (Figure 3.1, p. 27; RAMCTL VRAMD and VRBMD, p. 45).
#define BANKS 4
#define BANK_SIZE 0x20000
static const char * const _bank_names[BANKS] = { "A0", "A1", "B0", "B1" };

// A cycle pattern word: T0 in its top nibble, T7 in its lowest (CYCxxL then CYCxxU, p. 39); the commands of
// Table 3.5 (p. 40): NBGk's pattern names k, its characters CG_FIRST + k.
#define TIMINGS 8
#define NIBBLE_BITS 4
#define NIBBLE_MASK 0xF
#define CG_FIRST 4
#define NIBBLE(word, t) (((word) >> ((TIMINGS - 1 - (t)) * NIBBLE_BITS)) & NIBBLE_MASK)
#define NONE 0xFF

// RAMCTL as the logo's, 0300H: VRAM-A and VRAM-B divided, colour RAM mode 0 (RGB 5 bits each, 1024 colours,
// 3.4 p. 42), no coefficient table, no bank for the rotation screens. Written by vdp2_vram_control_set and
// vdp2_cram_mode_set; this value is only the text's (pn_timing.py checks the register in the native's dump).
#define RAMCTL_TEXT "0300"
#define CRAM_MODE_RGB555_1024 0

// Each NBG is the logo's format: 256 colours, 1 x 1 cells, 2-word pattern names, a 1 x 1 plane. A page is 64 x
// 64 pattern names of 4 bytes (4.6 Pattern Name Table, p. 64), the character number in the low word (the
// address in 32-byte units) and the palette number above it; a 256-colour cell is 64 bytes, a byte a dot (4.3
// Cell, p. 53). Palette 0: a dot's code is its colour RAM entry.
#define NBGS 4
#define PAGE_CELLS 64
#define PND_BYTES 4
#define PAGE_BYTES (PAGE_CELLS * PAGE_CELLS * PND_BYTES)
#define CELL_DOTS 8
#define CELL_BYTES 64
#define CELL_WORDS (CELL_BYTES / 4)
#define CHAR_UNIT 32
#define BYTE_SPLAT 0x01010101UL
#define CRAM_LOW_CODES 256

// Where things are in every bank: the bank's first 16 KB left for the character at VRAM address 0 (A0); NBGk's
// page at (k + 1) x 16 KB, so two NBGs never share one; the characters after the four pages: the blank cell,
// then NBGk's bright and dark cells. Each NBG's page goes in the bank of its pattern name read and points at the
// characters of the bank of its character reads.
#define PAGE_OFFSET(k) ((uint32_t)PAGE_BYTES * ((k) + 1))
#define CHARS_OFFSET PAGE_OFFSET(NBGS)
#define CHAR_BLANK_OFFSET 0
#define CHAR_BRIGHT_OFFSET(k) (CELL_BYTES + ((k) * 2 * CELL_BYTES))
#define CHAR_DARK_OFFSET(k) (CHAR_BRIGHT_OFFSET(k) + CELL_BYTES)
#define CHAR_NUMBER(bank, offset) ((((uint32_t)(bank) * BANK_SIZE) + CHARS_OFFSET + (offset)) / CHAR_UNIT)
// The character at VRAM address 0: its top row ZERO_CODE, the rest transparent.
#define ZERO_BANK 0
#define ZERO_ROW_WORDS (CELL_DOTS / 4)
// The dot codes: NBGk's two in its own row of 16 entries, the zero character's in the last row.
#define CODE_BRIGHT(k) ((16 * ((k) + 1)) + 1)
#define CODE_DARK(k) ((16 * ((k) + 1)) + 2)
#define ZERO_CODE 0xF1
// A hue's channels: red 4, green 2, blue 1.
#define HUE_R 4
#define HUE_G 2
#define HUE_B 1

// The back screen: one colour, black, in the last word of VRAM-B1 (no page or character reaches it).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
// The NBGs' priority, under the VDP1's text (sprite register 0).
#define NBG_PRIORITY 3
#define SPRITE_PRIORITY 6
// A marker square: white RGB, the MSB set (Table 6.3, VDP1 manual).
#define MARK_COLOUR (RGB1555(1, 31, 31, 31).raw)
#define TEXT_SPACING 1
// The labels under the blocks without it: "CG A0 T2,3" then fits a column (BLOCK_PITCH) with a gap.
#define LABEL_SPACING 0
#define TEXT_LINES 4
#define LABEL_LINES 3
#define TEXT_SIZE 64
#define LABEL_SIZE 24

typedef struct pn_case {
	const char *name;
	uint32_t words[BANKS];
	uint8_t on;
} pn_case_t;

#define CASE(n)                                                                                              \
	{ PN_TIMING_CASE##n##_NAME,                                                                          \
	  { PN_TIMING_CASE##n##_A0, PN_TIMING_CASE##n##_A1, PN_TIMING_CASE##n##_B0, PN_TIMING_CASE##n##_B1 }, \
	  PN_TIMING_CASE##n##_ON }

static const pn_case_t _cases[PN_TIMING_CASES] = {
	CASE(1), CASE(2), CASE(3), CASE(4), CASE(5), CASE(6), CASE(7), CASE(8), CASE(9), CASE(10), CASE(11), CASE(12),
	CASE(13)
};
static const vdp2_scrn_t _nbgs[NBGS] = { VDP2_SCRN_NBG0, VDP2_SCRN_NBG1, VDP2_SCRN_NBG2, VDP2_SCRN_NBG3 };
static const vdp2_scrn_disp_t _disp[NBGS] = {
	VDP2_SCRN_DISPTP_NBG0, VDP2_SCRN_DISPTP_NBG1, VDP2_SCRN_DISPTP_NBG2, VDP2_SCRN_DISPTP_NBG3
};
static const uint8_t _hues[NBGS] = {
	PN_TIMING_HUE_NBG0, PN_TIMING_HUE_NBG1, PN_TIMING_HUE_NBG2, PN_TIMING_HUE_NBG3
};

static const text_font_t _font = TEXT_FONT(font, FONT, font_widths);
static text_vdp1_t _text;
// The same glyphs in VRAM, drawn with LABEL_SPACING.
static text_vdp1_t _label_text;
static char _lines[TEXT_LINES][TEXT_SIZE];
static char _labels[NBGS][LABEL_LINES][LABEL_SIZE];
static uint32_t _shown;

static void _chars_write(void);
static void _case_set(uint32_t c);
static void _frame_draw(void);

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
	// The text: VDP1 sprites over the screens, the glyphs' dots RGB words (SPCLMD 1, as the text test).
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);
	draw_list_init();
	const bool loaded = text_vdp1_load(&_text, &_font, font_palette, TEXT_SPACING);
	assert(loaded);
	(void)loaded;
	_label_text = _text;
	_label_text.spacing = LABEL_SPACING;

	_chars_write();
	_case_set(0);

	// One pass a frame: the case turns every PN_TIMING_PAGE_FRAMES passes.
	for (uint32_t frame = 0; ; frame++) {
		const uint32_t c = (frame / PN_TIMING_PAGE_FRAMES) % PN_TIMING_CASES;

		if (c != _shown) {
			_case_set(c);
		}
		_frame_draw();
	}
}

// A colour RAM word of a hue at a level (5 bits a channel).
static uint16_t
_colour(uint8_t hue, uint8_t level)
{
	const uint8_t r = (hue & HUE_R) ? level : PN_TIMING_LOW;
	const uint8_t g = (hue & HUE_G) ? level : PN_TIMING_LOW;
	const uint8_t b = (hue & HUE_B) ? level : PN_TIMING_LOW;

	return RGB1555(0, r, g, b).raw;
}

static void
_cell_fill(uint32_t bank, uint32_t offset, uint8_t code)
{
	volatile uint32_t * const cell = (volatile uint32_t *)VDP2_VRAM_ADDR(bank, offset);

	for (uint32_t w = 0; w < CELL_WORDS; w++) {
		cell[w] = code * BYTE_SPLAT;
	}
}

// The colours and the characters, the same in every bank, and the character at VRAM address 0. Once: no case
// moves them. Every entry no character uses is grey, so a screen that draws dots from them shows (code 0 is
// transparent, 4.3 p. 53, whatever its entry holds).
static void
_chars_write(void)
{
	vdp2_cram_mode_set(CRAM_MODE_RGB555_1024);
	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(0);
	const uint16_t unused = RGB1555(0, PN_TIMING_UNUSED, PN_TIMING_UNUSED, PN_TIMING_UNUSED).raw;

	for (uint32_t e = 0; e < CRAM_LOW_CODES; e++) {
		cram[e] = unused;
	}
	for (uint32_t k = 0; k < NBGS; k++) {
		cram[CODE_BRIGHT(k)] = _colour(_hues[k], PN_TIMING_BRIGHT);
		cram[CODE_DARK(k)] = _colour(_hues[k], PN_TIMING_DARK);
	}
	cram[ZERO_CODE] = _colour(PN_TIMING_HUE_ZERO, PN_TIMING_BRIGHT);

	for (uint32_t b = 0; b < BANKS; b++) {
		_cell_fill(b, CHARS_OFFSET + CHAR_BLANK_OFFSET, 0);
		for (uint32_t k = 0; k < NBGS; k++) {
			_cell_fill(b, CHARS_OFFSET + CHAR_BRIGHT_OFFSET(k), (uint8_t)CODE_BRIGHT(k));
			_cell_fill(b, CHARS_OFFSET + CHAR_DARK_OFFSET(k), (uint8_t)CODE_DARK(k));
		}
	}
	volatile uint32_t * const zero = (volatile uint32_t *)VDP2_VRAM_ADDR(ZERO_BANK, 0);

	for (uint32_t w = 0; w < CELL_WORDS; w++) {
		zero[w] = (w < ZERO_ROW_WORDS) ? (ZERO_CODE * BYTE_SPLAT) : 0;
	}
}

// The bank of NBGk's first read with this command, and in *timings bit t for each read in that bank; NONE when
// the case has none.
static uint8_t
_reads_find(const pn_case_t *pc, uint8_t command, uint8_t *timings)
{
	uint8_t bank = NONE;

	*timings = 0;
	for (uint8_t b = 0; b < BANKS; b++) {
		for (uint8_t t = 0; t < TIMINGS; t++) {
			if (NIBBLE(pc->words[b], t) != command) {
				continue;
			}
			if (bank == NONE) {
				bank = b;
			}
			if (b == bank) {
				*timings |= (uint8_t)(1 << t);
			}
		}
	}
	return bank;
}

// NBGk's page in pn_bank: every cell the blank character, its block a checker of its two characters, all in
// cg_bank.
static void
_page_write(uint32_t k, uint8_t pn_bank, uint8_t cg_bank)
{
	volatile uint32_t * const pnd = (volatile uint32_t *)VDP2_VRAM_ADDR(pn_bank, PAGE_OFFSET(k));
	const uint32_t x0 = (PN_TIMING_BLOCK_LEFT + (k * PN_TIMING_BLOCK_PITCH)) / CELL_DOTS;
	const uint32_t y0 = PN_TIMING_BLOCK_Y / CELL_DOTS;
	const uint32_t w = PN_TIMING_BLOCK_W / CELL_DOTS;
	const uint32_t h = PN_TIMING_BLOCK_H / CELL_DOTS;

	for (uint32_t y = 0; y < PAGE_CELLS; y++) {
		for (uint32_t x = 0; x < PAGE_CELLS; x++) {
			uint32_t offset = CHAR_BLANK_OFFSET;

			if ((x >= x0) && (x < (x0 + w)) && (y >= y0) && (y < (y0 + h))) {
				offset = ((x + y) & 1) ? CHAR_DARK_OFFSET(k) : CHAR_BRIGHT_OFFSET(k);
			}
			pnd[(y * PAGE_CELLS) + x] = CHAR_NUMBER(cg_bank, offset);
		}
	}
}

// "T0,1" style: the timings set in a bit field.
static void
_timings_text(char *out, size_t size, uint8_t timings)
{
	size_t n = 0;

	out[0] = '\0';
	for (uint8_t t = 0; (t < TIMINGS) && (n < size); t++) {
		if (timings & (1 << t)) {
			n += (size_t)snprintf(out + n, size - n, (n == 0) ? "T%u" : ",%u", (unsigned)t);
		}
	}
}

// A case: the display off while the pages are written, so no frame shows a page half written, the registers, the
// display on, and the text.
static void
_case_set(uint32_t c)
{
	const pn_case_t * const pc = &_cases[c];

	vdp2_tvmd_display_clear();
	vdp2_sync();
	vdp2_sync_wait();

	const vdp2_vram_ctl_t vram_ctl = {
		.coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_VRAM,
		.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH
	};
	vdp2_vram_control_set(&vram_ctl);
	vdp2_cram_mode_set(CRAM_MODE_RGB555_1024);

	uint16_t disp = VDP2_SCRN_DISPTP_NONE;

	for (uint32_t k = 0; k < NBGS; k++) {
		uint8_t pn_timings;
		uint8_t cg_timings;
		const uint8_t pn_bank = _reads_find(pc, (uint8_t)k, &pn_timings);
		const uint8_t cg_bank = _reads_find(pc, (uint8_t)(CG_FIRST + k), &cg_timings);
		// A screen without reads in this case is off: its data go to A0, which nothing reads for it.
		const uint8_t page_bank = (pn_bank == NONE) ? 0 : pn_bank;
		const uint8_t char_bank = (cg_bank == NONE) ? 0 : cg_bank;
		const bool on = (pc->on >> k) & 1;

		_page_write(k, page_bank, char_bank);

		const vdp2_scrn_cell_format_t format = {
			.scroll_screen = _nbgs[k],
			.ccc = VDP2_SCRN_CCC_PALETTE_256,
			.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
			.pnd_size = 2,
			.aux_mode = VDP2_SCRN_AUX_MODE_0,
			.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
			.cpd_base = VDP2_VRAM_ADDR(char_bank, CHARS_OFFSET),
			.palette_base = VDP2_CRAM_ADDR(0)
		};
		const vdp2_vram_t page = VDP2_VRAM_ADDR(page_bank, PAGE_OFFSET(k));
		const vdp2_scrn_normal_map_t map = {
			.plane_a = page,
			.plane_b = page,
			.plane_c = page,
			.plane_d = page
		};
		vdp2_scrn_cell_format_set(&format, &map);
		vdp2_scrn_priority_set(_nbgs[k], NBG_PRIORITY);
		if (on) {
			disp |= _disp[k];
		}

		// The NBG's three lines: its name, its pattern name read, its character reads.
		char t[LABEL_SIZE];

		snprintf(_labels[k][0], LABEL_SIZE, on ? "NBG%lu" : "NBG%lu off", (unsigned long)k);
		_timings_text(t, sizeof(t), pn_timings);
		snprintf(_labels[k][1], LABEL_SIZE, "PN %s %s", (pn_bank == NONE) ? "-" : _bank_names[pn_bank], t);
		_timings_text(t, sizeof(t), cg_timings);
		snprintf(_labels[k][2], LABEL_SIZE, "CG %s %s", (cg_bank == NONE) ? "-" : _bank_names[cg_bank], t);
	}
	vdp2_scrn_display_set((vdp2_scrn_disp_t)disp);

	vdp2_vram_cycp_t cycp;

	for (uint32_t b = 0; b < BANKS; b++) {
		cycp.pt[b].raw = pc->words[b];
	}
	vdp2_vram_cycp_set(&cycp);

	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	snprintf(_lines[0], TEXT_SIZE, "#%s pn_timing %s", PN_TIMING_DISC_ID, VERSION);
	snprintf(_lines[1], TEXT_SIZE, "%lu/%u %s", (unsigned long)(c + 1), (unsigned)PN_TIMING_CASES, pc->name);
	snprintf(_lines[2], TEXT_SIZE, "A0 %08lX  A1 %08lX", (unsigned long)pc->words[0], (unsigned long)pc->words[1]);
	snprintf(_lines[3], TEXT_SIZE, "B0 %08lX  B1 %08lX  RAMCTL %s", (unsigned long)pc->words[2],
	    (unsigned long)pc->words[3], RAMCTL_TEXT);
	_shown = c;
}

// The text and the marker, every frame.
static void
_frame_draw(void)
{
	draw_list_begin(NULL);
	for (uint32_t i = 0; i < TEXT_LINES; i++) {
		text_vdp1_draw(&_text, _lines[i], PN_TIMING_TEXT_X, (int16_t)(PN_TIMING_TEXT_Y + (i * PN_TIMING_LINE_H)), 0);
	}
	for (uint32_t k = 0; k < NBGS; k++) {
		for (uint32_t i = 0; i < LABEL_LINES; i++) {
			text_vdp1_draw(&_label_text, _labels[k][i], (int16_t)(PN_TIMING_LABEL_X + (k * PN_TIMING_BLOCK_PITCH)),
			    (int16_t)(PN_TIMING_LABEL_Y + (i * PN_TIMING_LINE_H)), 0);
		}
	}
	for (uint32_t m = 0; m <= _shown; m++) {
		const int16_t x = (int16_t)(PN_TIMING_MARK_X + (m * PN_TIMING_MARK_PITCH));
		const int16_t y = PN_TIMING_MARK_Y;
		const int16_t right = (int16_t)(x + PN_TIMING_MARK_SIDE - 1);
		const int16_t bottom = (int16_t)(y + PN_TIMING_MARK_SIDE - 1);
		draw_list_shape_t shape = {
			.kind = DRAW_LIST_SHAPE_POLYGON,
			.color = MARK_COLOUR,
			.draw_mode = { .cc_mode = VDP1_CMDT_CC_REPLACE }
		};

		shape.points[0] = (int16_vec2_t){ .x = x, .y = y };
		shape.points[1] = (int16_vec2_t){ .x = right, .y = y };
		shape.points[2] = (int16_vec2_t){ .x = right, .y = bottom };
		shape.points[3] = (int16_vec2_t){ .x = x, .y = bottom };
		draw_list_shape_add(&shape, 0);
	}
	draw_list_submit();
	vdp1_sync();
	vdp1_sync_wait();
}
