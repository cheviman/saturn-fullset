/**
 *    Name:         main.c
 *    Description:  #648's probe for the console: what the VDP2 reads when both banks of a pair (A0/B0, A1/B1)
 *                  hold pattern name reads. #342 and the first discs (648a 0.1.0, 648b 0.2.0) found: at different
 *                  timings every read is made; at the same timing the A bank's screen draws nothing and the B
 *                  bank's draws the page at the OR, or the sum, of the two pages' offsets. This one (648c) asks
 *                  which, and which bank the A0/B0 pair reads: pn_timing.h has its thirteen cases and how a page is
 *                  read. Every case fills slots 1 to 6 of every bank with tag pages, each one block in a grid (its
 *                  bank's row and colour, its slot's column), so the blocks on the screen name the pages read; a
 *                  case a page, 8 s each, in turn.
 *                  The text (the disc, the case, its cycle pattern words, each NBG's page, the grid's labels) and
 *                  the case marker are VDP1 sprites: the VDP1's frame buffer is not VDP2 VRAM, so the cycle
 *                  patterns under test can't take them away. pn_timing.py runs the disc on an emulator and reads
 *                  every block of the grid.
 *    Version:      0.3.1
 *    Created:      10-12-2026
 *    Modified:     10-12-2026
 *                  14-12-2026 (0.3.1: the colour RAM modes by vdp2/cram.h's names, #760)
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

#define VERSION "0.3.0"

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

// Where things are in every bank (pn_timing.h): eight slots of a page each, the tag pages in SLOT_FIRST to
// SLOT_LAST, the characters in SLOT_CHARS: the blank cell, then bank b's bright and dark cells. Slot 0 stays 0
// (A0's holds the character at VRAM address 0). A tag page's cells point at the characters of the bank its
// case's CHARS names for the page's bank.
#define SLOT_OFFSET(s) ((uint32_t)PN_TIMING_SLOT_BYTES * (s))
#define CHARS_OFFSET SLOT_OFFSET(PN_TIMING_SLOT_CHARS)
#define CHAR_BLANK_OFFSET 0
#define CHAR_BRIGHT_OFFSET(b) (CELL_BYTES + ((b) * 2 * CELL_BYTES))
#define CHAR_DARK_OFFSET(b) (CHAR_BRIGHT_OFFSET(b) + CELL_BYTES)
#define CHAR_NUMBER(bank, offset) ((((uint32_t)(bank) * BANK_SIZE) + CHARS_OFFSET + (offset)) / CHAR_UNIT)
// All of VDP2 VRAM, cleared once so the slots no case writes are 0.
#define VRAM_BYTES (BANKS * BANK_SIZE)
// A case's SLOTS and CHARS: a nibble each, NBG0's (or A0's) the top one of four.
#define FIELDS 4
#define FIELD(word, i) (((word) >> ((FIELDS - 1 - (i)) * NIBBLE_BITS)) & NIBBLE_MASK)
// The character at VRAM address 0: its top row ZERO_CODE, the rest transparent.
#define ZERO_BANK 0
#define ZERO_ROW_WORDS (CELL_DOTS / 4)
// The dot codes: bank b's two in its own row of 16 entries, the zero character's in the last row.
#define CODE_BRIGHT(b) ((16 * ((b) + 1)) + 1)
#define CODE_DARK(b) ((16 * ((b) + 1)) + 2)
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
#define TEXT_LINES 5
#define TEXT_SIZE 64
// A column's label: one digit, centred over its block (the font's glyphs are about 8 dots wide).
#define COLUMN_LABEL_HALF 4
#define ROW_LABEL_DROP 0
#define LABEL_SIZE 4

typedef struct pn_case {
	const char *name;
	uint32_t words[BANKS];
	uint8_t on;
	uint16_t slots;
	uint16_t chars;
} pn_case_t;

#define CASE(n)                                                                                              \
	{ PN_TIMING_CASE##n##_NAME,                                                                          \
	  { PN_TIMING_CASE##n##_A0, PN_TIMING_CASE##n##_A1, PN_TIMING_CASE##n##_B0, PN_TIMING_CASE##n##_B1 }, \
	  PN_TIMING_CASE##n##_ON, PN_TIMING_CASE##n##_SLOTS, PN_TIMING_CASE##n##_CHARS }

static const pn_case_t _cases[PN_TIMING_CASES] = {
	CASE(1), CASE(2), CASE(3), CASE(4), CASE(5), CASE(6), CASE(7), CASE(8), CASE(9), CASE(10), CASE(11), CASE(12),
	CASE(13)
};
static const vdp2_scrn_t _nbgs[NBGS] = { VDP2_SCRN_NBG0, VDP2_SCRN_NBG1, VDP2_SCRN_NBG2, VDP2_SCRN_NBG3 };
static const vdp2_scrn_disp_t _disp[NBGS] = {
	VDP2_SCRN_DISPTP_NBG0, VDP2_SCRN_DISPTP_NBG1, VDP2_SCRN_DISPTP_NBG2, VDP2_SCRN_DISPTP_NBG3
};
static const uint8_t _hues[BANKS] = {
	PN_TIMING_HUE_A0, PN_TIMING_HUE_A1, PN_TIMING_HUE_B0, PN_TIMING_HUE_B1
};

static const text_font_t _font = TEXT_FONT(font, FONT, font_widths);
static text_vdp1_t _text;
static char _lines[TEXT_LINES][TEXT_SIZE];
static uint32_t _shown;

static void _vram_clear(void);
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

	_vram_clear();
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

// All of VDP2 VRAM to 0, once, before anything is written: the slots no case writes then hold pattern names of 0
// (the character at VRAM address 0), not what the BIOS left. The back screen's colour, in B1's last word, again.
static void
_vram_clear(void)
{
	volatile uint32_t * const vram = (volatile uint32_t *)VDP2_VRAM_ADDR(0, 0);

	for (uint32_t w = 0; w < (VRAM_BYTES / sizeof(uint32_t)); w++) {
		vram[w] = 0;
	}
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
}

// The colours and the characters, the same in every bank, and the character at VRAM address 0. Once: no case
// moves them. Every entry no character uses is grey, so a screen that draws dots from them shows (code 0 is
// transparent, 4.3 p. 53, whatever its entry holds).
static void
_chars_write(void)
{
	vdp2_cram_mode_set(VDP2_CRAM_MODE_0);
	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(0);
	const uint16_t unused = RGB1555(0, PN_TIMING_UNUSED, PN_TIMING_UNUSED, PN_TIMING_UNUSED).raw;

	for (uint32_t e = 0; e < CRAM_LOW_CODES; e++) {
		cram[e] = unused;
	}
	for (uint32_t b = 0; b < BANKS; b++) {
		cram[CODE_BRIGHT(b)] = _colour(_hues[b], PN_TIMING_BRIGHT);
		cram[CODE_DARK(b)] = _colour(_hues[b], PN_TIMING_DARK);
	}
	cram[ZERO_CODE] = _colour(PN_TIMING_HUE_ZERO, PN_TIMING_BRIGHT);

	for (uint32_t b = 0; b < BANKS; b++) {
		_cell_fill(b, CHARS_OFFSET + CHAR_BLANK_OFFSET, 0);
		for (uint32_t h = 0; h < BANKS; h++) {
			_cell_fill(b, CHARS_OFFSET + CHAR_BRIGHT_OFFSET(h), (uint8_t)CODE_BRIGHT(h));
			_cell_fill(b, CHARS_OFFSET + CHAR_DARK_OFFSET(h), (uint8_t)CODE_DARK(h));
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

// The tag page of slot s of bank b: every cell the blank character, its block, in the grid's column s - SLOT_FIRST
// and row b, a checker of bank b's two characters; all in char_bank.
static void
_tag_write(uint32_t b, uint32_t s, uint8_t char_bank)
{
	volatile uint32_t * const pnd = (volatile uint32_t *)VDP2_VRAM_ADDR(b, SLOT_OFFSET(s));
	const uint32_t x0 = (PN_TIMING_GRID_LEFT + ((s - PN_TIMING_SLOT_FIRST) * PN_TIMING_GRID_PITCH_X)) / CELL_DOTS;
	const uint32_t y0 = (PN_TIMING_GRID_TOP + (b * PN_TIMING_GRID_PITCH_Y)) / CELL_DOTS;
	const uint32_t w = PN_TIMING_BLOCK_W / CELL_DOTS;
	const uint32_t h = PN_TIMING_BLOCK_H / CELL_DOTS;

	for (uint32_t y = 0; y < PAGE_CELLS; y++) {
		for (uint32_t x = 0; x < PAGE_CELLS; x++) {
			uint32_t offset = CHAR_BLANK_OFFSET;

			if ((x >= x0) && (x < (x0 + w)) && (y >= y0) && (y < (y0 + h))) {
				offset = ((x + y) & 1) ? CHAR_DARK_OFFSET(b) : CHAR_BRIGHT_OFFSET(b);
			}
			pnd[(y * PAGE_CELLS) + x] = CHAR_NUMBER(char_bank, offset);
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
	vdp2_cram_mode_set(VDP2_CRAM_MODE_0);

	// Every tag page, its characters in the bank the case's CHARS names for its bank.
	for (uint32_t b = 0; b < BANKS; b++) {
		for (uint32_t s = PN_TIMING_SLOT_FIRST; s <= PN_TIMING_SLOT_LAST; s++) {
			_tag_write(b, s, (uint8_t)FIELD(pc->chars, b));
		}
	}

	uint16_t disp = VDP2_SCRN_DISPTP_NONE;
	size_t n = (size_t)snprintf(_lines[4], TEXT_SIZE, "CH %04X ", (unsigned)pc->chars);

	for (uint32_t k = 0; k < NBGS; k++) {
		uint8_t pn_timings;
		uint8_t cg_timings;
		const uint8_t pn_bank = _reads_find(pc, (uint8_t)k, &pn_timings);
		const uint8_t cg_bank = _reads_find(pc, (uint8_t)(CG_FIRST + k), &cg_timings);
		// A screen without reads in this case is off: its map points at A0, which nothing reads for it.
		const uint8_t page_bank = (pn_bank == NONE) ? 0 : pn_bank;
		const uint8_t char_bank = (cg_bank == NONE) ? 0 : cg_bank;
		const uint32_t slot = FIELD(pc->slots, k);
		const bool on = (pc->on >> k) & 1;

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
		const vdp2_vram_t page = VDP2_VRAM_ADDR(page_bank, SLOT_OFFSET(slot));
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
			// Each NBG on: its page, the bank of its pattern name reads and its slot.
			if (n < TEXT_SIZE) {
				n += (size_t)snprintf(_lines[4] + n, TEXT_SIZE - n, " N%lu %s s%lu", (unsigned long)k,
				    (pn_bank == NONE) ? "-" : _bank_names[pn_bank], (unsigned long)slot);
			}
		}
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
	// The grid's labels: the slots over its columns, the banks left of its rows.
	for (uint32_t s = PN_TIMING_SLOT_FIRST; s <= PN_TIMING_SLOT_LAST; s++) {
		char label[LABEL_SIZE];

		snprintf(label, sizeof(label), "%lu", (unsigned long)s);
		text_vdp1_draw(&_text, label, (int16_t)(PN_TIMING_GRID_LEFT + ((s - PN_TIMING_SLOT_FIRST) * PN_TIMING_GRID_PITCH_X)
		    + (PN_TIMING_BLOCK_W / 2) - COLUMN_LABEL_HALF), PN_TIMING_COLUMN_Y, 0);
	}
	for (uint32_t b = 0; b < BANKS; b++) {
		text_vdp1_draw(&_text, _bank_names[b], PN_TIMING_ROW_X,
		    (int16_t)(PN_TIMING_GRID_TOP + (b * PN_TIMING_GRID_PITCH_Y) + ROW_LABEL_DROP), 0);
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
