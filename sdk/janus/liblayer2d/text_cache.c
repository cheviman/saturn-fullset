/**
 *    Name:         text_cache.c
 *    Description:  Text in a font too large for VDP1 VRAM (#696): text_cache.h's, over texture_cache.h's cache of VDP1
 *                  textures, one of a glyph's size each, and text.c's sprites.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <string.h>

#include <vdp.h>

#include "text_cache.h"
#include "text-internal.h"
#include "sprite_vram.h"

// The characters that draw nothing, so take no glyph of the cache: the space and the ideographic space.
#define _SPACE 0x20
#define _IDEOGRAPHIC_SPACE 0x3000

// The characters whose record the search for their glyph leaves for the drawing, so it doesn't search again: a screen of
// 18 x 14 characters of 16 dots is 252. Those past them are searched twice.
#define _FOUND_MAX 256
#define _NOT_FOUND 0xFFFF

static_assert(TEXTURE_CACHE_RECORDS_MAX <= _NOT_FOUND, "a record's number fits a uint16_t under _NOT_FOUND");

// By the CPU: a glyph is copied where no list the VDP1 may be drawing reads (texture_cache.h keeps those), so nothing
// waits for a VBLANK-IN and no page is too long for the DMA queue's list.
static void
_vram_write(void *vram, const void *from, uint32_t size)
{
	volatile uint16_t * const to = vram;
	const uint16_t * const words = from;

	for (uint32_t i = 0; i < size / sizeof(uint16_t); i++) {
		to[i] = words[i];
	}
}

bool
text_cache_init(text_cache_t *cache, const text_font_t *font, const uint16_t *palette, uint8_t spacing,
    texture_cache_entry_t *records, uint16_t glyph_count)
{
	assert((cache != NULL) && (font != NULL) && (palette != NULL) && (records != NULL) && (glyph_count > 0));

	const uint32_t size = (uint32_t)glyph_count * font->glyph_size;
	void * const glyphs = sprite_vram_alloc(SPRITE_VRAM_CHAR, size, NULL);
	void * const lut = sprite_vram_alloc(SPRITE_VRAM_LUT, SPRITE_VRAM_LUT_SIZE, NULL);

	if ((glyphs == NULL) || (lut == NULL) ||
	    (texture_cache_init(&cache->cache, glyphs, size, records, glyph_count, TEXTURE_CACHE_KEPT_FRAMES_DEFAULT) != 0)) {
		if (glyphs != NULL) {
			sprite_vram_free(SPRITE_VRAM_CHAR, glyphs);
		}
		if (lut != NULL) {
			sprite_vram_free(SPRITE_VRAM_LUT, lut);
		}
		return false;
	}
	_vram_write(lut, palette, SPRITE_VRAM_LUT_SIZE);
	cache->text = (text_vdp1_t){ .font = font, .lut_base = (vdp1_vram_t)(uintptr_t)lut, .spacing = spacing };
	cache->used = 0;
	return true;
}

void
text_cache_deinit(text_cache_t *cache)
{
	assert(cache != NULL);

	sprite_vram_free(SPRITE_VRAM_CHAR, cache->cache.base);
	sprite_vram_free(SPRITE_VRAM_LUT, (void *)(uintptr_t)cache->text.lut_base);
}

void
text_cache_frame_next(text_cache_t *cache)
{
	assert(cache != NULL);

	texture_cache_frame_next(&cache->cache);
	cache->used = 0;
}

// The glyph a character draws, or TEXT_NO_GLYPH; *advance gets how far it moves the pen.
static int32_t
_glyph(const text_cache_t *cache, uint32_t point, uint16_t *advance)
{
	const int32_t glyph = text_glyph_get(cache->text.font, point);

	*advance = text_glyph_advance(cache->text.font, glyph, cache->text.spacing);
	return ((point == _SPACE) || (point == _IDEOGRAPHIC_SPACE)) ? TEXT_NO_GLYPH : glyph;
}

// Every glyph of the string in the cache, marked as this frame's, and the records of its first _FOUND_MAX characters.
static text_cache_result_t
_glyphs_place(text_cache_t *cache, const char *utf8, uint16_t *found)
{
	const text_font_t * const font = cache->text.font;
	// The record's word: the frame, plus one as an added one's is 0, that last counted the glyph in cache->used.
	const uint32_t counted = texture_cache_frame_get(&cache->cache) + 1;

	for (uint32_t i = 0; *utf8 != '\0'; i++) {
		uint32_t point;
		uint16_t advance;

		utf8 = text_utf8_next(utf8, &point);
		if (i < _FOUND_MAX) {
			found[i] = _NOT_FOUND;
		}
		if (point == TEXT_LINE_FEED) {
			continue;
		}

		const int32_t glyph = _glyph(cache, point, &advance);

		if (glyph == TEXT_NO_GLYPH) {
			continue;
		}

		texture_cache_entry_t *entry = texture_cache_find(&cache->cache, (uint32_t)glyph, 0, 0);

		if (entry == NULL) {
			entry = texture_cache_add(&cache->cache, (uint32_t)glyph, 0, 0, font->glyph_size);
			if (entry == NULL) {
				// Every record holds a glyph then, of this frame or of the one before.
				return (cache->used == cache->cache.record_count) ? TEXT_CACHE_FULL : TEXT_CACHE_WAIT;
			}
			_vram_write(entry->vram, &font->glyphs[(uint32_t)glyph * font->glyph_size], font->glyph_size);
		}
		if (entry->user != counted) {
			entry->user = counted;
			cache->used++;
		}
		if (i < _FOUND_MAX) {
			found[i] = (uint16_t)(entry - cache->cache.records);
		}
	}
	return TEXT_CACHE_DRAWN;
}

text_cache_result_t
text_cache_draw(text_cache_t *cache, const char *utf8, int16_t x, int16_t y, uint16_t depth)
{
	assert((cache != NULL) && (utf8 != NULL));

	const text_font_t * const font = cache->text.font;
	uint16_t found[_FOUND_MAX];
	const text_cache_result_t result = _glyphs_place(cache, utf8, found);

	if (result != TEXT_CACHE_DRAWN) {
		return result;
	}

	int16_t px = x;
	int16_t py = y;
	__text_run_t run;

	__text_run_begin(&run, &cache->text);
	for (uint32_t i = 0; *utf8 != '\0'; i++) {
		uint32_t point;
		uint16_t advance;

		utf8 = text_utf8_next(utf8, &point);
		if (point == TEXT_LINE_FEED) {
			px = x;
			py += font->glyph_height;
			continue;
		}

		const texture_cache_entry_t *entry = NULL;

		if ((i < _FOUND_MAX) && (found[i] != _NOT_FOUND)) {
			entry = &cache->cache.records[found[i]];
			advance = text_glyph_advance(font, (int32_t)entry->key[0], cache->text.spacing);
		} else {
			const int32_t glyph = _glyph(cache, point, &advance);

			if (glyph != TEXT_NO_GLYPH) {
				entry = texture_cache_find(&cache->cache, (uint32_t)glyph, 0, 0);
			}
		}
		if (entry != NULL) {
			__text_run_add(&run, (vdp1_vram_t)(uintptr_t)entry->vram, px, py, depth);
		}
		px += (int16_t)advance;
	}
	return TEXT_CACHE_DRAWN;
}
