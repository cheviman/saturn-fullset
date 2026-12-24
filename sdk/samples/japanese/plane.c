/**
 *    Name:         plane.c
 *    Description:  The Japanese text sample on a scroll screen (#1008): the pages of ja.po as main.c shows them, dot for
 *                  dot, on NBG0 and with no VDP1 command. VDP2 VRAM has room for KANJI_CACHE_GLYPHS of the font's glyphs
 *                  (text_plane.h). A page with more different characters than that isn't shown, not even in part: the
 *                  screen is red (japanese_plane_small).
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <scroll_plane.h>
#include <text.h>
#include <text_plane.h>

#include "kanji.h"
#include "pages.h"

// The page on the screen, main.c's: 16 dots from the left and 8 from the top, in cells here, and 288 dots wide.
// japanese.py draws the same: change one, change the other.
#define PAGE_COLUMN	2
#define PAGE_ROW	1
#define PAGE_WIDTH	288
// How long a page stays, in frames.
#define PAGE_FRAMES	60
// A page's bytes once broken into lines: the longest, third_year, is 208 characters of 3 bytes and 13 lines.
#define PAGE_SIZE	1024

// The text's map: the screen's 40 x 28 cells, in sides that divide 64.
#define MAP_WIDTH	64
#define MAP_HEIGHT	32

// The back screen's colour tables, a word each at the end of VRAM: vdp2_sync commits which one is read.
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x01FFFE)
#define BACK_FULL_VRAM	VDP2_VRAM_ADDR(3, 0x01FFFC)
#define BACK_COLOR	RGB1555(1, 2, 4, 10)
// The back screen's under a page there is no room for.
#define BACK_FULL	RGB1555(1, 16, 0, 0)
// The text's plane above it (VDP2 priorities, 1 the lowest).
#define TEXT_PRIORITY	6

static const text_font_t _font = TEXT_FONT(kanji, KANJI, kanji_widths);
static plane_cell_t _shown[MAP_WIDTH * MAP_HEIGHT];
static plane_cell_t _cells[MAP_WIDTH * MAP_HEIGHT];
static text_plane_glyph_t _glyphs[KANJI_CACHE_GLYPHS];

// The names in one bank and the glyphs in another.
static const plane_t _plane = {
	.screen = VDP2_SCRN_NBG0,
	.colours = PLANE_BANKS_COLOURS_16,
	.tile_count = TEXT_PLANE_TILES(KANJI_CACHE_GLYPHS, KANJI_GLYPH_WIDTH, KANJI_GLYPH_HEIGHT),
	.map = _shown,
	.map_width = MAP_WIDTH,
	.map_height = MAP_HEIGHT,
	.palettes = kanji_palette,
	.palette_count = 1,
	.priority = TEXT_PRIORITY,
	.pn_bank = VDP2_VRAM_BANK_A0,
	.cg_bank = VDP2_VRAM_BANK_A1
};

static plane_layer_t _layer;
static text_plane_t _text;
static char _page[PAGE_SIZE];

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, BACK_COLOR);
	vdp2_tvmd_display_set();
}

static void
_page_set(uint32_t page)
{
	const bool whole = text_wrap(&_font, 0, pages[PAGES_LANG_JA][page], PAGE_WIDTH, _page, sizeof(_page));

	assert(whole);
	(void)whole;
}

void
main(void)
{
	uint32_t page = 0;
	uint32_t frames = 0;
	// Whether the page is still to be written.
	bool turning = true;
	plane_layer_config_t config = PLANE_LAYER_CONFIG_DEFAULT;

	// The glyphs are copied while the screen is drawn, and a page's names may take longer than the blank.
	config.cpu_banks = (1U << VDP2_VRAM_BANK_A0) | (1U << VDP2_VRAM_BANK_A1);
	plane_layer_set(&_layer, &_plane, 1, &config);
	text_plane_init(&_text, &_layer, VDP2_SCRN_NBG0, &_font, _shown, _cells, _glyphs, KANJI_CACHE_GLYPHS);
	_page_set(page);

	while (true) {
		if (turning) {
			text_plane_clear(&_text, 0, 0, MAP_WIDTH, MAP_HEIGHT);

			// TEXT_PLANE_WAIT, the characters of the page before in the way, is written the next frame, once that page is
			// off the screen; TEXT_PLANE_FULL never is.
			const text_plane_result_t result = text_plane_write(&_text, _page, PAGE_COLUMN, PAGE_ROW, 0);

			turning = (result == TEXT_PLANE_WAIT);
			if (result == TEXT_PLANE_FULL) {
				vdp2_scrn_back_color_set(BACK_FULL_VRAM, BACK_FULL);
			} else {
				vdp2_scrn_back_color_set(BACK_VRAM, BACK_COLOR);
			}
		}
		vdp2_sync();
		vdp2_sync_wait();
		text_plane_commit(&_text);

		if (++frames == PAGE_FRAMES) {
			frames = 0;
			page = (page + 1) % PAGES_STRINGS;
			_page_set(page);
			turning = true;
		}
	}
}
