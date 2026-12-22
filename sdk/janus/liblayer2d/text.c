/**
 *    Name:         text.c
 *    Description:  Text in a game's own font (#38): a UTF-8 string drawn with the glyphs satasset's font format
 *                  cuts from a sheet and its characters file, as VDP1 sprites through the draw list (#120) or
 *                  as cells of a VDP2 plane's map (#122).
 *    Version:      0.4.0
 *    Created:      25-11-2026
 *    Modified:     12-12-2026 (#695: glyphs wider than a cell go to the VDP1 only)
 *                  16-12-2026 (0.3.1: text_vdp1_load queues both its loads or neither, #824)
 *                  21-12-2026 (0.4.0: a character of the font's first run found with one look, a string's sprite
 *                  set once and its glyphs added from the one before, #929)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <string.h>

#include <cpu/intc.h>
#include <vdp.h>

#include "text.h"
#include "draw_list-internal.h"
#include "sprite_vram.h"

// The copies text_vdp1_load queues: the glyphs' and the palette's, one of the frame's list each, both under
// VDP_DMA_XFER_MAX (VDP1 VRAM is 512 KB)
#define TEXT_VDP1_LOADS 2

// The Unicode Standard 3.9, Table 3-7: UTF-8 Format of Unicode Code Points.
#define _UTF8_1BYTE_MAX        0x7F
#define _UTF8_2BYTE_FIRST_MIN  0xC2
#define _UTF8_2BYTE_FIRST_MAX  0xDF
#define _UTF8_CONT_MIN         0x80
#define _UTF8_CONT_MAX         0xBF
#define _UTF8_3BYTE_E0_FIRST   0xE0
#define _UTF8_3BYTE_E0_SECOND_MIN 0xA0
#define _UTF8_3BYTE_E0_SECOND_MAX 0xBF
#define _UTF8_3BYTE_E1_FIRST_MIN  0xE1
#define _UTF8_3BYTE_E1_FIRST_MAX  0xEC
#define _UTF8_3BYTE_E1_SECOND_MIN 0x80
#define _UTF8_3BYTE_E1_SECOND_MAX 0xBF
#define _UTF8_3BYTE_ED_FIRST   0xED
#define _UTF8_3BYTE_ED_SECOND_MIN 0x80
#define _UTF8_3BYTE_ED_SECOND_MAX 0x9F
#define _UTF8_3BYTE_EE_FIRST_MIN  0xEE
#define _UTF8_3BYTE_EE_FIRST_MAX  0xEF
#define _UTF8_3BYTE_EE_SECOND_MIN 0x80
#define _UTF8_3BYTE_EE_SECOND_MAX 0xBF
#define _UTF8_4BYTE_F0_FIRST   0xF0
#define _UTF8_4BYTE_F0_SECOND_MIN 0x90
#define _UTF8_4BYTE_F0_SECOND_MAX 0xBF
#define _UTF8_4BYTE_F1_FIRST_MIN  0xF1
#define _UTF8_4BYTE_F1_FIRST_MAX  0xF3
#define _UTF8_4BYTE_F1_SECOND_MIN 0x80
#define _UTF8_4BYTE_F1_SECOND_MAX 0xBF
#define _UTF8_4BYTE_F4_FIRST   0xF4
#define _UTF8_4BYTE_F4_SECOND_MIN 0x80
#define _UTF8_4BYTE_F4_SECOND_MAX 0x8F

// The lead byte's payload by sequence length (5, 4 and 3 bits), and a continuation byte's 6 (Table 3-7).
#define _UTF8_MASK_2BYTE       0x1F
#define _UTF8_MASK_3BYTE       0x0F
#define _UTF8_MASK_4BYTE       0x07
#define _UTF8_MASK_CONT        0x3F

#define _UTF8_SHIFT_CONT       6

// U+000A, LINE FEED: the pen moves back to the string's x and down a glyph's height (text.h).
#define _TEXT_LF 0x0A

// A row of the Table 3-7 lead-byte ranges: first and last lead byte, sequence length, and the second byte's
// range. The second byte is checked against this range; the rest (length - 2 of them) are 80..BF.
typedef struct _utf8_row {
	uint8_t first;
	uint8_t last;
	uint8_t length;
	uint8_t second_min;
	uint8_t second_max;
} _utf8_row_t;

// The rows of Table 3-7, in the order the lead bytes appear.
static const _utf8_row_t _utf8_rows[] = {
	{ _UTF8_2BYTE_FIRST_MIN, _UTF8_2BYTE_FIRST_MAX, 2, _UTF8_CONT_MIN, _UTF8_CONT_MAX },
	{ _UTF8_3BYTE_E0_FIRST, _UTF8_3BYTE_E0_FIRST, 3, _UTF8_3BYTE_E0_SECOND_MIN, _UTF8_3BYTE_E0_SECOND_MAX },
	{ _UTF8_3BYTE_E1_FIRST_MIN, _UTF8_3BYTE_E1_FIRST_MAX, 3, _UTF8_3BYTE_E1_SECOND_MIN, _UTF8_3BYTE_E1_SECOND_MAX },
	{ _UTF8_3BYTE_ED_FIRST, _UTF8_3BYTE_ED_FIRST, 3, _UTF8_3BYTE_ED_SECOND_MIN, _UTF8_3BYTE_ED_SECOND_MAX },
	{ _UTF8_3BYTE_EE_FIRST_MIN, _UTF8_3BYTE_EE_FIRST_MAX, 3, _UTF8_3BYTE_EE_SECOND_MIN, _UTF8_3BYTE_EE_SECOND_MAX },
	{ _UTF8_4BYTE_F0_FIRST, _UTF8_4BYTE_F0_FIRST, 4, _UTF8_4BYTE_F0_SECOND_MIN, _UTF8_4BYTE_F0_SECOND_MAX },
	{ _UTF8_4BYTE_F1_FIRST_MIN, _UTF8_4BYTE_F1_FIRST_MAX, 4, _UTF8_4BYTE_F1_SECOND_MIN, _UTF8_4BYTE_F1_SECOND_MAX },
	{ _UTF8_4BYTE_F4_FIRST, _UTF8_4BYTE_F4_FIRST, 4, _UTF8_4BYTE_F4_SECOND_MIN, _UTF8_4BYTE_F4_SECOND_MAX },
};

// The sequence at s, whose lead byte isn't a character of its own.
static const char * __noinline
_utf8_sequence(const char *s, uint32_t *point)
{
	const unsigned char *u8 = (const unsigned char *)s;
	const unsigned char b0 = u8[0];

	// Find the row matching the lead byte.
	const _utf8_row_t *row = NULL;
	for (size_t i = 0; i < sizeof(_utf8_rows) / sizeof(_utf8_rows[0]); i++) {
		if (b0 >= _utf8_rows[i].first && b0 <= _utf8_rows[i].last) {
			row = &_utf8_rows[i];
			break;
		}
	}
	if (!row) {
		*point = TEXT_REPLACEMENT_CHARACTER;
		return s + 1;
	}

	// The string's NUL is not a continuation byte, so a sequence cut by the end is ill-formed.
	// Check only the bytes this sequence actually needs (row->length - 1 of them after the lead).
	for (int i = 1; i < row->length; i++) {
		if (u8[i] == 0) {
			*point = TEXT_REPLACEMENT_CHARACTER;
			return s + 1;
		}
	}

	// Check the second byte.
	const unsigned char b1 = u8[1];
	if (b1 < row->second_min || b1 > row->second_max) {
		*point = TEXT_REPLACEMENT_CHARACTER;
		return s + 1;
	}

	// Check remaining continuation bytes.
	for (int i = 2; i < row->length; i++) {
		const unsigned char b = u8[i];
		if (b < _UTF8_CONT_MIN || b > _UTF8_CONT_MAX) {
			*point = TEXT_REPLACEMENT_CHARACTER;
			return s + 1;
		}
	}

	// Build the code point from the lead byte's payload and 6 bits from each continuation.
	uint32_t mask;
	if (row->length == 2) {
		mask = _UTF8_MASK_2BYTE;
	} else if (row->length == 3) {
		mask = _UTF8_MASK_3BYTE;
	} else {
		mask = _UTF8_MASK_4BYTE;
	}

	*point = ((uint32_t)(b0 & mask) << (_UTF8_SHIFT_CONT * (row->length - 1)));
	for (int i = 1; i < row->length; i++) {
		*point |= ((uint32_t)(u8[i] & _UTF8_MASK_CONT) << (_UTF8_SHIFT_CONT * (row->length - 1 - i)));
	}
	return s + row->length;
}

// The commonest character, of one byte (0000 0000-0000 007F), in line, and the rest in a call of their own: what they
// need saved costs an ASCII string nothing (#929).
static inline const char * __always_inline
_next(const char *s, uint32_t *point)
{
	const unsigned char b0 = (unsigned char)*s;

	if (b0 <= _UTF8_1BYTE_MAX) {
		*point = b0;
		return s + 1;
	}
	return _utf8_sequence(s, point);
}

const char *
text_utf8_next(const char *s, uint32_t *point)
{
	assert((s != NULL) && (point != NULL));

	return _next(s, point);
}

// A character by halves, wherever it is in the font.
static int32_t __noinline
_glyph_search(const text_font_t *font, uint32_t point)
{
	int32_t lo = 0;
	int32_t hi = (int32_t)font->glyph_count - 1;

	while (lo <= hi) {
		const int32_t mid = lo + (hi - lo) / 2;
		const uint32_t c = font->chars[mid];
		if (c == point) {
			return font->char_glyphs[mid];
		}
		if (c < point) {
			lo = mid + 1;
		} else {
			hi = mid - 1;
		}
	}
	return TEXT_NO_GLYPH;
}

// The characters ascend and none is twice (text.h), so those that follow the first with none missing between, 20H to
// 7EH in a font of ASCII, are each as far into the table as from the first: one look finds them (#929), and any other
// is searched for.
static inline int32_t __always_inline
_glyph_find(const text_font_t *font, uint32_t point)
{
	const uint32_t count = font->glyph_count;

	if (count != 0) {
		const uint32_t at = point - font->chars[0];

		if ((at < count) && (font->chars[at] == point)) {
			return font->char_glyphs[at];
		}
	}
	return _glyph_search(font, point);
}

static inline int32_t __always_inline
_glyph_get(const text_font_t *font, uint32_t point)
{
	const int32_t g = _glyph_find(font, point);

	return (g != TEXT_NO_GLYPH) ? g : text_glyph_find(font, TEXT_MISSING_CHARACTER);
}

int32_t
text_glyph_find(const text_font_t *font, uint32_t point)
{
	assert(font != NULL);

	return _glyph_find(font, point);
}

int32_t
text_glyph_get(const text_font_t *font, uint32_t point)
{
	assert(font != NULL);

	return _glyph_get(font, point);
}

uint16_t
text_glyph_advance(const text_font_t *font, int32_t glyph, uint8_t spacing)
{
	assert(font != NULL);

	if (font->widths == NULL) {
		return font->glyph_width;
	}

	const uint8_t w = (glyph == TEXT_NO_GLYPH) ? font->glyph_width : font->widths[glyph];
	return (uint16_t)(w + spacing);
}

bool
text_vdp1_load(text_vdp1_t *text, const text_font_t *font, const uint16_t *palette, uint8_t spacing)
{
	assert((text != NULL) && (font != NULL) && (palette != NULL));

	const uint32_t glyph_size = (uint32_t)font->glyph_count * (uint32_t)font->glyph_size;
	void *glyphs = sprite_vram_alloc(SPRITE_VRAM_CHAR, glyph_size, NULL);
	if (glyphs == NULL) {
		return false;
	}

	void *lut = sprite_vram_alloc(SPRITE_VRAM_LUT, SPRITE_VRAM_LUT_SIZE, NULL);
	if (lut == NULL) {
		sprite_vram_free(SPRITE_VRAM_CHAR, glyphs);
		return false;
	}

	// Both loads or neither (#824): a queued copy can't be taken back, and the glyphs' one, left behind a refused
	// palette, ran into a block already freed. The room for both is asked with interrupts masked until both are in, so
	// no handler takes it meanwhile
	const uint32_t sr_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(15);
	const bool queued = ((vdp_dma_capacity_get() - vdp_dma_count_get()) >= TEXT_VDP1_LOADS) &&
	    sprite_vram_load(glyphs, font->glyphs, glyph_size) &&
	    sprite_vram_load(lut, palette, SPRITE_VRAM_LUT_SIZE);
	cpu_intc_mask_set(sr_mask);

	if (!queued) {
		sprite_vram_free(SPRITE_VRAM_CHAR, glyphs);
		sprite_vram_free(SPRITE_VRAM_LUT, lut);
		return false;
	}

	text->font = font;
	text->spacing = spacing;
	text->glyph_base = (vdp1_vram_t)(uintptr_t)glyphs;
	text->lut_base = (vdp1_vram_t)(uintptr_t)lut;
	return true;
}

// A string's glyphs as sprites: what they all share, and whether the last one was added, so the next is that one again
// with its own corner and character (__draw_list_sprite_again).
typedef struct _run {
	draw_list_sprite_t sprite;
	draw_list_again_t again;
	bool added;
} _run_t;

static void
_run_begin(_run_t *run, const text_vdp1_t *text)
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
_run_add(_run_t *run, vdp1_vram_t char_base, int16_t x, int16_t y, uint16_t depth)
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

uint16_t
text_vdp1_draw(const text_vdp1_t *text, const char *utf8, int16_t x, int16_t y, uint16_t depth)
{
	assert((text != NULL) && (utf8 != NULL));

	const text_font_t *font = text->font;
	int16_t px = x;
	int16_t py = y;
	uint16_t count = 0;
	_run_t run;

	_run_begin(&run, text);

	while (*utf8 != '\0') {
		uint32_t point;
		utf8 = _next(utf8, &point);

		if (point == _TEXT_LF) {
			px = x;
			py += font->glyph_height;
			continue;
		}

		const int32_t g = _glyph_get(font, point);
		if (g != TEXT_NO_GLYPH) {
			_run_add(&run, text->glyph_base + (vdp1_vram_t)g * (vdp1_vram_t)font->glyph_size, px, py, depth);
			count++;
		}
		px += (int16_t)text_glyph_advance(font, g, text->spacing);
	}
	return count;
}

// The byte after the line the string is in: its LF, or its end. A byte 0AH is always an LF: a lead byte up to 7FH is
// its own character, and a continuation byte is 80H..BFH (Table 3-7), so no sequence text_utf8_next takes holds one.
static const char *
_line_end(const char *utf8)
{
	while ((*utf8 != '\0') && (*utf8 != _TEXT_LF)) {
		utf8++;
	}
	return utf8;
}

uint16_t
text_vdp1_draw_cut(const text_vdp1_t *text, const char *utf8, int32_t x, int32_t y, const text_box_t *box,
    uint16_t depth)
{
	assert((text != NULL) && (utf8 != NULL) && (box != NULL));
	assert((box->left >= TEXT_BOX_MIN) && (box->top >= TEXT_BOX_MIN) && (box->right <= TEXT_BOX_MAX) &&
	    (box->bottom <= TEXT_BOX_MAX) && "text: a box outside -770..1023");

	const text_font_t *font = text->font;
	// A glyph's sprite has a dot in the box when its corner is past these and not past right and bottom.
	const int32_t left = (int32_t)box->left - font->glyph_width;
	const int32_t top = (int32_t)box->top - font->glyph_height;
	int32_t px = x;
	int32_t py = y;
	uint16_t count = 0;
	_run_t run;

	_run_begin(&run, text);

	// The pen goes right along a line and down from one line to the next: past the bottom nothing is left to draw,
	// and past the right side or above the top nothing of that line.
	while ((*utf8 != '\0') && (py <= box->bottom)) {
		if ((px > box->right) || (py <= top)) {
			utf8 = _line_end(utf8);
			if (*utf8 == '\0') {
				break;
			}
		}

		uint32_t point;

		utf8 = _next(utf8, &point);
		if (point == _TEXT_LF) {
			px = x;
			py += font->glyph_height;
			continue;
		}

		// Without widths every glyph moves the pen by the font's whole width, the missing one too, so only a glyph
		// drawn or a font with widths needs the search.
		int32_t g = TEXT_NO_GLYPH;

		if (px > left) {
			g = _glyph_get(font, point);
			if (g != TEXT_NO_GLYPH) {
				_run_add(&run, text->glyph_base + (vdp1_vram_t)g * (vdp1_vram_t)font->glyph_size, (int16_t)px,
				    (int16_t)py, depth);
				count++;
			}
		} else if (font->widths != NULL) {
			g = _glyph_get(font, point);
		}
		px += text_glyph_advance(font, g, text->spacing);
	}
	return count;
}

uint16_t
text_vdp2_write(const text_font_t *font, plane_cell_t *map, uint16_t map_width, uint16_t map_height,
    uint16_t column, uint16_t row, uint8_t palette, const char *utf8)
{
	assert((font != NULL) && (map != NULL) && (utf8 != NULL));
	// A glyph is VDP2 cells only when it is a cell wide and whole cells high (text.h, #695): a wider one's rows are a
	// VDP1 character's, not a VDP2 2x2 character's cells.
	assert((font->glyph_width == PLANE_CELL_DOTS) && ((font->glyph_height % PLANE_CELL_DOTS) == 0) &&
	    "text: text_vdp2_write takes a font 8 dots wide and whole cells high");

	const uint16_t h = font->glyph_height / PLANE_CELL_DOTS;
	uint16_t c = column;
	uint16_t r = row;
	uint16_t count = 0;

	while (*utf8 != '\0') {
		uint32_t point;
		utf8 = _next(utf8, &point);

		if (point == _TEXT_LF) {
			c = column;
			r += h;
			continue;
		}

		const int32_t g = _glyph_get(font, point);
		if (g != TEXT_NO_GLYPH && c < map_width && (uint32_t)r + h <= map_height) {
			for (uint16_t k = 0; k < h; k++) {
				map[(uint32_t)(r + k) * map_width + c] = PLANE_CELL((uint16_t)(g * h + k), palette, 0);
			}
			count++;
		}
		c += 1;
	}
	return count;
}
