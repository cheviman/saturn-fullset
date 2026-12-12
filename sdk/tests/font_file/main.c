/**
 *    Name:         main.c
 *    Description:  The font file test's program (#695). The bitmap discs draw bitmap.po's strings in one font, a
 *                  whole glyph a character: a BDF font as satasset reads it, or the PNG sheet make_sheet.py made from
 *                  the same BDF, so font_file.py finds the two frames equal to the BDF's bitmaps dot for dot. The
 *                  outline discs (FONT_FILE_OUTLINE) draw outline.po's string in a TrueType font rasterized at 16 and
 *                  at 24 dots to the em, each glyph moving the pen by its advance, and under it each character
 *                  alone, so font_file.py can check every glyph's place against the advances the font file gives.
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <sprite_vram.h>
#include <draw_list.h>
#include <text.h>

#include "game_text.h"
#include "scene.h"

#ifdef FONT_FILE_OUTLINE
#include "outline16.h"
#include "outline24.h"
#else
#include "font.h"
#endif

// The back screen's colour table: the last word of VRAM, as the text test keeps it (sdk/tests/text).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x01FFFE)
// The sprite layer above the back screen (VDP2 priorities, 1 the lowest).
#define SPRITE_PRIORITY 6
// The longest UTF-8 sequence and its NUL: one character alone, as a string.
#define CHARACTER_MAX 5

#ifdef FONT_FILE_OUTLINE
static const text_font_t _fonts[SCENE_OUTLINE_FONTS] = {
	TEXT_FONT(outline16, OUTLINE16, outline16_widths),
	TEXT_FONT(outline24, OUTLINE24, outline24_widths)
};
static const uint16_t *const _palettes[SCENE_OUTLINE_FONTS] = { outline16_palette, outline24_palette };
static text_vdp1_t _text[SCENE_OUTLINE_FONTS];
#else
// Without widths: every glyph moves the pen by the whole glyph, in the BDF font and in the sheet alike.
static const text_font_t _font = TEXT_FONT(font, FONT, NULL);
static text_vdp1_t _text;
#endif

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, SCENE_BACK_R, SCENE_BACK_G, SCENE_BACK_B));
	vdp2_tvmd_display_set();
}

static void
_sprites_set(void)
{
	// The glyphs' dots are lookup table words with their MSB set (satasset's palette), so the sprite layer
	// shows them as RGB (SPCTL SPCLMD 1, as the text test sets it).
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);
	draw_list_init();
#ifdef FONT_FILE_OUTLINE
	for (uint32_t i = 0; i < SCENE_OUTLINE_FONTS; i++) {
		const bool loaded = text_vdp1_load(&_text[i], &_fonts[i], _palettes[i], SCENE_OUTLINE_SPACING);
		assert(loaded);
		(void)loaded;
	}
#else
	const bool loaded = text_vdp1_load(&_text, &_font, font_palette, 0);
	assert(loaded);
	(void)loaded;
#endif
}

#ifdef FONT_FILE_OUTLINE
// The string in font i, then each of its characters alone in its slot (scene.h).
static void
_outline_draw(uint32_t i, const char *utf8)
{
	text_vdp1_draw(&_text[i], utf8, SCENE_OUTLINE_X, scene_outline_y[i], 0);
	uint32_t k = 0;
	while (*utf8 != '\0') {
		uint32_t point;
		const char *next = text_utf8_next(utf8, &point);
		char alone[CHARACTER_MAX];
		const size_t length = (size_t)(next - utf8);
		assert(length < CHARACTER_MAX);
		for (size_t b = 0; b < length; b++) {
			alone[b] = utf8[b];
		}
		alone[length] = '\0';
		const int16_t x = (int16_t)(SCENE_OUTLINE_X + (k % SCENE_OUTLINE_SLOTS_ACROSS) * SCENE_OUTLINE_SLOT);
		const int16_t y = (int16_t)(scene_outline_lone_y[i] + (k / SCENE_OUTLINE_SLOTS_ACROSS) * scene_outline_lone_step[i]);
		text_vdp1_draw(&_text[i], alone, x, y, 0);
		utf8 = next;
		k++;
	}
}
#endif

static void
_frame_draw(void)
{
	draw_list_begin(NULL);
#ifdef FONT_FILE_OUTLINE
	for (uint32_t i = 0; i < SCENE_OUTLINE_FONTS; i++) {
		_outline_draw(i, game_text[GAME_TEXT_LANG_EN][SCENE_OUTLINE_STRING]);
	}
#else
	for (uint32_t i = 0; i < SCENE_BITMAP_LINES; i++) {
		text_vdp1_draw(&_text, game_text[GAME_TEXT_LANG_EN][i], scene_bitmap_x[i], scene_bitmap_y[i], 0);
	}
#endif
	draw_list_submit();
}

void
main(void)
{
	_sprites_set();
	vdp2_sync();
	vdp2_sync_wait();
	while (true) {
		_frame_draw();
		vdp1_sync();
		vdp1_sync_wait();
	}
}
