/**
 *    Name:         text_cache.h
 *    Description:  Text in a font too large for VDP1 VRAM (#696): the glyphs a string draws are copied from work RAM
 *                  into a cache of a fixed number of glyphs in VDP1 VRAM when they are first drawn, the ones drawn
 *                  longest ago making room (texture_cache.h), and drawn as text.h draws them.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief Text in a font too large for VDP1 VRAM (#696): the glyphs a string draws are copied from work RAM into a cache
 * of a fixed number of glyphs in VDP1 VRAM when they are first drawn, the ones drawn longest ago making room, and drawn
 * as text.h draws them.
 *
 * text_vdp1_load() (text.h) places a whole font: right for a Latin one. A Japanese script draws from hundreds to a few
 * thousand kanji, kana and full-width characters: 128 bytes each at 16x16, so a thousand take a quarter of VDP1 VRAM
 * and 4,095 all of it. A cache holds only what the screen draws. The font stays in work RAM (in the program, or read
 * from the disc into a buffer, in low work RAM too: text_font_t.glyphs is wherever the program put it).
 *
 * ### How many glyphs
 *
 * One frame's text may use as many different glyphs as the cache holds, spaces aside (nothing is drawn for U+0020 and
 * U+3000, so they take none). A page that needs more is never drawn: text_cache_draw() draws none of it and returns
 * TEXT_CACHE_FULL. The build can refuse such a string before that, naming it: saturn_add_asset(... FORMAT strings
 * CACHE \<glyphs\>).
 *
 * The glyphs of the frame before can't be replaced, as the VDP1 may still be drawing its list. So a cache that holds a
 * page but not the page and the one before draws nothing of the new one for a frame (TEXT_CACHE_WAIT), and all of it
 * the next; one that holds the two never does. A screen of 18 x 12 characters has at most 216.
 *
 * ### Example
 * The build, for a game whose Japanese strings are ja.po:
 *
 *     saturn_string_characters(ja_characters ja.po)
 *     saturn_add_asset(game kanji.bdf FORMAT font CHARS ${ja_characters} WIDTHS CACHE 240 NAME kanji)
 *     saturn_add_asset(game ja.po FORMAT strings CHARS ${ja_characters} CACHE 240 NAME game_text)
 *
 * and the program:
 * @code{.c}
 * extern const text_font_t kanji_font;    // TEXT_FONT(kanji, KANJI, kanji_widths)
 * extern const uint16_t kanji_palette[16];
 * static texture_cache_entry_t records[240]; // KANJI_CACHE_GLYPHS
 * static text_cache_t text;
 *
 * void start(void) { // after sprite_vram_init and draw_list_init
 * 	vdp1_sync_interval_set(-1); // each list drawn whole before the next replaces it, a page's first frame takes longer
 * 	const bool placed = text_cache_init(&text, &kanji_font, kanji_palette, 0, records, 240);
 * 	assert(placed);
 * }
 *
 * void frame(const char *page) {
 * 	char lines[1024];
 * 	text_wrap(&kanji_font, 0, page, 288, lines, sizeof lines);
 * 	text_cache_frame_next(&text);
 * 	draw_list_begin(NULL);
 * 	text_cache_draw(&text, lines, 16, 16, 0);
 * 	draw_list_submit();
 * }
 * @endcode
 */

#ifndef _LAYER2D_TEXT_CACHE_H_
#define _LAYER2D_TEXT_CACHE_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include "text.h"
#include "texture_cache.h"

__BEGIN_DECLS

/// What text_cache_draw() did with a string.
typedef enum text_cache_result {
	/// The whole string is drawn.
	TEXT_CACHE_DRAWN,
	/// Nothing of it is: the glyphs of the frames before hold the room. The same string drawn again the next frame is
	/// drawn, or is TEXT_CACHE_FULL.
	TEXT_CACHE_WAIT,
	/// Nothing of it is, and no frame would: this string and the ones drawn before it in this frame use more different
	/// glyphs than the cache holds.
	TEXT_CACHE_FULL
} text_cache_result_t;

/// A font drawn from a cache. The fields are the cache's; text_cache_* is how they are used.
typedef struct text_cache {
	/** The font, its glyphs in work RAM, and where its colours are; glyph_base is unused. */
	text_vdp1_t text;
	/** The glyphs held in VDP1 VRAM, each keyed by its number in the font. */
	texture_cache_t cache;
	/** The different glyphs the current frame has used. */
	uint32_t used;
} text_cache_t;

/// Takes room in VDP1 VRAM for glyph_count glyphs of the font and for its 16 colours (sprite_vram_alloc), and writes the
/// colours there. The glyphs are written as they are drawn, by the CPU.
///
/// @param cache The cache to set.
/// @param font The font; its glyphs and tables stay in work RAM, where the cache reads them.
/// @param palette The font's 16 colours as a lookup table.
/// @param spacing Dots between two glyphs of a font with widths.
/// @param records glyph_count records in work RAM, the cache's until text_cache_deinit().
/// @param glyph_count The glyphs the cache holds, at least 1.
/// @return true, or false with nothing taken when VDP1 VRAM hasn't the room, or gives it off the 32 bytes a character
///         starts on (sprite_vram_init() with a block that isn't a multiple of 32).
///
/// ### Example
/// @code{.c}
/// extern const text_font_t font; // made with TEXT_FONT
/// extern const uint16_t palette[16];
/// static texture_cache_entry_t records[128];
/// static text_cache_t text;
/// if (!text_cache_init(&text, &font, palette, 0, records, 128)) {
/// 	// no room in VDP1 VRAM
/// }
/// @endcode
bool text_cache_init(text_cache_t *cache, const text_font_t *font, const uint16_t *palette, uint8_t spacing,
    texture_cache_entry_t *records, uint16_t glyph_count);

/// Gives the VDP1 VRAM back, once the VDP1 no longer draws a list with this text.
///
/// @param cache A cache text_cache_init() set.
///
/// ### Example
/// @code{.c}
/// extern text_cache_t text; // from text_cache_init
/// text_cache_deinit(&text);
/// @endcode
void text_cache_deinit(text_cache_t *cache);

/// Starts the next frame: called once a frame, before its first text_cache_draw().
///
/// @param cache The cache.
///
/// ### Example
/// @code{.c}
/// extern text_cache_t text; // from text_cache_init
/// text_cache_frame_next(&text);
/// @endcode
void text_cache_frame_next(text_cache_t *cache);

/// Draws the string as text_vdp1_draw() (text.h) would with the whole font loaded, spaces aside (no sprite is added for
/// them): first every glyph it uses is found in the cache or copied there, then its sprites are added. When the cache
/// can't hold them all nothing is drawn, and the glyphs it did copy stay for the next frame's try.
///
/// Its cost is a search of the font's table and of the cache for each character, and for each glyph it has to copy a
/// write of glyph_size bytes to VDP1 VRAM by the CPU, which waits while the VDP1 reads it: a new page's glyphs are all
/// copied in its first frame. The string's first 256 characters are searched once, the ones past them twice.
//? Not measured on the console. On the native, 208 characters of 645 take about half a field of the master.
///
/// @param cache The cache.
/// @param utf8 The string to draw.
/// @param x The pen's starting column.
/// @param y The pen's starting row.
/// @param depth The sprite depth every glyph is drawn at.
/// @return TEXT_CACHE_DRAWN, or why nothing was drawn.
///
/// ### Example
/// @code{.c}
/// extern text_cache_t text; // from text_cache_init
/// extern const char *page;
/// text_cache_frame_next(&text);
/// draw_list_begin(NULL);
/// if (text_cache_draw(&text, page, 16, 16, 0) == TEXT_CACHE_FULL) {
/// 	// the page has more different characters than the cache holds
/// }
/// draw_list_submit();
/// @endcode
text_cache_result_t text_cache_draw(text_cache_t *cache, const char *utf8, int16_t x, int16_t y, uint16_t depth);

__END_DECLS

#endif /* !_LAYER2D_TEXT_CACHE_H_ */
