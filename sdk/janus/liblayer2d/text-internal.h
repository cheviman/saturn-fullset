/**
 *    Name:         text-internal.h
 *    Description:  What text.c shares with text_cache.c and text_wrap.c, not installed (#696): a string's glyphs as
 *                  sprites, each from the one before (#929).
 *    Version:      0.1.0
 *    Created:      24-12-2026 (from text.c 0.4.0)
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _LAYER2D_TEXT_INTERNAL_H_
#define _LAYER2D_TEXT_INTERNAL_H_

#include <stdbool.h>
#include <string.h>

#include "text.h"
#include "draw_list-internal.h"

// U+000A, LINE FEED: the pen moves back to the string's x and down a glyph's height (text.h).
#define TEXT_LINE_FEED 0x0A

// The byte after the line the string is in: its LF, or its end. A byte 0AH is always an LF: a lead byte up to 7FH is
// its own character, and a continuation byte is 80H..BFH (Table 3-7), so no sequence text_utf8_next takes holds one.
static inline const char *
__text_line_end(const char *utf8)
{
	while ((*utf8 != '\0') && (*utf8 != TEXT_LINE_FEED)) {
		utf8++;
	}
	return utf8;
}

// A box text_box_t's rule allows: a glyph corner kept for it is a vertex the draw list takes.
static inline bool
__text_box_allowed(const text_box_t *box)
{
	return (box->left >= TEXT_BOX_MIN) && (box->top >= TEXT_BOX_MIN) && (box->right <= TEXT_BOX_MAX) &&
	    (box->bottom <= TEXT_BOX_MAX);
}

// A string's glyphs as sprites: what they all share, and whether the last one was added, so the next is that one again
// with its own corner and character (__draw_list_sprite_again).
typedef struct __text_run {
	draw_list_sprite_t sprite;
	draw_list_again_t again;
	bool added;
} __text_run_t;

static inline void
__text_run_begin(__text_run_t *run, const text_vdp1_t *text)
{
	const text_font_t * const font = text->font;
	draw_list_sprite_t * const sprite = &run->sprite;

	memset(sprite, 0, sizeof(*sprite));
	sprite->form = DRAW_LIST_FORM_NORMAL;
	sprite->width = font->glyph_width;
	sprite->height = font->glyph_height;
	sprite->flip = VDP1_CMDT_CHAR_FLIP_NONE;
	sprite->draw_mode.color_mode = VDP1_CMDT_CM_CLUT_16;
	sprite->draw_mode.end_code_disable = 1;
	sprite->lut_base = text->lut_base;
	run->added = false;
}

static inline void __always_inline
__text_run_add(__text_run_t *run, vdp1_vram_t char_base, int16_t x, int16_t y, uint16_t depth)
{
	if (run->added && __draw_list_sprite_again(&run->again, char_base, DRAW_LIST_VERTEX(x, y), depth)) {
		return;
	}

	run->sprite.points[0].x = x;
	run->sprite.points[0].y = y;
	run->sprite.char_base = char_base;
	run->added = draw_list_sprite_add(&run->sprite, depth);
	if (run->added) {
		__draw_list_again_get(&run->again);
	}
}

#endif /* !_LAYER2D_TEXT_INTERNAL_H_ */
