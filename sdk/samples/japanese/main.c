/**
 *    Name:         main.c
 *    Description:  The Japanese text sample (#696): the pages of ja.po, one after another, in a font too large to load
 *                  whole. Each page is broken into lines by the Japanese rules (text_wrap) and drawn by libgame2d with
 *                  drawTextFont, as any other font (loadFontCache, #1009). A page turns by itself every PAGE_FRAMES
 *                  frames.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: on libgame2d, #1009)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include <game2d.h>
#include <text.h>

#include "kanji.h"
#include "pages.h"

// The page on the screen: 18 full-width characters a line and 13 lines, 16 dots each. japanese.py draws the same:
// change one, change the other.
#define PAGE_X		16
#define PAGE_Y		8
#define PAGE_WIDTH	288
// How long a page stays, in frames.
#define PAGE_FRAMES	60
// A page's bytes once broken into lines: the longest, third_year, is 208 characters of 3 bytes and 13 lines.
#define PAGE_SIZE	1024

#define BACK_COLOR	COLOR_RGB(2, 4, 10)

static const text_font_t _font_data = TEXT_FONT(kanji, KANJI, kanji_widths);
static char _page[PAGE_SIZE];

static void
_page_set(uint32_t page)
{
	const bool whole = text_wrap(&_font_data, 0, pages[PAGES_LANG_JA][page], PAGE_WIDTH, _page, sizeof(_page));

	assert(whole);
	(void)whole;
}

void
main(void)
{
	uint32_t page = 0;
	uint32_t frames = 0;

	initGame();

	// The font has every character of every page, and VDP1 VRAM holds KANJI_CACHE_GLYPHS of them at a time. A page with
	// more different ones stops the program (japanese_small).
	const Font font = loadFontCache(&_font_data, kanji_palette, 0, KANJI_CACHE_GLYPHS);

	_page_set(page);
	while (true) {
		clearBackground(BACK_COLOR);
		drawTextFont(font, _page, PAGE_X, PAGE_Y);
		endFrame();

		if (++frames == PAGE_FRAMES) {
			frames = 0;
			page = (page + 1) % PAGES_STRINGS;
			_page_set(page);
		}
	}
}
