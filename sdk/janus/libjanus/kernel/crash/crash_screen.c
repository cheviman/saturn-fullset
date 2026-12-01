/**
 *    Name:         crash_screen.c
 *    Description:  The crash's screen (#25): the VDP2's NBG3 alone, with dbgio's font, the CPU writing its page
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    It doesn't go through dbgio's VDP2 device, which is where the exception's and the assert's text went before.
 *    That device takes its state and its page from the heap, which may be what is broken or full, and the program
 *    may be using it. The font is dbgio's, and the characters and the page are where that device puts its own, so
 *    what reads its text out of VRAM (sdk/tests/chipcheck.py) reads this.
 *
 *    Every VDP2 register is set here, from 0. The program may have left a colour offset that fades the screen to
 *    black, a window, a mosaic or colour RAM in another mode, and __reset() leaves them.
 */

// Every program links this and only a crash runs it: the smallest code, not the fastest.
#pragma GCC optimize ("Os")

#include <stdint.h>
#include <string.h>

#include <dbgio/dbgio-internal.h>

#include <vdp.h>

#include <internal.h>
#include <vdp-internal.h>

#include "crash-internal.h"

// The last bank of VRAM: the characters and the page, as dbgio's VDP2 device (dbgio/devices/vdp2.c).
#define SCREEN_BANK		DBGIO_VDP2_DEFAULT_BANK
#define SCREEN_CPD		VDP2_VRAM_ADDR(SCREEN_BANK, 0x1C000)
#define SCREEN_PAGE		VDP2_VRAM_ADDR(SCREEN_BANK, 0x1E000)
// The last of colour RAM's 16-colour palettes, with 5 bits a colour.
#define SCREEN_PALETTE		VDP2_CRAM_MODE_0_OFFSET(0, 127, 0)

// The back screen's colour and where it is, __reset()'s: a screen this green is a crash's even with no text on it.
#define BACK_ADDR		VDP2_VRAM_ADDR(0, 0x01FFFE)
#define BACK_COLOR		RGB1555(1, 0, 7, 0)

// The VDP2 User's Manual (ST-058-R2). RAMCTL (p. 45): VRAM-A and VRAM-B in two banks each, as the addresses above
// take them, and colour RAM in mode 1, as __vdp_init leaves both. No bank is RBG0's (p. 149).
#define RAMCTL_VRAMD		0x0100
#define RAMCTL_VRBMD		0x0200
#define RAMCTL_CRMD_1		0x1000
// NBG3's two reads, one a cycle at 16 colours and no reduction (tables 3.2 and 3.3, pp. 33-34): its characters at
// T3 and its pattern names at T7, as dbgio has them alone. The other banks are left with no access: the console
// doesn't show NBG3 when they hold "CPU read/write" timings and RBG0 is off (#348).
#define CYCP_NONE		0xFFFFFFFFUL
#define CYCP_SCREEN		0xFFF7FFF3UL

#define BANK_COUNT		4

#define SCREEN_PRIORITY		7

// A page of one-word pattern names is 64x64 cells (Table 4.4, p. 64), and 40x28 of them show at 320x224.
#define PAGE_COLS		64
#define PAGE_ROWS		64
#define SCREEN_COLS		40
#define SCREEN_ROWS		28

// A character is 8x8 dots of 4 bits.
#define CHAR_SIZE		32

// What the last row says when there is more text than rows. The SCI has it all.
#define MORE_TEXT		"... (the rest is on the serial line)"

static const vdp2_scrn_cell_format_t _cell_format = {
	.scroll_screen = VDP2_SCRN_NBG3,
	.ccc           = VDP2_SCRN_CCC_PALETTE_16,
	.char_size     = VDP2_SCRN_CHAR_SIZE_1X1,
	.pnd_size      = 1,
	.aux_mode      = VDP2_SCRN_AUX_MODE_1,
	.plane_size    = VDP2_SCRN_PLANE_SIZE_1X1,
	.cpd_base      = SCREEN_CPD,
	.palette_base  = SCREEN_PALETTE
};

static const vdp2_scrn_normal_map_t _normal_map = {
	.plane_a = SCREEN_PAGE,
	.plane_b = SCREEN_PAGE,
	.plane_c = SCREEN_PAGE,
	.plane_d = SCREEN_PAGE
};

static uint32_t _col;
static uint32_t _row;

static void
_char_put(uint32_t col, uint32_t row, uint8_t ch)
{
	volatile uint16_t * const page = (volatile uint16_t *)SCREEN_PAGE;

	page[(row * PAGE_COLS) + col] = VDP2_SCRN_PND_CONFIG_1(0, SCREEN_CPD + (ch * CHAR_SIZE), SCREEN_PALETTE);
}

void
__crash_screen_start(void)
{
	// Everything the program had going stops, the slave with it, and the display is 320x224.
	__reset();

	vdp2_ioregs_t * const regs = &_state_vdp2()->shadow_regs;

	// The TV mode is __reset()'s; the rest of the registers start from 0.
	const uint16_t tvmd = regs->tvmd;

	(void)memset(regs, 0, sizeof(*regs));

	regs->tvmd = tvmd;
	regs->ramctl = RAMCTL_VRAMD | RAMCTL_VRBMD | RAMCTL_CRMD_1;

	for (uint32_t bank = 0; bank < BANK_COUNT; bank++) {
		vdp2_vram_cycp_bank_get(bank)->raw = (bank == SCREEN_BANK) ? CYCP_SCREEN : CYCP_NONE;
	}

	vdp2_scrn_cell_format_set(&_cell_format, &_normal_map);
	vdp2_scrn_priority_set(VDP2_SCRN_NBG3, SCREEN_PRIORITY);
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG3);
	vdp2_scrn_back_color_set(BACK_ADDR, BACK_COLOR);

	vdp2_tvmd_vblank_in_next_wait(1);

	__dbgio_font_1bpp_4bpp_decompress(&__dbgio_default_font, (uint8_t *)SCREEN_CPD);
	(void)memcpy((void *)SCREEN_PALETTE, __dbgio_default_font.pal, __dbgio_default_font.pal_size);

	for (uint32_t row = 0; row < PAGE_ROWS; row++) {
		for (uint32_t col = 0; col < PAGE_COLS; col++) {
			_char_put(col, row, '\0');
		}
	}

	_col = 0;
	_row = 0;
}

void
__crash_screen_puts(const char *text)
{
	for (const char *c = text; *c != '\0'; c++) {
		if (*c == '\n') {
			_col = 0;
			_row++;
			continue;
		}

		if (_col == SCREEN_COLS) {
			_col = 0;
			_row++;
		}

		if (_row == SCREEN_ROWS) {
			// The first character past the last row: the row says there was more. Nothing is written after it.
			_row++;

			uint32_t col = 0;

			for (const char *m = MORE_TEXT; *m != '\0'; m++) {
				_char_put(col, SCREEN_ROWS - 1, (uint8_t)*m);
				col++;
			}
			for (; col < SCREEN_COLS; col++) {
				_char_put(col, SCREEN_ROWS - 1, '\0');
			}
		}

		if (_row < SCREEN_ROWS) {
			_char_put(_col, _row, (uint8_t)*c);
			_col++;
		}
	}
}

void
__crash_screen_show(void)
{
	vdp2_tvmd_vblank_in_next_wait(1);

	__vdp2_commit(0);
	__vdp2_commit_wait(0);
}
