/**
 *    Name:         text.h
 *    Description:  Text in a game's own font (#38): a UTF-8 string drawn with the glyphs satasset's font format
 *                  cuts from a sheet and its characters file, as VDP1 sprites through the draw list (#120) or
 *                  as cells of a VDP2 plane's map (#122). Strings come from the game's PO files (satasset's
 *                  strings format) or are built at run time; both go through the same decoding.
 *    Version:      0.5.1
 *    Created:      25-11-2026
 *    Modified:     29-12-2026 (0.5.1: the memories text_vdp1_load reads from, #1154);
 *                  29-12-2026 (0.5.0: text_width, #1150);
 *                  24-12-2026 (0.4.0: text_wrap, #696);
 *                  18-12-2026 (0.3.3: an example for every function, #44);
 *                  16-12-2026 (0.3.2: what text_vdp1_load leaves when it can't queue, #824);
 *                  13-12-2026 (0.3.1: a doc comment for every public name, #44);
 *                  12-12-2026 (#695: fonts from BDF and TTF/OTF files, glyphs wider than 8 dots)
 *    Author:       Sebastian Toyos
 *
 *    A font and the game's strings converted with
 *        saturn_add_asset(\<program\> font.png FORMAT font CHARS font.txt GLYPH 8x16 WIDTHS NAME font)
 *        saturn_add_asset(\<program\> en.po FORMAT strings CHARS font.txt LANGUAGES es.po NAME game_text)
 *    and one drawn in the console's language (sdk/tests/text is a whole program):
 *
 *        #include "font.h"
 *        #include "game_text.h"
 *        static const text_font_t font_desc = TEXT_FONT(font, FONT, font_widths);
 *        text_vdp1_t text;
 *        text_vdp1_load(&text, &font_desc, font_palette, 1);
 *        // after input_init() and a frame's input_update(), SMEM has been read (smpc/smem.h)
 *        const uint8_t language = game_text_console[smpc_smem_language_get()];
 *        ...
 *        draw_list_begin(NULL);
 *        text_vdp1_draw(&text, game_text[language][GAME_TEXT_STR_TITLE], 16, 16, 0);
 *        draw_list_submit();
 *
 *    The pen: a glyph's top-left dot is drawn at the pen, which then moves right by the glyph's width plus the
 *    spacing (with widths), or by the glyph's whole width (without). LF moves it back to the string's x and down
 *    a glyph's height. A character the font lacks draws the font's '?' when it has one, else nothing, and moves
 *    the pen as a glyph of the whole width would (docs/decisions.md).
 *
 *    A font from a font file (#695),
 *        saturn_add_asset(\<program\> font.ttf FORMAT font CHARS font.txt SIZE 24 WIDTHS NAME title_font)
 *        saturn_add_asset(\<program\> font.bdf FORMAT font CHARS font.txt WIDTHS NAME menu_font)
 *    is drawn the same way: its glyphs share the font's baseline, TITLE_FONT_BASELINE rows under a glyph's top, and
 *    the font's pen is TITLE_FONT_ORIGIN_X dots into the glyph, so a string drawn at x has its pen at x +
 *    TITLE_FONT_ORIGIN_X; with widths each glyph moves the pen by its advance as the file gives it (spacing 0). A
 *    glyph may be any multiple of 8 dots wide up to 248 and up to 255 high: text_vdp1_draw draws it as one sprite,
 *    and text_vdp2_write takes only a font 8 dots wide and whole cells high.
 *
 *    A font too large for VDP1 VRAM, a Japanese one's, is drawn from a cache of its glyphs (text_cache.h, #696).
 */

/**
 * @file
 * @brief Text in a game's own font (#38): a UTF-8 string drawn with the glyphs satasset's font format cuts from a sheet
 * and its characters file, as VDP1 sprites through the draw list (#120) or as cells of a VDP2 plane's map (#122).
 * Strings come from the game's PO files (satasset's strings format) or are built at run time; both go through the same
 * decoding.
 */

#ifndef _LAYER2D_TEXT_H_
#define _LAYER2D_TEXT_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include "draw_list.h"
#include "scroll_plane.h"

__BEGIN_DECLS

/// A font as satasset's font format writes it (tools/asset/satasset.c, font_emit; docs/decisions.md): 4 bits a
/// dot, rows of glyph_width dots, the left dot in the high nibble; a glyph is a VDP1 character and, when it is 8 dots
/// wide, 8 rows at a time VDP2 cells.
typedef struct text_font {
	/// glyph_count glyphs of glyph_size bytes, in the sheet's order.
	const uint8_t *glyphs;
	/// The code points ascending, none twice, and the glyph of each: glyph_count entries.
	const uint32_t *chars;
	/** The glyph index of each code point in chars, in the same order; glyph_count entries. */
	const uint16_t *char_glyphs;
	/// Each glyph's width in dots, or NULL: every glyph glyph_width wide.
	const uint8_t *widths;
	/** How many glyphs the font has, in the sheet's order. */
	uint16_t glyph_count;
	/** Every glyph's width in dots when widths is NULL; 8 dots wide is the only width text_vdp2_write takes. */
	uint8_t glyph_width;
	/** Every glyph's height in dots; up to 255. */
	uint8_t glyph_height;
	/** Each glyph's size in bytes: glyph_width/2 times glyph_height. */
	uint16_t glyph_size;
} text_font_t;

/// The text_font_t of the font satasset wrote as \<sym\>, its header included: TEXT_FONT(font, FONT, font_widths),
/// or NULL for widths.
#define TEXT_FONT(sym, SYM, widths_)                                                                       \
	{ .glyphs = (sym), .chars = sym##_chars, .char_glyphs = sym##_char_glyphs, .widths = (widths_),           \
	  .glyph_count = SYM##_GLYPHS, .glyph_width = SYM##_GLYPH_WIDTH, .glyph_height = SYM##_GLYPH_HEIGHT,     \
	  .glyph_size = SYM##_GLYPH_SIZE }

/// What text_glyph_find gives for a character the font lacks.
#define TEXT_NO_GLYPH (-1)

/// What a byte that starts no well-formed UTF-8 sequence decodes to: U+FFFD, REPLACEMENT CHARACTER (The Unicode
/// Standard, 3.9, U+FFFD substitution), which a font rarely has, so it draws the font's '?'.
#define TEXT_REPLACEMENT_CHARACTER 0xFFFD
/// The glyph a character the font lacks draws, when the font has it.
#define TEXT_MISSING_CHARACTER '?'

/// Decodes the UTF-8 sequence at s, which is not the string's end: sets *point and returns the byte after it. A
/// byte that starts no well-formed sequence (The Unicode Standard, 3.9, Table 3-7) is TEXT_REPLACEMENT_CHARACTER,
/// one byte long.
///
/// @param s The string's current byte, not the end; the sequence starts here.
/// @param point Where the decoded code point goes.
/// @return The byte after the sequence, or s + 1 for an ill-formed one.
///
/// ### Example
/// @code{.c}
/// const char *s = "hola";
/// uint32_t point;
/// s = text_utf8_next(s, &point);
/// @endcode
const char *text_utf8_next(const char *s, uint32_t *point);

/// The character's glyph, or TEXT_NO_GLYPH: one look for a character of the font's first run, those that follow its first
/// character with none missing between, and a binary search of font->chars for any other.
///
/// @param font The font whose glyphs to search.
/// @param point The character's code point.
/// @return The glyph index, or TEXT_NO_GLYPH when the font lacks it.
///
/// ### Example
/// @code{.c}
/// extern const text_font_t font; // made with TEXT_FONT
/// int32_t glyph = text_glyph_find(&font, 'A');
/// if (glyph != TEXT_NO_GLYPH) {
/// 	uint16_t pen = text_glyph_advance(&font, glyph, 1);
/// }
/// @endcode
int32_t text_glyph_find(const text_font_t *font, uint32_t point);

/// The glyph a character draws: its own, else the font's TEXT_MISSING_CHARACTER, else TEXT_NO_GLYPH (nothing
/// drawn).
///
/// @param font The font whose glyphs to search.
/// @param point The character's code point.
/// @return The glyph to draw, the font's TEXT_MISSING_CHARACTER when the font lacks point, else TEXT_NO_GLYPH.
///
/// ### Example
/// @code{.c}
/// extern const text_font_t font; // made with TEXT_FONT
/// int32_t glyph = text_glyph_get(&font, 0x3042); // U+3042
/// @endcode
int32_t text_glyph_get(const text_font_t *font, uint32_t point);

/// How far the pen moves past a glyph: its width plus spacing with widths, else the glyph's whole width.
/// TEXT_NO_GLYPH moves it as a glyph of the whole width would: glyph_width, plus spacing with widths.
///
/// @param font The font whose glyph widths to use.
/// @param glyph The glyph index, or TEXT_NO_GLYPH to advance as a whole-width glyph.
/// @param spacing Dots between two glyphs, added when the font has widths.
/// @return How far the pen moves past the glyph.
///
/// ### Example
/// @code{.c}
/// extern const text_font_t font; // made with TEXT_FONT
/// int32_t glyph = text_glyph_find(&font, 'A');
/// uint16_t pen = text_glyph_advance(&font, glyph, 1);
/// @endcode
uint16_t text_glyph_advance(const text_font_t *font, int32_t glyph, uint8_t spacing);

/// The dots the pen moves in the string's widest line, as text_vdp1_draw() moves it: the string's UTF-8, the missing
/// character and LF as there. Where a glyph added after the line would be drawn, so with widths the spacing after the
/// line's last glyph IS counted: the dots up to that glyph's right side are these minus spacing (when the line has a
/// glyph). Without widths spacing is not used. An empty string is 0.
///
/// @param font The font the string will be drawn in.
/// @param spacing Dots between two glyphs of a font with widths, as the draw will have it.
/// @param utf8 The string.
/// @return The widest line's dots.
///
/// ### Example
/// @code{.c}
/// extern const text_vdp1_t text; // from text_vdp1_load, a font with widths
/// const char *title = "OPTIONS";
/// const int32_t dots = (int32_t)text_width(text.font, text.spacing, title) - text.spacing;
/// draw_list_begin(NULL);
/// text_vdp1_draw(&text, title, (int16_t)((320 - dots) / 2), 16, 0);          // in the middle
/// text_vdp1_draw(&text, title, (int16_t)(304 - dots), 40, 0);         // its last dot in column 303
/// draw_list_submit();
/// @endcode
uint32_t text_width(const text_font_t *font, uint8_t spacing, const char *utf8);

/// A font placed in VDP1 VRAM.
typedef struct text_vdp1 {
	/** The font whose glyphs are placed in VDP1 VRAM. */
	const text_font_t *font;
	/// Glyph g's character is at glyph_base + g * glyph_size.
	vdp1_vram_t glyph_base;
	/// The font's 16 colours as a lookup table (colour mode 1): the sprite's dots are RGB words, so the font
	/// needs no colour RAM.
	vdp1_vram_t lut_base;
	/// Dots between two glyphs of a font with widths.
	uint8_t spacing;
} text_vdp1_t;

/// Places the font's glyphs and its 16-word palette in VDP1 VRAM (sprite_vram_alloc) and queues their load for
/// the next VBLANK-IN (sprite_vram_load). False, with nothing kept and nothing queued, when VRAM has no room or the
/// queue has not room for both loads (#824).
///
/// The SCU's DMA reads the font's glyphs and the palette at that VBLANK-IN (sprite_vram_load): both must be in work
/// RAM-H or on the A-bus (a cartridge), not in low work RAM nor on the B-bus, or the call asserts (#1154), and stay as
/// they are until it has passed.
///
/// @param text Where the font's VDP1 placement is stored.
/// @param font The font whose glyphs and palette to place.
/// @param palette The font's 16 colours as a lookup table.
/// @param spacing Dots between two glyphs of a font with widths.
/// @return true when VRAM and the queue had room and the load was queued.
///
/// ### Example
/// @code{.c}
/// extern const uint16_t palette[16];
/// extern const text_font_t font; // made with TEXT_FONT
/// text_vdp1_t text;
/// if (!text_vdp1_load(&text, &font, palette, 1)) {
/// 	// no room in VDP1 VRAM
/// }
/// @endcode
bool text_vdp1_load(text_vdp1_t *text, const text_font_t *font, const uint16_t *palette, uint8_t spacing);

/// Adds the string to the frame's list as one normal sprite a glyph (draw_list_sprite_add), the pen starting
/// at (x, y), every sprite at depth: colour mode 1, the transparent code not drawn, end codes off (dot 15 is a
/// colour, docs/decisions.md #129). Returns the sprites added.
///
/// @param text The font placed in VDP1 VRAM.
/// @param utf8 The string to draw.
/// @param x The pen's starting column.
/// @param y The pen's starting row.
/// @param depth The sprite depth every glyph is drawn at.
/// @return The number of sprites added.
///
/// ### Example
/// @code{.c}
/// extern const text_vdp1_t text; // from text_vdp1_load
/// draw_list_begin(NULL);
/// uint16_t sprites = text_vdp1_draw(&text, "SCORE 100", 16, 16, 0);
/// draw_list_submit();
/// @endcode
uint16_t text_vdp1_draw(const text_vdp1_t *text, const char *utf8, int16_t x, int16_t y, uint16_t depth);

/// A box of the VDP1's coordinates, its four sides' dots included: what text_vdp1_draw_cut keeps of a string. A glyph
/// with a dot in it has its corner at most 254 dots left of left or above top (glyph_width and glyph_height are at
/// most 255), so the box keeps that much inside the vertices' -1024..1023 (VDP1 User's Manual, §6.7, p. 105).
typedef struct text_box {
	/**
	 * The box's left side in VDP1 coordinates, its dot included; a glyph corner kept is at most 254 dots left of
	 * it.
	 */
	int16_t left;
	/**
	 * The box's top side in VDP1 coordinates, its dot included; a glyph corner kept is at most 254 dots above it.
	 */
	int16_t top;
	/** The box's right side in VDP1 coordinates, its dot included. */
	int16_t right;
	/** The box's bottom side in VDP1 coordinates, its dot included. */
	int16_t bottom;
} text_box_t;

/// The box's sides text_vdp1_draw_cut takes: a glyph corner it keeps is a vertex the draw list takes.
#define TEXT_BOX_MIN (-1024 + 254)
/** The largest right or bottom side a text_box_t takes, 1023, the top of VDP1's vertex range. */
#define TEXT_BOX_MAX 1023

/// As text_vdp1_draw, but only the glyphs whose glyph_width x glyph_height box has a dot in box get a sprite, the same
/// sprite text_vdp1_draw gives them; the others only move the pen. The pen is in int32_t, so the string may start and
/// run anywhere: past box's right the rest of the line is skipped to its LF, and past its bottom the rest of the
/// string. Returns the sprites added.
///
/// @param text The font placed in VDP1 VRAM.
/// @param utf8 The string to draw.
/// @param x The pen's starting column, which may be outside the box.
/// @param y The pen's starting row, which may be outside the box.
/// @param box The region whose dots a glyph must touch to get a sprite.
/// @param depth The sprite depth every kept glyph is drawn at.
/// @return The number of sprites added.
///
/// ### Example
/// @code{.c}
/// extern const text_vdp1_t text; // from text_vdp1_load
/// const text_box_t box = { 0, 0, 319, 223 }; // the screen
/// draw_list_begin(NULL);
/// uint16_t sprites = text_vdp1_draw_cut(&text, "SCORE", -8, 16, &box, 0); // a part off the left
/// draw_list_submit();
/// @endcode
uint16_t text_vdp1_draw_cut(const text_vdp1_t *text, const char *utf8, int32_t x, int32_t y, const text_box_t *box,
    uint16_t depth);

/// Breaks the string into lines no wider than width dots, as text_vdp1_draw() moves the pen: out is the string with an
/// LF where each line ends, to be drawn by any of the draws. An LF of the string's own stays where it is.
///
/// A line ends after a space, which it drops (U+0020 or U+3000), or between two characters one of which is Japanese: a
/// kana, an ideograph or a full-width or half-width form. By the Japanese rules (JIS X 4051; The Unicode Standard Annex
/// #14's classes CL, CP, EX, IS, NS, CJ and OP), no line begins with a closing mark, a comma, a full stop, a question
/// or exclamation mark, a middle dot, an iteration or prolonged sound mark or a small kana, and none ends with an
/// opening mark: the character before (or after) goes with it. A word with no place to break that is wider than a line
/// is cut where the line ends, those rules or not; so is a character wider than width, alone on its line.
///
/// @param font The font the string will be drawn in.
/// @param spacing Dots between two glyphs of a font with widths, as the draw will have it.
/// @param utf8 The string.
/// @param width The most dots a line may take, the spacing after its last glyph aside.
/// @param out Where the broken string goes, NUL included; not the string itself.
/// @param size The bytes at out: the string's own and one for every line are always enough.
/// @return true, or false when out hasn't the room: it then holds as much as fits, whole characters and a NUL.
///
/// ### Example
/// @code{.c}
/// extern const text_font_t font; // made with TEXT_FONT
/// extern const char *speech;
/// extern const text_vdp1_t text; // from text_vdp1_load
/// char lines[512];
/// text_wrap(&font, 0, speech, 288, lines, sizeof lines);
/// text_vdp1_draw(&text, lines, 16, 160, 0);
/// @endcode
bool text_wrap(const text_font_t *font, uint8_t spacing, const char *utf8, uint16_t width, char *out, size_t size);

/// Writes the string into a plane's map, one glyph a column of cells: glyph g of an 8 x 8h font (no other) is tiles
/// g * h to g * h + h - 1 of the plane's tile set, one under the other from row. The plane's tiles are the
/// font's glyphs (plane_t.tiles = font->glyphs, tile_count = glyph_count * h, 8x8 cells, 16 colours) and its
/// palette `palette`. A font with widths is drawn a whole cell a glyph all the same. The pen starts at cell
/// (column, row); cells off the map are not written. Returns the glyphs written.
///
/// @param font The font whose glyphs fill the plane's tile set.
/// @param map The plane's cell map to write into.
/// @param map_width The map's width in cells.
/// @param map_height The map's height in cells.
/// @param column The column of the cell the pen starts at.
/// @param row The row of the cell the pen starts at.
/// @param palette The palette index every cell is written with.
/// @param utf8 The string to write.
/// @return The number of glyphs written.
///
/// ### Example
/// @code{.c}
/// extern const text_font_t font; // made with TEXT_FONT, glyphs 8 dots wide
/// static plane_cell_t map[32 * 32];
/// uint16_t glyphs = text_vdp2_write(&font, map, 32, 32, 0, 0, 0, "PAUSE");
/// @endcode
uint16_t text_vdp2_write(const text_font_t *font, plane_cell_t *map, uint16_t map_width, uint16_t map_height,
    uint16_t column, uint16_t row, uint8_t palette, const char *utf8);

__END_DECLS

#endif /* !_LAYER2D_TEXT_H_ */
