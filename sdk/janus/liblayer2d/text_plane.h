/**
 *    Name:         text_plane.h
 *    Description:  Text on a VDP2 scroll screen in a font too large to load whole (#1008): the plane's tile set holds a
 *                  fixed number of the font's glyphs, a glyph is copied into it when a string first writes it, and it
 *                  gives up its place only once no cell of the plane shows it.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief Text on a VDP2 scroll screen in a font too large to load whole (#1008): the plane's tile set holds a fixed
 * number of the font's glyphs, a glyph is copied into it when a string first writes it, and it gives up its place only
 * once no cell of the plane shows it.
 *
 * text_vdp2_write() (text.h) names a font whose glyphs are all in the plane's tile set. A Japanese font's don't fit: 128
 * bytes a glyph of 16x16 dots, 80 KB for a game's 645 characters, of the 128 KB of a bank. Here the font stays in work
 * RAM and VDP2 VRAM holds as many glyphs as the program gives room for.
 *
 * What is written stays on the screen, as on any plane: nothing is drawn again each frame, and the VDP1 has no part.
 *
 * ### The plane
 *
 * A plane of 16 colours and 8x8 cells (scroll_plane.h) whose tile set the program leaves empty (tiles NULL) with
 * TEXT_PLANE_TILES() tiles: an empty one, and the glyphs' cells. A glyph's dots are a VDP1 character's as satasset writes
 * them, rows of its whole width, and they are put in the cells' order as they are copied. Its map is the text's own, of
 * sides that divide 64. A font with widths moves the pen by each glyph's width in whole cells, so half-width and
 * full-width characters of 8 and 16 dots go side by side.
 *
 * ### When things are written
 *
 * text_plane_write() and text_plane_clear() change the text to show, in work RAM; the first copies the glyphs that
 * aren't in VRAM too, over ones no cell shows, so nothing changes on the screen. text_plane_commit(), called in the
 * vertical blank, writes the pattern names of the cells that changed. The glyphs are copied during the display, so the
 * bank of the plane's characters must have timings for the CPU: it goes in plane_layer_config_t.cpu_banks.
 *
 * ### How many glyphs
 *
 * As many different ones as the plane shows at once, spaces aside. A string that needs more isn't written, not even in
 * part: text_plane_write() returns TEXT_PLANE_FULL. The glyphs on the screen can't be replaced until
 * the blank that takes them off, so a page is cleared and the next written in the same frame when the room holds both,
 * and a frame later when it holds only one (TEXT_PLANE_WAIT).
 *
 * ### Example
 * @code{.c}
 * #define ROOM 240 // the different characters a page uses, at most
 * extern const text_font_t kanji_font; // TEXT_FONT(kanji, KANJI, kanji_widths), 16x16
 * extern const uint16_t kanji_palette[16];
 * static plane_cell_t shown[64 * 32], wanted[64 * 32];
 * static text_plane_glyph_t glyphs[ROOM];
 * static const plane_t plane = { .screen = VDP2_SCRN_NBG0, .colours = PLANE_BANKS_COLOURS_16,
 * 	.tile_count = TEXT_PLANE_TILES(ROOM, 16, 16), .map = shown, .map_width = 64, .map_height = 32,
 * 	.palettes = kanji_palette, .palette_count = 1, .priority = 5, .pn_bank = VDP2_VRAM_BANK_A0,
 * 	.cg_bank = VDP2_VRAM_BANK_A1 };
 * static plane_layer_t layer;
 * static text_plane_t text;
 *
 * void start(void) {
 * 	plane_layer_config_t config = PLANE_LAYER_CONFIG_DEFAULT;
 * 	config.cpu_banks = (1 << VDP2_VRAM_BANK_A0) | (1 << VDP2_VRAM_BANK_A1);
 * 	plane_layer_set(&layer, &plane, 1, &config);
 * 	text_plane_init(&text, &layer, VDP2_SCRN_NBG0, &kanji_font, shown, wanted, glyphs, ROOM);
 * }
 *
 * // Each frame, page being the one to turn to until it is written.
 * bool turn(const char *page) {
 * 	text_plane_clear(&text, 0, 0, 64, 32);
 * 	const text_plane_result_t result = text_plane_write(&text, page, 2, 1, 0);
 * 	assert(result != TEXT_PLANE_FULL);
 * 	vdp2_sync();
 * 	vdp2_sync_wait();
 * 	text_plane_commit(&text);
 * 	return result == TEXT_PLANE_WRITTEN;
 * }
 * @endcode
 */

#ifndef _LAYER2D_TEXT_PLANE_H_
#define _LAYER2D_TEXT_PLANE_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include "scroll_plane.h"
#include "text.h"

__BEGIN_DECLS

/// The tiles of a plane with room for so many glyphs of width x height dots: plane_t.tile_count. The first one is empty,
/// for the cells without text.
#define TEXT_PLANE_TILES(glyphs, width, height)                                                            \
	(1 + ((glyphs) * ((width) / PLANE_CELL_DOTS) * ((height) / PLANE_CELL_DOTS)))

/// What text_plane_write() did with a string.
typedef enum text_plane_result {
	/// The whole string is written: text_plane_commit() shows it.
	TEXT_PLANE_WRITTEN,
	/// Nothing of it is: glyphs the screen still shows, and the text to show no longer has, hold the room. After
	/// text_plane_commit() the same string is written, or is TEXT_PLANE_FULL.
	TEXT_PLANE_WAIT,
	/// Nothing of it is, and no commit would help: this string and the text already written use more different glyphs
	/// than there is room for. A page is cleared before the next is written.
	TEXT_PLANE_FULL
} text_plane_result_t;

/// A glyph's place in the plane's tile set. The fields are the text's.
typedef struct text_plane_glyph {
	/** The character it holds, or 0. */
	uint32_t point;
	/** The last text_plane_write() that used it, by number. */
	uint32_t write;
	/** The first glyph of hash bucket number (this one's index). */
	uint16_t bucket;
	/** The next glyph in the same hash bucket. */
	uint16_t next;
	/** The cells the screen shows it in. */
	uint16_t shown;
	/** The cells the text to show has it in. */
	uint16_t wanted;
	/** How far it moves the pen, in cells. */
	uint16_t columns;
} text_plane_glyph_t;

/// The text of a plane. The fields are the text's; text_plane_* is how they are used.
typedef struct text_plane {
	/** The layer the plane is in. */
	plane_layer_t *layer;
	/** The plane's screen. */
	vdp2_scrn_t screen;
	/** Its number, 0 for NBG0. */
	uint8_t screen_index;
	/** The font, its glyphs in work RAM. */
	const text_font_t *font;
	/** The plane's map: what the screen shows. */
	plane_cell_t *shown;
	/** The text to show, which text_plane_commit() copies to the map. */
	plane_cell_t *cells;
	/** The glyphs held. */
	text_plane_glyph_t *glyphs;
	/** How many glyphs there is room for. */
	uint16_t glyph_count;
	/** The hash buckets, a power of two, less one. */
	uint16_t bucket_mask;
	/** Where the search for a glyph to replace goes on. */
	uint16_t hand;
	/** A glyph's cells across. */
	uint8_t glyph_columns;
	/** A glyph's cells down. */
	uint8_t glyph_rows;
	/** The glyph of a tile, less the empty one, is tile * this / 2^19. */
	uint32_t glyph_of_tile;
	/** The number of the current text_plane_write(). */
	uint32_t write;
	/** The rows with a cell that changed since the last commit, a bit each. */
	uint32_t rows[2];
	/** The first column with one. */
	uint16_t left;
	/** The one after the last. */
	uint16_t right;
} text_plane_t;

/// Starts the text of a plane plane_layer_set() has placed, empty.
///
/// @param text The text to set.
/// @param layer The layer, placed.
/// @param screen The plane's screen: 16 colours, 8x8 cells, a map of sides that divide 64, and at least
///        TEXT_PLANE_TILES(glyph_count, the font's width, its height) tiles, given as NULL.
/// @param font The font, its glyphs of whole cells each way; they and its tables stay in work RAM.
/// @param shown The plane's map, the one it was placed with: the text's from here on.
/// @param cells Another map as large, in work RAM.
/// @param glyphs glyph_count records in work RAM.
/// @param glyph_count The glyphs there is room for, at least 1.
///
/// ### Example
/// @code{.c}
/// extern plane_layer_t layer; // from plane_layer_set, NBG0's map shown and its tiles TEXT_PLANE_TILES(100, 16, 16)
/// extern plane_cell_t shown[64 * 32];
/// extern const text_font_t font; // made with TEXT_FONT
/// static plane_cell_t cells[64 * 32];
/// static text_plane_glyph_t glyphs[100];
/// static text_plane_t text;
/// text_plane_init(&text, &layer, VDP2_SCRN_NBG0, &font, shown, cells, glyphs, 100);
/// @endcode
void text_plane_init(text_plane_t *text, plane_layer_t *layer, vdp2_scrn_t screen, const text_font_t *font,
    plane_cell_t *shown, plane_cell_t *cells, text_plane_glyph_t *glyphs, uint16_t glyph_count);

/// Takes the text off a box of cells. The screen changes at text_plane_commit().
///
/// @param text The text.
/// @param column The box's first column.
/// @param row The box's first row.
/// @param width The box's columns; the ones past the map's are left out.
/// @param height The box's rows; the ones past the map's are left out.
///
/// ### Example
/// @code{.c}
/// extern text_plane_t text; // from text_plane_init
/// text_plane_clear(&text, 0, 20, 40, 8); // the speech box
/// @endcode
void text_plane_clear(text_plane_t *text, uint16_t column, uint16_t row, uint16_t width, uint16_t height);

/// Writes the string over what the text has in its cells, the pen starting at cell (column, row); an LF moves it back to
/// column and down a glyph's rows, and what goes off the map isn't written. A space clears its cells. A character the
/// font lacks is its TEXT_MISSING_CHARACTER, or a gap. The screen changes at text_plane_commit().
///
/// The glyphs not held are copied to VDP2 VRAM now, by the CPU. When they don't all fit nothing of the string is
/// written, and those copied stay for the next try.
//? Not measured on the console. On the native a page of 208 characters, 206 of them different and none held, takes
//? 408,000 cycles of the master, most of a field, and one that is held 100,000.
///
/// @param text The text.
/// @param utf8 The string.
/// @param column The column of the cell the pen starts at.
/// @param row The row of the cell the pen starts at.
/// @param palette The palette of the plane its cells take.
/// @return TEXT_PLANE_WRITTEN, or why nothing was written.
///
/// ### Example
/// @code{.c}
/// extern text_plane_t text; // from text_plane_init
/// extern const char *speech;
/// if (text_plane_write(&text, speech, 2, 20, 0) == TEXT_PLANE_FULL) {
/// 	// more different characters than there is room for
/// }
/// @endcode
text_plane_result_t text_plane_write(text_plane_t *text, const char *utf8, uint16_t column, uint16_t row,
    uint8_t palette);

/// Shows the text: writes the pattern names of the cells that changed. Called in the vertical blank, after
/// vdp2_sync_wait(). It starts at the top and goes faster than the screen is drawn, so what doesn't fit in the blank is
/// still written ahead of the beam; called out of the blank, a frame shows some rows of the new text and some of the one
/// before.
//? Not measured on the console. On the native a full page takes 173,000 cycles of the master for 26 rows of cells, and
//? a row of them is 13,600 of the display.
///
/// @param text The text.
///
/// ### Example
/// @code{.c}
/// extern text_plane_t text; // from text_plane_init
/// vdp2_sync();
/// vdp2_sync_wait();
/// text_plane_commit(&text);
/// @endcode
void text_plane_commit(text_plane_t *text);

__END_DECLS

#endif /* !_LAYER2D_TEXT_PLANE_H_ */
