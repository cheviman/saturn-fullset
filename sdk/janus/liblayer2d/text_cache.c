/**
 *    Name:         text_cache.c
 *    Description:  Text in a font too large for VDP1 VRAM (#696): text_cache.h's, over texture_cache.h's cache of VDP1
 *                  textures, one of a glyph's size each, and text.c's sprites.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: text_cache_draw_cut, #1009)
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

#define _NO_RECORD 0xFFFF

static_assert(TEXTURE_CACHE_RECORDS_MAX <= _NO_RECORD, "a record's number fits a uint16_t under _NO_RECORD");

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
	cache->placed_count = 0;
	for (uint32_t i = 0; i < TEXT_CACHE_PLACED_MAX; i++) {
		cache->placed[i].record = _NO_RECORD;
	}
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
	cache->placed_count = 0;
}

// Where the drawing of a string is: the bytes left and the pen, which is wider than a vertex as a string may start and
// run outside the box.
typedef struct _pen {
	const char *utf8;
	int32_t x;
	int32_t y;
} _pen_t;

// The next character of the string, its place in pen, or false at the end. With a box, what text_vdp1_draw_cut skips:
// the rest of a line past the right side or above the top, and everything under the bottom.
static inline bool
_pen_next(_pen_t *pen, const text_font_t *font, const text_box_t *box, int32_t x, uint32_t *point)
{
	while (*pen->utf8 != '\0') {
		if (box != NULL) {
			if (pen->y > box->bottom) {
				return false;
			}
			if ((pen->x > box->right) || (pen->y <= (int32_t)box->top - font->glyph_height)) {
				pen->utf8 = __text_line_end(pen->utf8);
				if (*pen->utf8 == '\0') {
					return false;
				}
			}
		}
		pen->utf8 = text_utf8_next(pen->utf8, point);
		if (*point != TEXT_LINE_FEED) {
			return true;
		}
		pen->x = x;
		pen->y += font->glyph_height;
	}
	return false;
}

// A glyph at the pen has a dot in the box, _pen_next having skipped the ones past its other three sides.
static inline bool
_pen_inside(const _pen_t *pen, const text_font_t *font, const text_box_t *box)
{
	return (box == NULL) || (pen->x > (int32_t)box->left - font->glyph_width);
}

// What a character at the pen is.
typedef enum _found {
	// Nothing to draw: a space, or a character the font lacks when it lacks '?' too, or one left of the box.
	_FOUND_NOTHING,
	// Its glyph is in VDP1 VRAM, marked as this frame's.
	_FOUND_GLYPH,
	// Its glyph isn't, and nothing can make room for it.
	_FOUND_NO_ROOM
} _found_t;

// Finds a character's glyph in the cache, copying it there when it isn't, and how far the character moves the pen. The
// cache's key is the character, not the glyph, so the font's table is searched only for a glyph that isn't there; the
// ones the font lacks are all TEXT_MISSING_CHARACTER.
static _found_t
_glyph_find(text_cache_t *cache, uint32_t point, bool inside, texture_cache_entry_t **found, uint16_t *advance)
{
	const text_font_t * const font = cache->text.font;

	if (!inside || (point == _SPACE) || (point == _IDEOGRAPHIC_SPACE)) {
		const int32_t glyph = (font->widths != NULL) ? text_glyph_get(font, point) : TEXT_NO_GLYPH;

		*advance = text_glyph_advance(font, glyph, cache->text.spacing);
		return _FOUND_NOTHING;
	}

	texture_cache_entry_t *entry = texture_cache_find(&cache->cache, point, 0, 0);

	if (entry == NULL) {
		int32_t glyph = text_glyph_find(font, point);

		if (glyph == TEXT_NO_GLYPH) {
			point = TEXT_MISSING_CHARACTER;
			glyph = text_glyph_find(font, point);
			if (glyph == TEXT_NO_GLYPH) {
				*advance = text_glyph_advance(font, glyph, cache->text.spacing);
				return _FOUND_NOTHING;
			}
			entry = texture_cache_find(&cache->cache, point, 0, 0);
		}
		if (entry == NULL) {
			entry = texture_cache_add(&cache->cache, point, 0, 0, font->glyph_size);
			if (entry == NULL) {
				return _FOUND_NO_ROOM;
			}
			entry->user = (uint32_t)glyph;
			_vram_write(entry->vram, &font->glyphs[(uint32_t)glyph * font->glyph_size], font->glyph_size);
		}
	}
	*found = entry;
	*advance = text_glyph_advance(font, (int32_t)entry->user, cache->text.spacing);
	return _FOUND_GLYPH;
}

// Why there is no room: whether every glyph held is this frame's, or some are the frame before's.
static text_cache_result_t
_no_room(const text_cache_t *cache)
{
	for (uint32_t i = 0; i < cache->cache.record_count; i++) {
		if (cache->cache.records[i].used_at != cache->cache.frame) {
			return TEXT_CACHE_WAIT;
		}
	}
	return TEXT_CACHE_FULL;
}

static text_cache_result_t
_draw(text_cache_t *cache, const char *utf8, int32_t x, int32_t y, const text_box_t *box, uint16_t depth)
{
	const text_font_t * const font = cache->text.font;
	const uint32_t first = cache->placed_count;
	uint32_t count = first;
	_pen_t pen = { .utf8 = utf8, .x = x, .y = y };
	// Where the glyphs cache->placed has no room for start: found twice, once to place them and once to draw them.
	_pen_t rest = { .utf8 = NULL };
	uint32_t point;
	uint16_t advance;
	texture_cache_entry_t *entry;

	// First every glyph is found or copied, and only then is anything drawn: all of the string is, or nothing.
	for (;;) {
		if ((count == TEXT_CACHE_PLACED_MAX) && (rest.utf8 == NULL)) {
			rest = pen;
		}
		if (!_pen_next(&pen, font, box, x, &point)) {
			break;
		}

		if (count < TEXT_CACHE_PLACED_MAX) {
			text_cache_placed_t * const placed = &cache->placed[count];

			// A frame's text is most often the one before's, so its n-th glyph is looked for first where that one's was. A
			// record that has the character has its glyph: every glyph is one size, so a record is evicted only for the
			// add that takes it, and never lies free with an old key.
			if ((placed->record != _NO_RECORD) && (cache->cache.records[placed->record].key[0] == point) &&
			    _pen_inside(&pen, font, box)) {
				entry = &cache->cache.records[placed->record];
				texture_cache_use(&cache->cache, entry);
				placed->x = (int16_t)pen.x;
				placed->y = (int16_t)pen.y;
				count++;
				pen.x += text_glyph_advance(font, (int32_t)entry->user, cache->text.spacing);
				continue;
			}
		}

		const _found_t found = _glyph_find(cache, point, _pen_inside(&pen, font, box), &entry, &advance);

		if (found == _FOUND_NO_ROOM) {
			return _no_room(cache);
		}
		if ((found == _FOUND_GLYPH) && (count < TEXT_CACHE_PLACED_MAX)) {
			cache->placed[count] = (text_cache_placed_t){ .record = (uint16_t)(entry - cache->cache.records),
			    .x = (int16_t)pen.x, .y = (int16_t)pen.y };
			count++;
		}
		pen.x += advance;
	}
	cache->placed_count = count;

	__text_run_t run;

	__text_run_begin(&run, &cache->text);
	for (uint32_t i = first; i < count; i++) {
		const text_cache_placed_t * const placed = &cache->placed[i];

		__text_run_add(&run, (vdp1_vram_t)(uintptr_t)cache->cache.records[placed->record].vram, placed->x, placed->y,
		    depth);
	}
	while ((rest.utf8 != NULL) && _pen_next(&rest, font, box, x, &point)) {
		if (_glyph_find(cache, point, _pen_inside(&rest, font, box), &entry, &advance) == _FOUND_GLYPH) {
			__text_run_add(&run, (vdp1_vram_t)(uintptr_t)entry->vram, (int16_t)rest.x, (int16_t)rest.y, depth);
		}
		rest.x += advance;
	}
	return TEXT_CACHE_DRAWN;
}

text_cache_result_t
text_cache_draw(text_cache_t *cache, const char *utf8, int16_t x, int16_t y, uint16_t depth)
{
	assert((cache != NULL) && (utf8 != NULL));

	return _draw(cache, utf8, x, y, NULL, depth);
}

text_cache_result_t
text_cache_draw_cut(text_cache_t *cache, const char *utf8, int32_t x, int32_t y, const text_box_t *box, uint16_t depth)
{
	assert((cache != NULL) && (utf8 != NULL) && (box != NULL));
	assert(__text_box_allowed(box) && "text: a box outside -770..1023");

	return _draw(cache, utf8, x, y, box, depth);
}
