/**
 *    Name:         font_cache.c
 *    Description:  libgame2d's fonts too large for VDP1 VRAM (#1009): loadFontCache's, over liblayer2d's cache of glyphs
 *                  (text_cache.h). drawTextFont and unloadFont (text.c) come here through the Font's cache.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdlib.h>

#include "../liblayer2d/text_cache.h"

#include "game2d-internal.h"

typedef struct font_cache {
	// First: text.c has its address as the Font's cache.
	struct game2d_font_cache calls;
	text_cache_t text;
	struct font_cache *next;
	texture_cache_entry_t records[];
} font_cache_t;

// Every font loaded, for the frame's step.
static font_cache_t *_fonts;

static void
_frame_next(void)
{
	for (font_cache_t *font = _fonts; font != NULL; font = font->next) {
		text_cache_frame_next(&font->text);
		// text_cache keeps the glyphs of the list before, as the VDP1 may be drawing it while the program builds the
		// next. In FRAME_SYNC_LIST it isn't: endFrame has waited for the list to be drawn and shown, so a frame more
		// has passed for the cache, and a page may use all of it.
		if (__game2d.sync != FRAME_SYNC_FIELD) {
			text_cache_frame_next(&font->text);
		}
	}
}

static bool
_draw(struct game2d_font_cache *cache, const char *text, int32_t x, int32_t y)
{
	font_cache_t * const font = (font_cache_t *)cache;
	const text_cache_result_t result = text_cache_draw_cut(&font->text, text, x, y, &__game2d_text_screen, GAME_DEPTH);

	assert((result != TEXT_CACHE_FULL) &&
	    "drawTextFont: more different characters in a frame than loadFontCache was told");
	return result == TEXT_CACHE_DRAWN;
}

static void
_unload(struct game2d_font_cache *cache)
{
	font_cache_t * const font = (font_cache_t *)cache;
	font_cache_t **from = &_fonts;

	while ((*from != NULL) && (*from != font)) {
		from = &(*from)->next;
	}
	assert((*from != NULL) && "unloadFont: not a loaded font");
	*from = font->next;
	text_cache_deinit(&font->text);
	free(font);
}

Font
loadFontCache(const struct text_font *font, const uint16_t *palette, int spacing, int characters)
{
	GAME2D_READY("loadFontCache");
	assert((font != NULL) && (palette != NULL) && "loadFontCache: no font or palette");
	assert((spacing >= 0) && (spacing <= UINT8_MAX) && "loadFontCache: a spacing outside 0..255");
	assert((characters > 0) && (characters <= UINT16_MAX) && "loadFontCache: characters outside 1..65535");

	font_cache_t * const loaded = malloc(sizeof(*loaded) + ((size_t)characters * sizeof(loaded->records[0])));

	assert((loaded != NULL) && "loadFontCache: no work RAM for the characters' records");

	const bool placed = text_cache_init(&loaded->text, font, palette, (uint8_t)spacing, loaded->records,
	    (uint16_t)characters);

	assert(placed && "loadFontCache: no VDP1 VRAM for the characters");
	(void)placed;
	loaded->calls.draw = _draw;
	loaded->calls.unload = _unload;
	loaded->next = _fonts;
	_fonts = loaded;
	__game2d.fonts_next = _frame_next;

	return (Font){ .font = font, .glyphs = (uint32_t)(uintptr_t)loaded->text.cache.base,
	    .colors = loaded->text.text.lut_base, .spacing = (uint8_t)spacing, .cache = &loaded->calls };
}
