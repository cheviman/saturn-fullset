/**
 *    Name:         notice.c
 *    Description:  The screens every game needs (#1095): a text on NBG0, a background on NBG1 and the back screen, all in the
 *                  end of VRAM-B1, with the VDP2's registers written past Janus's shadow.
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     29-12-2026 (0.2.0: notice_halt, a stop from anywhere, over the background or the program's picture, #1204)
 *    Author:       Sebastian Toyos
 */

// It is run once, if ever, and a game links it whole: the smallest code.
#pragma GCC optimize ("Os")

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <cpu/intc.h>
#include <dbgio/dbgio-internal.h>
#include <dram-cart.h>
#include <input.h>
#include <internal.h>
#include <smpc/peripheral.h>
#include <vdp.h>
#include <vdp-internal.h>

#include "notice.h"

// The VDP2's registers themselves (ST-058-R2 1.3, p. 4: 25F80000H), beside their shadow vdp2_regs_shadow.
#define _REGS			((volatile vdp2_ioregs_t *)VDP2(0x0000))

// VRAM-B1, the last bank, from its end down: a gap, the letters, the back screen's lines, the text's page, the
// background's page and its tiles. A page of 64x64 two-word names is 4000H bytes and starts at a multiple of that; one of
// 32x32, for characters of 2x2 cells, 1000H (ST-058-R2 4.7, Table 4.8).
#define _BANK			3
#define _BANK_SIZE		0x20000
#define _PAGE_SIDE		64
#define _PAGE_BYTES		0x4000
#define _PAGE_BYTES_2X2		0x1000
#define _TEXT_PAGE		0x1C000
// The page's first 32 rows, all that a display of 256 lines shows; the rest of it is never read.
#define _TEXT_ROWS		32
#define _BACK_LINES		(_TEXT_PAGE + (_TEXT_ROWS * _PAGE_SIDE * sizeof(uint32_t)))
// Double-density interlace has twice the display's lines.
#define _BACK_LINE_COUNT	512
#define _LETTERS		(_BACK_LINES + (_BACK_LINE_COUNT * sizeof(uint16_t)))
#define _CELL_BYTES		32
#define _END			(_LETTERS + (NOTICE_CELLS_MAX * _CELL_BYTES))
#define _VRAM(offset)		VDP2_VRAM_ADDR(_BANK, (offset))

// A two-word pattern name's palette number (ST-058-R2 4.6), and the palettes: the text's, its title's, the background's.
#define _NAME_PALETTE(palette)	((uint32_t)(palette) << 16)
#define _COLOURS		16
#define _PALETTE_TEXT		0
#define _PALETTE_TITLE		1
#define _PALETTE_BACKGROUND	2

// The registers' fields, ST-058-R2: TVMD's DISP and LSMD, both 1 for double density, and HRESO's bit of 640 and 704 dots
// (2.1); RAMCTL's banks A and B in two and the colour RAM's mode (3.1, p. 45).
#define _TVMD_DISP		0x8000
#define _TVMD_LSMD		0x00C0
#define _TVMD_HRESO_HIGH	0x0002
#define _RAMCTL_BANKS		0x0300
#define _RAMCTL_CRMD		0x3000
#define _RAMCTL_CRMD_1			0x1000
#define _RAMCTL_CRMD_RGB888	0x2000
// VRAM-B1's reads (3.2, Tables 3.3 to 3.5, pp. 33-40): NBG0's names at T0, NBG1's at T1, NBG0's characters at T2 and NBG1's
// at T3, which the high-resolution modes, with four timings a cycle, take as well. No access anywhere else.
#define _CYCLE_B1		0x0145
#define _CYCLE_NONE		0xFFFF
// BGON's N0ON and N1ON (4.1), CHCTLA's N1CHSZ (4.5), CCCTL's N1CCEN (12.1, p. 240), BKTAU's BKCLMD, a colour a line (7.2,
// p. 176). The text over the background; the sprites at priority 0, not shown (9.2).
#define _BGON			0x0003
#define _CHCTLA_N1CHSZ		0x0100
#define _CCCTL_N1CCEN		0x0002
#define _BKTAU_LINES		0x8000
#define _PRINA			0x0107
// The coordinate increments (5.2, p. 127): 1, and a half, which shows each dot twice.
#define _HALF_DOT		0x8000

// Over the program's picture (notice_halt): the text on NBG3 instead, in VRAM-B1 too, so the program's other screens stay.
// A page of 64x64 names, all of it blank but the text, as a display of 448 or 480 lines shows more than 32 rows of it; the
// letters after it.
#define _OVER_PAGE		0x18000
#define _OVER_PAGE_ROWS		64
#define _OVER_LETTERS		(_OVER_PAGE + _PAGE_BYTES)
// In the high-resolution modes, the text in the width of 320 dots, centred: 40 columns (NBG2 and NBG3 have no zoom).
#define _OVER_COLUMNS_HIGH	40
// VRAM-B1's reads for it: NBG3's names at T0 and characters at T2 (Tables 3.3 to 3.5, pp. 33-40).
#define _CYCLE_OVER		0x3F7F
// A cycle pattern's codes (Table 3.2, p. 33): 0-3 NBG0-3's names, 4-7 their characters, 12 and 13 NBG0's and NBG1's
// vertical cell scroll, 14 the CPU, 15 none.
#define _CODE_VCSC_N0		0xC
#define _CODE_VCSC_N1		0xD
#define _CODE_CPU		0xE
#define _CODE_NONE		0xF
// RAMCTL's VRBMD, B in two, and RDBS for B0 and B1: the bank is RBG0's (3.3, p. 45). BGON's screens (4.1, p. 66).
#define _RAMCTL_VRBMD		0x0200
#define _RAMCTL_RDBS_B0		0x0030
#define _RAMCTL_RDBS_B1		0x00C0
#define _BGON_N0		0x0001
#define _BGON_N1		0x0002
#define _BGON_N3		0x0008
#define _BGON_R0		0x0010
#define _BGON_R1		0x0020
#define _BGON_N3TPON		0x0800
// CHCTLA's N0CHCN of 16,770,000 colours and N1CHCN of 2,048 or 32,768, and ZMCTL's N1ZMQT, a quarter: NBG3 isn't shown
// beside the last two, nor NBG1 beside the first (4.2, p. 68, and 5.2, Table 5.3).
#define _CHCTLA_N0CHCN		0x0070
#define _CHCTLA_N0CHCN_16M	0x0040
#define _CHCTLA_N1CHCN_HIGH	0x2000
#define _ZMCTL_N1ZMQT		0x0200
// The layers' colour offset A over the picture, of 255 (13, p. 263), and CLOFEN for every screen but NBG3, the text's.
#define _OVER_DARK		(-168)
#define _CLOFEN_OVER		0x0077
// The priorities the picture's screens keep, at most, and the text's (11.1).
#define _OVER_PRIORITY		6
#define _OVER_PRIORITY_TEXT	7


static const char * const _texts[NOTICE_COUNT] = {
	[NOTICE_CARTRIDGE_1MB]    = "A RAM cartridge is needed, 1 MB or 4 MB\n\n\nTurn the console off\n\nPut the cartridge in its slot\n\nand turn it on again",
	[NOTICE_CARTRIDGE_4MB]    = "The 4 MB RAM cartridge is needed\n\n\nTurn the console off\n\nPut the cartridge in its slot\n\nand turn it on again",
	[NOTICE_DISC]             = "The disc can't be read\n\n\nClean it and try again",
	[NOTICE_SAVE_FULL]        = "The game can't be saved\n\n\nThe backup memory is full\n\nErase a file in the memory manager",
	[NOTICE_SAVE_UNFORMATTED] = "The game can't be saved\n\n\nThe backup memory isn't formatted",
	[NOTICE_SAVE_ERROR]       = "The game can't be saved\n\n\nThe backup memory gave an error",
	[NOTICE_ERROR]            = "The game stopped because of an error\n\n\nTurn the console off and on again",
	[NOTICE_PRESS_A]          = "Press A to continue"
};

// What notice_text_set put in their place.
static const char *_game_texts[NOTICE_COUNT];

// ============================================================================
//   JANUS'S OWN LOOK
// ============================================================================

// The letters are dbgio's, 1 bit a dot, by their code (code page 437's): ASCII's, and the Latin ones there are. A capital
// with an accent that font lacks is the capital alone.
static const uint32_t _own_chars[] = {
	0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F,
	0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F,
	0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F,
	0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F,
	0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F,
	0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x7B, 0x7C, 0x7D, 0x7E,
	0x00A1, 0x00A2, 0x00A3, 0x00A5, 0x00AA, 0x00AB, 0x00AC, 0x00B0, 0x00B1, 0x00B2, 0x00B5, 0x00B7,
	0x00BA, 0x00BB, 0x00BC, 0x00BD, 0x00BF, 0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6,
	0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF, 0x00D1, 0x00D2, 0x00D3,
	0x00D4, 0x00D5, 0x00D6, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x00DF, 0x00E0, 0x00E1, 0x00E2,
	0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE,
	0x00EF, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x00F7, 0x00F9, 0x00FA, 0x00FB, 0x00FC,
	0x00FD, 0x00FF,
};
static const uint16_t _own_codes[] = {
	0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F,
	0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F,
	0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F,
	0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F,
	0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F,
	0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x7B, 0x7C, 0x7D, 0x7E,
	0xAD, 0x9B, 0x9C, 0x9D, 0xA6, 0xAE, 0xAA, 0xF8, 0xF1, 0xFD, 0xE6, 0xFA, 0xA7, 0xAF, 0xAC, 0xAB,
	0xA8, 0x41, 0x41, 0x41, 0x41, 0x8E, 0x8F, 0x92, 0x80, 0x45, 0x90, 0x45, 0x45, 0x49, 0x49, 0x49,
	0x49, 0xA5, 0x4F, 0x4F, 0x4F, 0x4F, 0x99, 0x55, 0x55, 0x55, 0x9A, 0x59, 0xE1, 0x85, 0xA0, 0x83,
	0x61, 0x84, 0x86, 0x91, 0x87, 0x8A, 0x82, 0x88, 0x89, 0x8D, 0xA1, 0x8C, 0x8B, 0xA4, 0x95, 0xA2,
	0x93, 0x6F, 0x94, 0xF6, 0x97, 0xA3, 0x96, 0x81, 0x79, 0x98,
};

static const text_font_t _own_font = {
	.chars = _own_chars,
	.char_glyphs = _own_codes,
	.glyph_count = sizeof(_own_chars) / sizeof(_own_chars[0]),
	.glyph_width = 8,
	.glyph_height = 8,
	.glyph_size = _CELL_BYTES
};

// A letter's row r is colour 1 + r, and its shadow, a dot right and down, this one.
#define _OWN_SHADOW		9
// A colour in a table of halfwords, as RGB1555's: that one's union can't start a static uint16_t.
#define _RGB(r, g, b)		(uint16_t)(0x8000 | ((b) << 10) | ((g) << 5) | (r))
#define _SHADES(r, g, b)                                                                                   \
	_RGB(r, g, b), _RGB(r, g, b), _RGB(r, g, b), _RGB((r) - 1, (g) - 1, (b) - 1),                      \
	_RGB((r) - 3, (g) - 3, (b) - 3), _RGB((r) - 5, (g) - 5, (b) - 5),                                  \
	_RGB((r) - 7, (g) - 7, (b) - 7), _RGB((r) - 7, (g) - 7, (b) - 7)

static const uint16_t _own_palette[_COLOURS] = { 0, _SHADES(31, 31, 31), _RGB(0, 0, 3) };
static const uint16_t _own_title[_COLOURS] = { 0, _SHADES(31, 27, 14), _RGB(0, 0, 3) };

// The background: stripes at 45 degrees, 8 dots of 16, half see-through over a back screen from one blue to another. A
// character of 2x2 cells, each row's dots as nibbles.
static const uint8_t _own_tiles[] __aligned(4) = {
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x10, 0x11, 0x11, 0x11, 0x00, 0x11, 0x11, 0x10, 0x00,
	0x11, 0x11, 0x00, 0x00, 0x11, 0x10, 0x00, 0x00, 0x11, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x11, 0x00, 0x00, 0x01, 0x11,
	0x00, 0x00, 0x11, 0x11, 0x00, 0x01, 0x11, 0x11, 0x00, 0x11, 0x11, 0x11, 0x01, 0x11, 0x11, 0x11,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x11, 0x00, 0x00, 0x01, 0x11,
	0x00, 0x00, 0x11, 0x11, 0x00, 0x01, 0x11, 0x11, 0x00, 0x11, 0x11, 0x11, 0x01, 0x11, 0x11, 0x11,
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x10, 0x11, 0x11, 0x11, 0x00, 0x11, 0x11, 0x10, 0x00,
	0x11, 0x11, 0x00, 0x00, 0x11, 0x10, 0x00, 0x00, 0x11, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00,
};
static const uint32_t _own_map[] = { 0 };
static const uint16_t _own_stripes[_COLOURS] = { 0, _RGB(5, 9, 20) };

static const notice_background_t _own_background = {
	.tiles = _own_tiles,
	.tile_bytes = sizeof(_own_tiles),
	.map = _own_map,
	.map_width = 1,
	.map_height = 1,
	.palette = _own_stripes,
	.palettes = 1,
	.tile_side = 16,
	.blend = 16,
	.back_top = RGB1555_INITIALIZER(1, 1, 3, 11),
	.back_bottom = RGB1555_INITIALIZER(1, 2, 7, 19),
	.step_x = FIX16(0.25f),
	.step_y = FIX16(0.0f)
};

// ============================================================================
//   THE SCREEN
// ============================================================================

// What a notice puts on the screen, and what was there.
typedef struct _screen {
	const text_font_t *font;
	const uint16_t *palette;
	const uint16_t *title;
	const notice_background_t *background;
	// The background's page and its tiles, offsets in the bank. All of the notice's VRAM goes from tiles to _END.
	uint32_t page;
	uint32_t tiles;
	uint16_t columns;
	uint16_t rows;
	uint32_t fields;
	vdp2_ioregs_t regs;
	// Over the program's picture.
	bool picture;
	// The text's page and letters, offsets in the bank, the page's rows, and the first of the text's two palettes.
	uint32_t text_page;
	uint32_t letters;
	uint16_t page_rows;
	uint16_t palette_first;
	// VRAM from tiles on and then the colours; NULL with nothing to give back.
	uint16_t *saved;
} _screen_t;

static const notice_style_t *_style;
static _screen_t _screen;

static void
_halfwords_copy(volatile uint16_t *to, const volatile uint16_t *from, uint32_t bytes)
{
	for (uint32_t i = 0; i < (bytes / sizeof(uint16_t)); i++) {
		to[i] = from[i];
	}
}

static uint32_t
_colour_bytes(void)
{
	return ((_screen.regs.ramctl & _RAMCTL_CRMD) == _RAMCTL_CRMD_RGB888) ? sizeof(uint32_t) : sizeof(uint16_t);
}

static uint32_t
_colours_bytes(void)
{
	return (uint32_t)(_PALETTE_BACKGROUND + _screen.background->palettes) * _COLOURS * _colour_bytes();
}

static void
_palettes_write(uint32_t palette, const uint16_t *colours, uint32_t count)
{
	const uint32_t first = palette * _COLOURS;

	for (uint32_t i = 0; i < (count * _COLOURS); i++) {
		const uint32_t c = colours[i];

		if (_colour_bytes() == sizeof(uint32_t)) {
			// 5 bits a colour to 8 (ST-058-R2 3.4): blue at bits 23-16, green at 15-8, red at 7-0.
			((volatile uint32_t *)VDP2_CRAM(0))[first + i] = ((c & 0x7C00) << 9) | ((c & 0x03E0) << 6) | ((c & 0x001F) << 3);
		} else {
			((volatile uint16_t *)VDP2_CRAM(0))[first + i] = (uint16_t)c;
		}
	}
}

// At the start of a V blank, after Janus's handler: what that one may have committed doesn't reach the picture.
static void
_registers_write(const vdp2_ioregs_t *regs)
{
	vdp2_tvmd_vblank_in_next_wait(1);
	_halfwords_copy(_REGS->buffer, regs->buffer, sizeof(*regs));
}

// The display off: black, and VRAM is all the CPU's.
static void
_display_off(void)
{
	vdp2_ioregs_t regs = _screen.regs;

	regs.tvmd &= (uint16_t)~_TVMD_DISP;
	_registers_write(&regs);
}

static void
_background_scroll(void)
{
	const notice_background_t * const background = _screen.background;
	const uint32_t x = (uint32_t)background->step_x * _screen.fields;
	const uint32_t y = (uint32_t)background->step_y * _screen.fields;

	// 11 bits of dots and 8 of fraction, at the word's top (ST-058-R2 5.1, pp. 122-123).
	_screen.regs.scxin1 = (uint16_t)((x >> 16) & 0x07FF);
	_screen.regs.scxdn1 = (uint16_t)(x & 0xFF00);
	_screen.regs.scyin1 = (uint16_t)((y >> 16) & 0x07FF);
	_screen.regs.scydn1 = (uint16_t)(y & 0xFF00);
}

// The registers of the notice's own: everything it doesn't use is 0, so no window, colour offset, mosaic or line scroll of
// the program's is left on it.
static void
_registers_make(void)
{
	const vdp2_ioregs_t * const shadow = &vdp2_regs_shadow;
	const notice_background_t * const background = _screen.background;
	const uint32_t text_page = _VRAM(_TEXT_PAGE) - VDP2_VRAM_ADDR(0, 0);
	const uint32_t back_words = (_VRAM(_BACK_LINES) - VDP2_VRAM_ADDR(0, 0)) / sizeof(uint16_t);
	const uint32_t page = (_VRAM(_screen.page) - VDP2_VRAM_ADDR(0, 0)) /
	    ((background->tile_side == 16) ? _PAGE_BYTES_2X2 : _PAGE_BYTES);
	const bool high = ((shadow->tvmd & _TVMD_HRESO_HIGH) != 0);
	const bool dense = ((shadow->tvmd & _TVMD_LSMD) == _TVMD_LSMD);
	vdp2_ioregs_t * const regs = &_screen.regs;

	(void)memset(regs, 0, sizeof(*regs));
	regs->tvmd = shadow->tvmd | _TVMD_DISP;
	regs->exten = shadow->exten;
	regs->vrsize = shadow->vrsize;
	regs->ramctl = (shadow->ramctl & _RAMCTL_CRMD) | _RAMCTL_BANKS;
	for (uint32_t i = 0; i < 8; i++) {
		(&regs->cyca0l)[i] = _CYCLE_NONE;
	}
	regs->cycb1l = _CYCLE_B1;
	regs->bgon = _BGON;
	regs->chctla = (background->tile_side == 16) ? _CHCTLA_N1CHSZ : 0;
	// A plane's address in pages: 6 bits in the map register, plane A's and B's, and 3 over them in the offset (4.8, p. 87).
	regs->mpabn0 = (uint16_t)((text_page / _PAGE_BYTES) * 0x0101);
	regs->mpcdn0 = regs->mpabn0;
	regs->mpabn1 = (uint16_t)((page & 0x3F) * 0x0101);
	regs->mpcdn1 = regs->mpabn1;
	regs->mpofn = (uint16_t)((page >> 6) << 4);
	regs->zmxin0 = regs->zmxin1 = high ? 0 : 1;
	regs->zmxdn0 = regs->zmxdn1 = high ? _HALF_DOT : 0;
	regs->zmyin0 = regs->zmyin1 = dense ? 0 : 1;
	regs->zmydn0 = regs->zmydn1 = dense ? _HALF_DOT : 0;
	regs->bktau = (uint16_t)(_BKTAU_LINES | (back_words >> 16));
	regs->bktal = (uint16_t)back_words;
	regs->prina = _PRINA;
	if (background->blend != 0) {
		regs->ccctl = _CCCTL_N1CCEN;
		regs->ccrna = (uint16_t)((background->blend & 0x1F) << 8);
	}
	_background_scroll();

	uint16_t width;
	uint16_t height;

	vdp2_tvmd_display_res_get(&width, &height);
	_screen.columns = (uint16_t)(width / (high ? 16 : 8));
	_screen.rows = (uint16_t)(height / (dense ? 16 : 8));
	if (_screen.rows > _TEXT_ROWS) {
		_screen.rows = _TEXT_ROWS;
	}
}

// ============================================================================
//   OVER THE PICTURE
// ============================================================================

// Two priorities of a register, each under the text's.
static uint16_t
_priorities_under(uint16_t priorities)
{
	uint16_t low = priorities & 0x0007;
	uint16_t high = (priorities >> 8) & 0x0007;

	low = (low > _OVER_PRIORITY) ? _OVER_PRIORITY : low;
	high = (high > _OVER_PRIORITY) ? _OVER_PRIORITY : high;

	return (uint16_t)((high << 8) | low);
}

// A colour offset's channel over the picture: dark, or darker as a fade of the program's has it (what that one hides
// isn't to be seen). 9 bits with a sign.
static uint16_t
_offset_darker(const vdp2_ioregs_t *regs, uint16_t offset_a, uint16_t offset_b)
{
	int32_t shown = _OVER_DARK;

	if ((regs->clofen & ~regs->clofsl) != 0) {
		const int32_t a = (int32_t)(offset_a & 0x00FF) - (int32_t)(offset_a & 0x0100);

		shown = (a < shown) ? a : shown;
	}
	if ((regs->clofen & regs->clofsl) != 0) {
		const int32_t b = (int32_t)(offset_b & 0x00FF) - (int32_t)(offset_b & 0x0100);

		shown = (b < shown) ? b : shown;
	}
	return (uint16_t)shown & 0x01FF;
}

// The program's registers as its shadow has them, which is what is on the screen but for what it wrote since it last
// committed them, with NBG3 for the text over the rest, darker. A screen with reads in the bank the text takes is turned
// off; the others stay.
//? A shadow half written shows: the registers themselves can't be read back (ST-058-R2).
static void
_registers_picture(void)
{
	vdp2_ioregs_t * const regs = &_screen.regs;

	(void)memcpy(regs, &vdp2_regs_shadow, sizeof(*regs));

	const bool high = ((regs->tvmd & _TVMD_HRESO_HIGH) != 0);
	const bool split = ((regs->ramctl & _RAMCTL_VRBMD) != 0);
	// The pair of cycle pattern registers of the text's bank: B1's, or B0's for all of B when it isn't in two.
	const uint32_t bank = split ? 3 : 2;
	uint16_t * const cycles = &regs->cyca0l;
	uint16_t off = 0;

	for (uint32_t i = 0; i < 8; i++) {
		for (uint32_t shift = 0; shift < 16; shift += 4) {
			const uint32_t code = (cycles[i] >> shift) & 0xF;

			// A high-resolution mode has the first register's four timings alone.
			if (((i / 2) == bank) && (!high || ((i & 1) == 0))) {
				if (code < 8) {
					off |= (uint16_t)(1U << (code & 3));
				} else if (code == _CODE_VCSC_N0) {
					off |= _BGON_N0;
				} else if (code == _CODE_VCSC_N1) {
					off |= _BGON_N1;
				}
			}
			// With the CPU's timings in another bank, the console doesn't show NBG3 (#348).
			if (code == _CODE_CPU) {
				cycles[i] |= (uint16_t)(_CODE_NONE << shift);
			}
		}
	}
	cycles[bank * 2] = _CYCLE_OVER;
	cycles[(bank * 2) + 1] = _CYCLE_NONE;

	const uint16_t rotation_bank = split ? _RAMCTL_RDBS_B1 : _RAMCTL_RDBS_B0;

	if ((regs->ramctl & rotation_bank) != 0) {
		regs->ramctl &= (uint16_t)~rotation_bank;
		off |= _BGON_R0;
	}
	// RBG1 reads VRAM-B, and is NBG0's place.
	if ((regs->bgon & _BGON_R1) != 0) {
		off |= _BGON_R1 | _BGON_N0;
	}
	if ((regs->chctla & _CHCTLA_N0CHCN) == _CHCTLA_N0CHCN_16M) {
		off |= _BGON_N0;
	}
	if (((regs->chctla & _CHCTLA_N1CHCN_HIGH) != 0) || ((regs->zmctl & _ZMCTL_N1ZMQT) != 0)) {
		off |= _BGON_N1;
	}
	regs->bgon = (uint16_t)((regs->bgon & ~(off | _BGON_N3TPON)) | _BGON_N3);

	uint16_t width;
	uint16_t height;

	vdp2_tvmd_display_res_get(&width, &height);
	_screen.columns = high ? _OVER_COLUMNS_HIGH : (uint16_t)(width / 8);
	_screen.rows = (uint16_t)(height / 8);

	// NBG3: 16 colours, 8x8 characters, two-word names, one page, no map offset (4).
	regs->chctlb &= (uint16_t)~0x0030;
	regs->pncn3 = 0;
	regs->plsz &= (uint16_t)~0x00C0;
	regs->mpofn &= (uint16_t)~0x7000;
	regs->mpabn3 = (uint16_t)(((_VRAM(_screen.text_page) - VDP2_VRAM_ADDR(0, 0)) / _PAGE_BYTES) * 0x0101);
	regs->mpcdn3 = regs->mpabn3;
	// The page's text centred, the rest of the page blank at both sides.
	regs->scxn3 = (uint16_t)((((int32_t)_screen.columns * 8 - (int32_t)width) / 2) & 0x07FF);
	regs->scyn3 = 0;
	// No mosaic, window, colour calculation, shadow, line colour, special priority or colour calculation, nor colour
	// RAM offset of the program's on it.
	regs->mzctl &= (uint16_t)~_BGON_N3;
	regs->wctlb &= 0x00FF;
	regs->ccctl &= (uint16_t)~_BGON_N3;
	regs->sdctl &= (uint16_t)~_BGON_N3;
	regs->lnclen &= (uint16_t)~_BGON_N3;
	regs->sfprmd &= (uint16_t)~0x00C0;
	regs->sfccmd &= (uint16_t)~0x00C0;
	regs->craofa &= (uint16_t)~0x7000;

	regs->prisa = _priorities_under(regs->prisa);
	regs->prisb = _priorities_under(regs->prisb);
	regs->prisc = _priorities_under(regs->prisc);
	regs->prisd = _priorities_under(regs->prisd);
	regs->prina = _priorities_under(regs->prina);
	regs->prir = _priorities_under(regs->prir);
	regs->prinb = (uint16_t)((_OVER_PRIORITY_TEXT << 8) | (_priorities_under(regs->prinb) & 0x0007));

	regs->coar = _offset_darker(regs, regs->coar, regs->cobr);
	regs->coag = _offset_darker(regs, regs->coag, regs->cobg);
	regs->coab = _offset_darker(regs, regs->coab, regs->cobb);
	regs->clofen = _CLOFEN_OVER;
	regs->clofsl = 0;
	regs->tvmd |= _TVMD_DISP;

	// The text's palettes are the last two of colour RAM: 2,048 colours in mode 1, 1,024 in the others (3.4). The
	// picture's screens may use them too.
	_screen.palette_first = ((regs->ramctl & _RAMCTL_CRMD) == _RAMCTL_CRMD_1) ? 126 : 62;
}

// ============================================================================
//   THE TEXT AND THE BACKGROUND
// ============================================================================

// A glyph's cells, one under another, at VRAM.
static void
_glyph_load(uint32_t glyph, uint32_t offset)
{
	volatile uint32_t * const to = (volatile uint32_t *)_VRAM(offset);

	if (_screen.font->glyphs != NULL) {
		const uint32_t * const from = (const uint32_t *)&_screen.font->glyphs[glyph * _screen.font->glyph_size];

		for (uint32_t i = 0; i < (_screen.font->glyph_size / sizeof(uint32_t)); i++) {
			to[i] = from[i];
		}
		return;
	}

	// A row's bit 0 is its left dot (font.c).
	const uint8_t * const bits = &__dbgio_default_font.cg[glyph * 8];

	for (uint32_t row = 0; row < 8; row++) {
		const uint32_t shadow = (row > 0) ? (uint32_t)(bits[row - 1] << 1) : 0;
		uint32_t dots = 0;

		for (uint32_t bit = 0; bit < 8; bit++) {
			const uint32_t mask = 1U << bit;

			dots = (dots << 4) | (((bits[row] & mask) != 0) ? (row + 1) : ((shadow & mask) != 0) ? _OWN_SHADOW : 0);
		}
		to[row] = dots;
	}
}

// The text, centred, on the page: each letter's cells go to VRAM the first time it is written. From under on, the end of
// the text, it has the title's colours again.
static void
_text_write(const char *text, const char *under)
{
	const text_font_t * const font = _screen.font;
	const uint32_t cells = font->glyph_height / 8U;
	volatile uint32_t * const page = (volatile uint32_t *)_VRAM(_screen.text_page);
	const uint32_t letters = (_VRAM(_screen.letters) - VDP2_VRAM_ADDR(0, 0)) / _CELL_BYTES;
	// The glyph in each place of the letters'; the first place is the blank.
	uint16_t placed[NOTICE_CELLS_MAX];
	uint32_t count = 1;
	uint32_t lines = 1;

	for (uint32_t i = 0; i < (_CELL_BYTES / sizeof(uint32_t)); i++) {
		((volatile uint32_t *)_VRAM(_screen.letters))[i] = 0;
	}
	for (uint32_t i = 0; i < ((uint32_t)_screen.page_rows * _PAGE_SIDE); i++) {
		page[i] = letters;
	}
	for (const char *c = text; *c != '\0'; c++) {
		lines += (*c == '\n') ? 1 : 0;
	}
	assert(((lines * cells) <= _screen.rows) && "notice: the text has more lines than the screen");

	uint32_t row = ((lines * cells) < _screen.rows) ? ((_screen.rows - (lines * cells)) / 2) : 0;
	uint32_t palette = _PALETTE_TITLE;

	while (*text != '\0') {
		uint32_t length = 0;
		uint32_t point;

		for (const char *c = text; (*c != '\0') && (*c != '\n'); c = text_utf8_next(c, &point)) {
			length++;
		}
		// The first blank line ends the title.
		if (text >= under) {
			palette = _PALETTE_TITLE;
		} else if (length == 0) {
			palette = _PALETTE_TEXT;
		}

		uint32_t column = (length < _screen.columns) ? ((_screen.columns - length) / 2) : 0;

		while ((*text != '\0') && (*text != '\n')) {
			text = text_utf8_next(text, &point);

			const int32_t glyph = text_glyph_get(font, point);

			if ((glyph != TEXT_NO_GLYPH) && (column < _screen.columns) && ((row + cells) <= _screen.rows)) {
				uint32_t place = 1;

				while ((place < count) && (placed[place] != glyph)) {
					place += cells;
				}
				assert(((place + cells) <= NOTICE_CELLS_MAX) && "notice: more letters than NOTICE_CELLS_MAX's");
				if ((place == count) && ((place + cells) <= NOTICE_CELLS_MAX)) {
					_glyph_load((uint32_t)glyph, _screen.letters + (place * _CELL_BYTES));
					placed[place] = (uint16_t)glyph;
					count += cells;
				}
				for (uint32_t cell = 0; (cell < cells) && (place < count); cell++) {
					page[((row + cell) * _PAGE_SIDE) + column] = _NAME_PALETTE(_screen.palette_first + palette) | (letters + place + cell);
				}
			}
			column++;
		}
		row += cells;
		if (*text == '\n') {
			text++;
		}
	}
}

static uint32_t
_channel(uint32_t top, uint32_t bottom, uint32_t shift, uint32_t line, uint32_t lines)
{
	const int32_t from = (int32_t)((top >> shift) & 0x1F);
	const int32_t to = (int32_t)((bottom >> shift) & 0x1F);

	return (uint32_t)(from + (((to - from) * (int32_t)line) / (int32_t)lines)) << shift;
}

static void
_background_write(void)
{
	const notice_background_t * const background = _screen.background;
	const uint32_t side = (background->tile_side == 16) ? (_PAGE_SIDE / 2) : _PAGE_SIDE;
	const uint32_t base = _NAME_PALETTE(_PALETTE_BACKGROUND) | ((_VRAM(_screen.tiles) - VDP2_VRAM_ADDR(0, 0)) / _CELL_BYTES);
	volatile uint32_t * const page = (volatile uint32_t *)_VRAM(_screen.page);
	volatile uint16_t * const back = (volatile uint16_t *)_VRAM(_BACK_LINES);
	const uint32_t lines = (uint32_t)_screen.rows * (((_screen.regs.tvmd & _TVMD_LSMD) == _TVMD_LSMD) ? 16 : 8);

	_halfwords_copy((volatile uint16_t *)_VRAM(_screen.tiles), (const uint16_t *)background->tiles, background->tile_bytes);
	for (uint32_t y = 0; y < side; y++) {
		const uint32_t * const row = &background->map[(y % background->map_height) * background->map_width];

		for (uint32_t x = 0; x < side; x++) {
			page[(y * side) + x] = row[x % background->map_width] + base;
		}
	}
	for (uint32_t line = 0; line < _BACK_LINE_COUNT; line++) {
		const uint32_t at = (line < lines) ? line : (lines - 1);

		back[line] = (uint16_t)(0x8000 | _channel(background->back_top.raw, background->back_bottom.raw, 0, at, lines) |
		    _channel(background->back_top.raw, background->back_bottom.raw, 5, at, lines) |
		    _channel(background->back_top.raw, background->back_bottom.raw, 10, at, lines));
	}
}

// ============================================================================
//   A NOTICE
// ============================================================================
static void
_look_take(bool picture)
{
	_screen.picture = picture;
	_screen.text_page = picture ? _OVER_PAGE : _TEXT_PAGE;
	_screen.letters = picture ? _OVER_LETTERS : _LETTERS;
	_screen.page_rows = picture ? _OVER_PAGE_ROWS : _TEXT_ROWS;
	_screen.palette_first = 0;

	const notice_style_t own = { .font = NULL };
	const notice_style_t * const style = (_style != NULL) ? _style : &own;

	_screen.font = (style->font != NULL) ? style->font : &_own_font;
	_screen.palette = (style->font != NULL) ? style->palette : _own_palette;
	_screen.title = (style->title_palette != NULL) ? style->title_palette : (style->font != NULL) ? style->palette : _own_title;
	_screen.background = (style->background != NULL) ? style->background : &_own_background;

	const notice_background_t * const background = _screen.background;

	_screen.page = _TEXT_PAGE - ((background->tile_side == 16) ? _PAGE_BYTES_2X2 : _PAGE_BYTES);
	_screen.tiles = _screen.page - background->tile_bytes;
}

// under: a line apart below the text, or NULL.
static void
_show(const char *text, const char *under)
{
	static const char _gap[] = "\n\n\n";
	char lines[NOTICE_TEXT_MAX];

	_screen.fields = 0;
	if (_screen.picture) {
		_registers_picture();
	} else {
		_registers_make();
	}

	const uint16_t width = (uint16_t)(_screen.columns * 8);
	bool whole = text_wrap(_screen.font, 0, text, width, lines, sizeof(lines));
	size_t length = strlen(lines);

	if ((under != NULL) && whole && ((length + sizeof(_gap)) < sizeof(lines))) {
		(void)strcpy(&lines[length], _gap);
		length += sizeof(_gap) - 1;
		whole = text_wrap(_screen.font, 0, under, width, &lines[length], sizeof(lines) - length);
	}
	assert(whole && "notice: a text of over NOTICE_TEXT_MAX");
	(void)whole;
	_display_off();
	if (_screen.saved != NULL) {
		const uint32_t bytes = _END - _screen.tiles;

		_halfwords_copy(_screen.saved, (const volatile uint16_t *)_VRAM(_screen.tiles), bytes);
		_halfwords_copy(&_screen.saved[bytes / sizeof(uint16_t)], (const volatile uint16_t *)VDP2_CRAM(0), _colours_bytes());
	}
	_text_write(lines, &lines[length]);
	_palettes_write((uint32_t)_screen.palette_first + _PALETTE_TEXT, _screen.palette, 1);
	_palettes_write((uint32_t)_screen.palette_first + _PALETTE_TITLE, _screen.title, 1);
	if (!_screen.picture) {
		_background_write();
		_palettes_write(_PALETTE_BACKGROUND, _screen.background->palette, _screen.background->palettes);
	}
	_registers_write(&_screen.regs);
}

static void
_step(void)
{
	_screen.fields++;
	if (!_screen.picture) {
		_background_scroll();
	}
	_registers_write(&_screen.regs);
}

static bool
_a_held(void)
{
	(void)input_update();
	for (uint8_t i = 0; i < input_count(); i++) {
		if ((input_get(i)->held & INPUT_A) != 0) {
			return true;
		}
	}
	return false;
}

void
notice_style_set(const notice_style_t *style)
{
	assert((style == NULL) || (style->font == NULL) || ((style->palette != NULL) && (style->font->widths == NULL) &&
	    (style->font->glyph_width == 8) && ((style->font->glyph_height % 8) == 0)));
	assert((style == NULL) || (style->background == NULL) || ((style->background->palettes >= 1) &&
	    (style->background->palettes <= NOTICE_PALETTES_MAX)));
	assert((style == NULL) || (style->background == NULL) || (style->background->tile_side == 8) ||
	    (style->background->tile_side == 16));
	assert((style == NULL) || (style->background == NULL) ||
	    (style->background->tile_bytes <= (_TEXT_PAGE - _PAGE_BYTES)));

	_style = style;
}

void
notice_text_set(notice_id_t id, const char *text)
{
	assert(id < NOTICE_COUNT);

	_game_texts[id] = text;
}

const char *
notice_text_get(notice_id_t id)
{
	assert(id < NOTICE_COUNT);

	return (_game_texts[id] != NULL) ? _game_texts[id] : _texts[id];
}

bool
notice_ask(const char *text)
{
	assert(text != NULL);
	assert((cpu_intc_mask_get() < CPU_INTC_PRIORITY_VBLANK_IN) && "notice_ask: the V-blank-in's interrupt is masked");

	// The program hasn't started the pads: there is no peripheral yet.
	if (smpc_peripheral_raw_port(1)->peripheral == NULL) {
		input_init();
	}

	const bool collecting = smpc_peripheral_intback_enabled();

	smpc_peripheral_intback_enable(true);
	_look_take(false);
	_screen.regs.ramctl = vdp2_regs_shadow.ramctl;
	_screen.saved = malloc((_END - _screen.tiles) + _colours_bytes());

	const bool kept = (_screen.saved != NULL);

	_show(text, notice_text_get(NOTICE_PRESS_A));

	// Let go of, pressed, and let go of again.
	static const bool _waits[] = { true, false, true };

	for (uint32_t i = 0; i < (sizeof(_waits) / sizeof(_waits[0])); i++) {
		do {
			_step();
		} while (_a_held() == _waits[i]);
	}

	_display_off();
	if (kept) {
		const uint32_t bytes = _END - _screen.tiles;

		_halfwords_copy((volatile uint16_t *)_VRAM(_screen.tiles), _screen.saved, bytes);
		_halfwords_copy((volatile uint16_t *)VDP2_CRAM(0), &_screen.saved[bytes / sizeof(uint16_t)], _colours_bytes());
		free(_screen.saved);
	}
	_registers_write(&vdp2_regs_shadow);
	smpc_peripheral_intback_enable(collecting);

	return kept;
}

void
notice_stop(const char *text)
{
	assert(text != NULL);

	_look_take(false);
	_screen.saved = NULL;
	_show(text, NULL);
	while (true) {
		_step();
	}
}

void
notice_halt(const char *text, bool picture)
{
	assert(text != NULL);

	cpu_intc_mask_set(15);
	// First: a change of the frame buffers may be a few lines off.
	__vdp1_sync_still();
	__machine_still();
	__machine_sound_still();

	_look_take(picture);
	_screen.saved = NULL;
	_show(text, NULL);
	while (true) {
		_step();
	}
}

bool
notice_save_ask(save_status_t status)
{
	switch (status) {
	case SAVE_OK:
	case SAVE_NOT_FOUND:
		return true;
	case SAVE_NO_SPACE:
		(void)notice_ask(notice_text_get(NOTICE_SAVE_FULL));
		return false;
	case SAVE_UNFORMATTED:
		(void)notice_ask(notice_text_get(NOTICE_SAVE_UNFORMATTED));
		return false;
	default:
		(void)notice_ask(notice_text_get(NOTICE_SAVE_ERROR));
		return false;
	}
}

void
notice_cartridge_need(size_t bytes)
{
	if (dram_cart_size_get() < bytes) {
		notice_stop(notice_text_get((bytes <= 0x00100000) ? NOTICE_CARTRIDGE_1MB : NOTICE_CARTRIDGE_4MB));
	}
}
