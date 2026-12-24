/**
 *    Name:         text_plane.c
 *    Description:  Text on a VDP2 scroll screen in a font too large to load whole (#1008): text_plane.h's, over
 *                  scroll_plane.h's planes.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A glyph's place is given to another only when no cell has it, neither of the map the screen shows nor of the text
 *    to show: each place counts both. A glyph is written over by text_plane_write() alone, and text_plane_commit() has
 *    by then written the pattern names of every cell it stopped counting, so the VDP2 has nothing that names it.
 */

#include <assert.h>
#include <string.h>

#include <vdp2/vram.h>

#include "text_plane.h"

#define NONE 0xFFFF
// The characters that draw nothing: the space and the ideographic space.
#define _SPACE 0x20
#define _IDEOGRAPHIC_SPACE 0x3000
// U+000A, LINE FEED.
#define _LINE_FEED 0x0A

// A cell of 16 colours: 8 rows of 8 dots, 4 bits each (Table 4.1, p. 53), so a row is a 32-bit word.
#define _CELL_WORDS 8
#define _CELL_BYTES (_CELL_WORDS * 4)
// The empty tile, and the cells without text.
#define _TILE_EMPTY 0
#define _CELL_EMPTY PLANE_CELL(_TILE_EMPTY, 0, 0)

// glyph_of_tile's: n / cells is n * (2^19 / cells, rounded up) / 2^19 for every n under 2^19 / cells, and a bank holds
// 4,096 cells, so for glyphs of up to 128 of them. The SH-2 multiplies in a few cycles, and divides in some 40.
#define _GLYPH_SHIFT 19
#define _GLYPH_CELLS_MAX 128

#define _ROW_BITS 32
// Up to it one-word pattern names have the map's palettes, whose number's bits 6-4 are the whole plane's (Figure 4.10).
#define _PALETTES_ONE_WORD 16

static inline uint32_t
_bucket(const text_plane_t *text, uint32_t point)
{
	return (point ^ (point >> 6)) & text->bucket_mask;
}

// The place that holds a character's glyph, or NULL.
static text_plane_glyph_t *
_find(const text_plane_t *text, uint32_t point)
{
	uint16_t i = text->glyphs[_bucket(text, point)].bucket;

	while (i != NONE) {
		text_plane_glyph_t * const glyph = &text->glyphs[i];

		if (glyph->point == point) {
			return glyph;
		}
		i = glyph->next;
	}
	return NULL;
}

// Copies glyph number of the font into a place, from rows of its whole width to its cells, left to right and down.
static void
_copy(const text_plane_t *text, uint32_t place, uint32_t number)
{
	const text_font_t * const font = text->font;
	const uint32_t columns = text->glyph_columns;
	const uint32_t *from = (const uint32_t *)&font->glyphs[number * font->glyph_size];
	volatile uint32_t *to = (volatile uint32_t *)(uintptr_t)(plane_vram_get(text->layer, text->screen) +
	    (TEXT_PLANE_TILES(place, font->glyph_width, font->glyph_height) * _CELL_BYTES));

	for (uint32_t row = 0; row < text->glyph_rows; row++) {
		for (uint32_t column = 0; column < columns; column++) {
			for (uint32_t i = 0; i < _CELL_WORDS; i++) {
				*to++ = from[column + (i * columns)];
			}
		}
		from += columns * _CELL_WORDS;
	}
}

// How far a glyph moves the pen, in whole cells.
static uint16_t
_columns(const text_plane_t *text, int32_t number)
{
	return (uint16_t)((text_glyph_advance(text->font, number, 0) + PLANE_CELL_DOTS - 1) / PLANE_CELL_DOTS);
}

// Gives a character's glyph the place of one no cell has and this write hasn't used, the least recently given one
// first; NULL when there is none.
static text_plane_glyph_t *
_place(text_plane_t *text, uint32_t point, uint32_t number)
{
	for (uint32_t n = 0; n < text->glyph_count; n++) {
		const uint16_t i = text->hand;
		text_plane_glyph_t * const glyph = &text->glyphs[i];

		text->hand = (uint16_t)(((i + 1U) == text->glyph_count) ? 0 : (i + 1U));
		if ((glyph->shown != 0) || (glyph->wanted != 0) || (glyph->write == text->write)) {
			continue;
		}
		if (glyph->point != 0) {
			uint16_t *link = &text->glyphs[_bucket(text, glyph->point)].bucket;

			while (*link != i) {
				link = &text->glyphs[*link].next;
			}
			*link = glyph->next;
		}

		text_plane_glyph_t * const first = &text->glyphs[_bucket(text, point)];

		glyph->point = point;
		glyph->columns = _columns(text, (int32_t)number);
		glyph->next = first->bucket;
		first->bucket = i;
		_copy(text, i, number);
		return glyph;
	}
	return NULL;
}

// What a character is, and how far it moves the pen in cells.
typedef enum _found {
	// Empty cells.
	_FOUND_NOTHING,
	// A glyph that is held.
	_FOUND_GLYPH,
	// A glyph there is no place for.
	_FOUND_NO_ROOM
} _found_t;

static _found_t
_get(text_plane_t *text, uint32_t point, text_plane_glyph_t **found, uint16_t *columns)
{
	if ((point == _SPACE) || (point == _IDEOGRAPHIC_SPACE)) {
		*columns = _columns(text, text_glyph_get(text->font, point));
		return _FOUND_NOTHING;
	}

	text_plane_glyph_t *glyph = _find(text, point);

	if (glyph == NULL) {
		int32_t number = text_glyph_find(text->font, point);

		if (number == TEXT_NO_GLYPH) {
			point = TEXT_MISSING_CHARACTER;
			number = text_glyph_find(text->font, point);
			if (number == TEXT_NO_GLYPH) {
				*columns = _columns(text, number);
				return _FOUND_NOTHING;
			}
			glyph = _find(text, point);
		}
		if (glyph == NULL) {
			glyph = _place(text, point, (uint32_t)number);
			if (glyph == NULL) {
				return _FOUND_NO_ROOM;
			}
		}
	}
	*found = glyph;
	*columns = glyph->columns;
	return _FOUND_GLYPH;
}

// The place whose glyph a cell shows, or NULL.
static inline text_plane_glyph_t *
_glyph_of(const text_plane_t *text, plane_cell_t cell)
{
	const uint32_t tile = PLANE_CELL_TILE(cell);

	return (tile == _TILE_EMPTY) ? NULL : &text->glyphs[((tile - 1) * text->glyph_of_tile) >> _GLYPH_SHIFT];
}

static void
_cell_set(text_plane_t *text, uint32_t column, uint32_t row, plane_cell_t cell)
{
	const plane_t * const plane = text->layer->nbg[text->screen_index].plane;

	if ((column >= plane->map_width) || (row >= plane->map_height)) {
		return;
	}

	plane_cell_t * const at = &text->cells[(row * plane->map_width) + column];

	if (*at == cell) {
		return;
	}

	text_plane_glyph_t * const before = _glyph_of(text, *at);
	text_plane_glyph_t * const after = _glyph_of(text, cell);

	if (before != NULL) {
		before->wanted--;
	}
	if (after != NULL) {
		after->wanted++;
	}
	*at = cell;
	text->rows[row / _ROW_BITS] |= 1U << (row % _ROW_BITS);
	if (column < text->left) {
		text->left = (uint16_t)column;
	}
	if (column >= text->right) {
		text->right = (uint16_t)(column + 1);
	}
}

static void
_unchanged(text_plane_t *text)
{
	text->rows[0] = 0;
	text->rows[1] = 0;
	text->left = PLANE_PAGE_CELLS;
	text->right = 0;
}

void
text_plane_init(text_plane_t *text, plane_layer_t *layer, vdp2_scrn_t screen, const text_font_t *font,
    plane_cell_t *shown, plane_cell_t *cells, text_plane_glyph_t *glyphs, uint16_t glyph_count)
{
	assert((text != NULL) && (layer != NULL) && (font != NULL) && (shown != NULL) && (cells != NULL) &&
	    (glyphs != NULL) && (glyph_count > 0) && (glyph_count < NONE));

	uint32_t index = 0;

	while ((index < PLANE_SCREENS) && ((layer->nbg[index].plane == NULL) || (layer->nbg[index].plane->screen != screen))) {
		index++;
	}
	assert((index < PLANE_SCREENS) && "text_plane: no plane on that screen");

	const plane_t * const plane = layer->nbg[index].plane;
	const uint32_t glyph_cells = (uint32_t)(font->glyph_width / PLANE_CELL_DOTS) * (font->glyph_height / PLANE_CELL_DOTS);

	assert(!plane->bitmap && !plane->big && (plane->colours == PLANE_BANKS_COLOURS_16) &&
	    "text_plane: a plane that isn't 8x8 cells of 16 colours");
	assert((plane->map == shown) && ((PLANE_PAGE_CELLS % plane->map_width) == 0) &&
	    ((PLANE_PAGE_CELLS % plane->map_height) == 0) &&
	    "text_plane: a map that isn't the plane's, or whose sides don't divide 64");
	assert(((font->glyph_width % PLANE_CELL_DOTS) == 0) && ((font->glyph_height % PLANE_CELL_DOTS) == 0) &&
	    (glyph_cells > 0) && (glyph_cells <= _GLYPH_CELLS_MAX) && "text_plane: a font whose glyphs aren't whole cells");
	assert((plane->tile_count >= TEXT_PLANE_TILES((uint32_t)glyph_count, font->glyph_width, font->glyph_height)) &&
	    "text_plane: fewer tiles in the plane than TEXT_PLANE_TILES");
	assert((((uintptr_t)font->glyphs % sizeof(uint32_t)) == 0) && "text_plane: a font that isn't on 4 bytes");

	*text = (text_plane_t){
		.layer = layer,
		.screen = screen,
		.screen_index = (uint8_t)index,
		.font = font,
		.shown = shown,
		.cells = cells,
		.glyphs = glyphs,
		.glyph_count = glyph_count,
		.glyph_columns = (uint8_t)(font->glyph_width / PLANE_CELL_DOTS),
		.glyph_rows = (uint8_t)(font->glyph_height / PLANE_CELL_DOTS),
		.glyph_of_tile = ((1U << _GLYPH_SHIFT) + glyph_cells - 1) / glyph_cells
	};

	// As many buckets as the largest power of two no larger than the count, so under two glyphs a bucket.
	uint32_t buckets = 1;

	while ((buckets * 2) <= glyph_count) {
		buckets *= 2;
	}
	text->bucket_mask = (uint16_t)(buckets - 1);
	for (uint32_t i = 0; i < glyph_count; i++) {
		glyphs[i] = (text_plane_glyph_t){ .bucket = NONE, .next = NONE };
	}
	for (uint32_t i = 0; i < ((uint32_t)plane->map_width * plane->map_height); i++) {
		shown[i] = _CELL_EMPTY;
		cells[i] = _CELL_EMPTY;
	}
	_unchanged(text);
	plane_map_update(layer, screen, 0, 0, plane->map_width, plane->map_height);

	// The empty tile, whatever the plane was placed with.
	volatile uint32_t * const empty = (volatile uint32_t *)(uintptr_t)plane_vram_get(layer, screen);

	for (uint32_t i = 0; i < _CELL_WORDS; i++) {
		empty[i] = 0;
	}
}

void
text_plane_clear(text_plane_t *text, uint16_t column, uint16_t row, uint16_t width, uint16_t height)
{
	assert(text != NULL);

	const plane_t * const plane = text->layer->nbg[text->screen_index].plane;
	const uint32_t right = ((uint32_t)column + width < plane->map_width) ? (uint32_t)column + width : plane->map_width;
	const uint32_t bottom = ((uint32_t)row + height < plane->map_height) ? (uint32_t)row + height : plane->map_height;

	for (uint32_t y = row; y < bottom; y++) {
		const plane_cell_t * const cells = &text->cells[y * plane->map_width];

		for (uint32_t x = column; x < right; x++) {
			if (cells[x] != _CELL_EMPTY) {
				_cell_set(text, x, y, _CELL_EMPTY);
			}
		}
	}
}

// Why there is no place: whether every glyph held is the text's or this string's, or some are only the screen's.
static text_plane_result_t
_no_room(const text_plane_t *text)
{
	for (uint32_t i = 0; i < text->glyph_count; i++) {
		if ((text->glyphs[i].wanted == 0) && (text->glyphs[i].write != text->write)) {
			return TEXT_PLANE_WAIT;
		}
	}
	return TEXT_PLANE_FULL;
}

text_plane_result_t
text_plane_write(text_plane_t *text, const char *utf8, uint16_t column, uint16_t row, uint8_t palette)
{
	assert((text != NULL) && (utf8 != NULL));

	const plane_state_t * const state = &text->layer->nbg[text->screen_index];
	const plane_t * const plane = state->plane;

	assert((palette < plane->palette_count) && (state->two_words || (palette < _PALETTES_ONE_WORD)) &&
	    "text_plane: a palette the plane's names can't have");

	text->write++;

	// First every glyph gets its place, and only then does a cell change: all of the string is written, or nothing.
	for (int pass = 0; pass < 2; pass++) {
		const char *next = utf8;
		uint32_t x = column;
		uint32_t y = row;

		while ((*next != '\0') && (y < plane->map_height)) {
			uint32_t point;
			uint16_t columns;
			text_plane_glyph_t *glyph = NULL;

			next = text_utf8_next(next, &point);
			if (point == _LINE_FEED) {
				x = column;
				y += text->glyph_rows;
				continue;
			}
			// Past the map's right side nothing more of the line is written.
			if (x >= plane->map_width) {
				continue;
			}
			if (_get(text, point, &glyph, &columns) == _FOUND_NO_ROOM) {
				return _no_room(text);
			}
			if (pass == 0) {
				if (glyph != NULL) {
					glyph->write = text->write;
				}
			} else {
				uint32_t tile = (glyph != NULL) ? TEXT_PLANE_TILES((uint32_t)(glyph - text->glyphs),
				    text->font->glyph_width, text->font->glyph_height) : _TILE_EMPTY;

				for (uint32_t i = 0; i < text->glyph_rows; i++) {
					for (uint32_t j = 0; j < columns; j++) {
						_cell_set(text, x + j, y + i, (glyph != NULL) ? PLANE_CELL(tile + j, palette, 0) : _CELL_EMPTY);
					}
					tile += text->glyph_columns;
				}
			}
			x += columns;
		}
	}
	return TEXT_PLANE_WRITTEN;
}

void
text_plane_commit(text_plane_t *text)
{
	assert(text != NULL);

	const plane_t * const plane = text->layer->nbg[text->screen_index].plane;

	if (text->right == 0) {
		return;
	}

	for (uint32_t row = 0; row < plane->map_height; row++) {
		if ((text->rows[row / _ROW_BITS] & (1U << (row % _ROW_BITS))) == 0) {
			continue;
		}

		plane_cell_t * const shown = &text->shown[row * plane->map_width];
		const plane_cell_t * const cells = &text->cells[row * plane->map_width];
		uint32_t left = PLANE_PAGE_CELLS;
		uint32_t right = 0;

		for (uint32_t x = text->left; x < text->right; x++) {
			const plane_cell_t before = shown[x];
			const plane_cell_t after = cells[x];

			if (before == after) {
				continue;
			}

			text_plane_glyph_t * const old = _glyph_of(text, before);
			text_plane_glyph_t * const new = _glyph_of(text, after);

			if (old != NULL) {
				old->shown--;
			}
			if (new != NULL) {
				new->shown++;
			}
			shown[x] = after;
			if (right == 0) {
				left = x;
			}
			right = x + 1;
		}
		if (right != 0) {
			plane_map_update(text->layer, text->screen, (uint16_t)left, (uint16_t)row, (uint16_t)(right - left), 1);
		}
	}
	_unchanged(text);
}
