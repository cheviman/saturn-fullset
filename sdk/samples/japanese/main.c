/**
 *    Name:         main.c
 *    Description:  The Japanese text sample (#696): the pages of ja.po, one after another, in a font too large to keep
 *                  in VDP1 VRAM whole. Each page is broken into lines by the Japanese rules (text_wrap) and drawn from
 *                  a cache of the font's glyphs (text_cache.h). A page turns by itself every PAGE_FRAMES frames.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <draw_list.h>
#include <sprite_vram.h>
#include <text.h>
#include <text_cache.h>

#include "kanji.h"
#include "pages.h"

// The page on the screen, 320 x 224: 18 full-width characters a line and 13 lines, 16 dots each. japanese.py draws the
// same: change one, change the other.
#define SCREEN_WIDTH	320
#define SCREEN_HEIGHT	224
#define PAGE_X		16
#define PAGE_Y		8
#define PAGE_WIDTH	288
// How long a page stays, in frames.
#define PAGE_FRAMES	60
// A page's bytes once broken into lines: the longest, third_year, is 208 characters of 3 bytes and 13 lines.
#define PAGE_SIZE	1024

// The back screen's colour tables, a word each at the end of VRAM: vdp2_sync commits which one is read.
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x01FFFE)
#define BACK_FULL_VRAM	VDP2_VRAM_ADDR(3, 0x01FFFC)
#define BACK_COLOR	RGB1555(1, 2, 4, 10)
// The back screen's under a page the cache can't hold.
#define BACK_FULL	RGB1555(1, 16, 0, 0)
// The sprite layer above the back screen (VDP2 priorities, 1 the lowest).
#define SPRITE_PRIORITY	6

static const text_font_t _font = TEXT_FONT(kanji, KANJI, kanji_widths);
static texture_cache_entry_t _records[KANJI_CACHE_GLYPHS];
static text_cache_t _text;
static char _page[PAGE_SIZE];

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, BACK_COLOR);
	vdp2_tvmd_display_set();
}

static void
_sprites_set(void)
{
	// The glyphs' dots are lookup table words with their MSB set (satasset's palette), so the sprite layer shows them
	// as RGB (SPCTL SPCLMD 1).
	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	// Each list is drawn whole, however long the frame that made it took, and shown with that frame's back screen: in
	// Janus's default the VDP1 would draw a page's list while the next one's replaces it (#890).
	vdp1_sync_interval_set(-1);
	vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT);
	sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);
	draw_list_init();

	const bool placed = text_cache_init(&_text, &_font, kanji_palette, 0, _records, KANJI_CACHE_GLYPHS);

	assert(placed);
	(void)placed;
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

	const int16_t rows = (int16_t)vdp1_sync_erase_rows_get();
	const draw_list_shape_t cover = {
		.kind = DRAW_LIST_SHAPE_POLYGON,
		.points = {
			{ .x = 0, .y = rows }, { .x = SCREEN_WIDTH - 1, .y = rows },
			{ .x = SCREEN_WIDTH - 1, .y = SCREEN_HEIGHT - 1 }, { .x = 0, .y = SCREEN_HEIGHT - 1 }
		}
	};

	_sprites_set();
	_page_set(page);
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
		text_cache_frame_next(&_text);
		draw_list_begin(NULL);
		// The rows the variable interval's V-blank erase may not reach, under everything (#924).
		draw_list_shape_add(&cover, UINT16_MAX);
		// TEXT_CACHE_WAIT, the glyphs of the page before in the way, is drawn the next frame; TEXT_CACHE_FULL, more
		// characters than the cache holds, never is: the page stays empty over red (japanese_small).
		const text_cache_result_t result = text_cache_draw(&_text, _page, PAGE_X, PAGE_Y, 0);

		draw_list_submit();
		if (result == TEXT_CACHE_FULL) {
			vdp2_scrn_back_color_set(BACK_FULL_VRAM, BACK_FULL);
		} else {
			vdp2_scrn_back_color_set(BACK_VRAM, BACK_COLOR);
		}
		vdp1_sync();
		vdp2_sync();
		vdp2_sync_wait();

		if (++frames == PAGE_FRAMES) {
			frames = 0;
			page = (page + 1) % PAGES_STRINGS;
			_page_set(page);
		}
	}
}
