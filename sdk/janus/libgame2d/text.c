/**
 *    Name:         text.c
 *    Description:  libgame2d's text (#46): the built-in font, Janus's dbgio one, in any colour, and a game's own
 *                  fonts (satasset's font format), all drawn by liblayer2d's text.h.
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026 (#373: the screen cuts the text glyph by glyph)
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP1 User's Manual (ST-013-R3).
 */

#include <stdlib.h>

#include <vdp.h>

#include <dbgio/dbgio-internal.h>

#include "../liblayer2d/sprite_vram.h"
#include "../liblayer2d/text.h"

#include "game2d-internal.h"

// dbgio's font is 8x8 glyphs of 1 bit a dot, one for each of 256 codes (font/default_font.c), and at 4 bits a dot
// 32 bytes each: the codes of printable ASCII are the characters'.
#define BUILTIN_GLYPH_SIDE	8
#define BUILTIN_GLYPH_SIZE	32
#define BUILTIN_GLYPHS		256
#define BUILTIN_FIRST		0x20
#define BUILTIN_LAST		0x7E
#define BUILTIN_COUNT		(BUILTIN_LAST - BUILTIN_FIRST + 1)
// The palette numbers its dots are decompressed with: the transparent code, and one colour.
#define BUILTIN_BACK		0
#define BUILTIN_INK		1

// A lookup table holds 16 words, the first of them the transparent code's (3.3, p. 31; 6.3, p. 88).
#define LUT_WORDS		(SPRITE_VRAM_LUT_SIZE / sizeof(uint16_t))

// The bytes of a run of characters on the screen handed to text_vdp1_draw at once: a choice, not a hardware fact. A
// line of the built-in font has at most 41 glyphs on the screen (320 / 8 + 1), so a run of ASCII goes in one call.
#define TEXT_RUN_BYTES		64

// A lookup table for one colour of text, and the frame whose list last used it.
typedef struct text_color {
	uint32_t lut;
	uint32_t frame;
	Color color;
	bool set;
} text_color_t;

static uint32_t _chars[BUILTIN_COUNT];
static uint16_t _char_glyphs[BUILTIN_COUNT];
static text_font_t _builtin;
static text_vdp1_t _builtin_vdp1;
static text_color_t _colors[GAME_TEXT_COLORS_MAX];

void
__game2d_text_init(void)
{
	dbgio_font_t font = __dbgio_default_font;
	uint8_t * const glyphs = malloc(BUILTIN_GLYPHS * BUILTIN_GLYPH_SIZE);

	assert((glyphs != NULL) && "initGame: no work RAM for the built-in font");
	font.fg_pal = BUILTIN_INK;
	font.bg_pal = BUILTIN_BACK;
	__dbgio_font_1bpp_4bpp_decompress(&font, glyphs);

	for (uint32_t i = 0; i < BUILTIN_COUNT; i++) {
		_chars[i] = BUILTIN_FIRST + i;
		_char_glyphs[i] = (uint16_t)i;
	}
	_builtin = (text_font_t){
		.glyphs = &glyphs[BUILTIN_FIRST * BUILTIN_GLYPH_SIZE],
		.chars = _chars,
		.char_glyphs = _char_glyphs,
		.widths = NULL,
		.glyph_count = BUILTIN_COUNT,
		.glyph_width = BUILTIN_GLYPH_SIDE,
		.glyph_height = BUILTIN_GLYPH_SIDE,
		.glyph_size = BUILTIN_GLYPH_SIZE
	};

	// text_vdp1_load takes a palette, and drawText one a colour, so only its glyphs are placed here.
	const uint32_t size = BUILTIN_COUNT * BUILTIN_GLYPH_SIZE;
	void * const vram = sprite_vram_alloc(SPRITE_VRAM_CHAR, size, NULL);

	assert((vram != NULL) && "initGame: no VDP1 VRAM for the built-in font");
	_builtin_vdp1.font = &_builtin;
	_builtin_vdp1.glyph_base = (vdp1_vram_t)(uintptr_t)vram;
	_builtin_vdp1.spacing = 0;

	for (uint32_t i = 0; i < GAME_TEXT_COLORS_MAX; i++) {
		void * const lut = sprite_vram_alloc(SPRITE_VRAM_LUT, SPRITE_VRAM_LUT_SIZE, NULL);

		assert((lut != NULL) && "initGame: no VDP1 VRAM for the text's colours");
		_colors[i].lut = (uint32_t)(uintptr_t)lut;
		_colors[i].set = false;
	}

	// After the copy the VDP1 reads the glyphs, and nothing else does.
	__game2d_load(_builtin_vdp1.glyph_base, _builtin.glyphs, size);
	free(glyphs);
	_builtin.glyphs = NULL;
}

// The lookup table of a colour, for the frame being drawn. A colour keeps its table while no other one needs it, and
// a table this frame's list already uses is never taken: the VDP1 reads it after endFrame. The tables of earlier
// frames are free to write, as the VDP1 is done with their lists (endFrame waits for it).
static uint32_t
_color_lut(Color color)
{
	text_color_t *take = NULL;

	for (uint32_t i = 0; i < GAME_TEXT_COLORS_MAX; i++) {
		text_color_t * const entry = &_colors[i];

		if (entry->set && (entry->color == color)) {
			entry->frame = __game2d.frame;
			return entry->lut;
		}
		// An empty one first, then the one used longest ago.
		if (!entry->set) {
			if ((take == NULL) || take->set) {
				take = entry;
			}
		} else if ((entry->frame != __game2d.frame) &&
		    ((take == NULL) || (take->set && (entry->frame < take->frame)))) {
			take = entry;
		}
	}
	assert((take != NULL) && "drawText: more than GAME_TEXT_COLORS_MAX colours in a frame");

	volatile uint16_t * const lut = (volatile uint16_t *)(uintptr_t)take->lut;

	lut[0] = 0;
	for (uint32_t i = 1; i < LUT_WORDS; i++) {
		lut[i] = color;
	}
	take->color = color;
	take->frame = __game2d.frame;
	take->set = true;
	return take->lut;
}

// The box of a string's glyphs, as text_vdp1_draw moves the pen: the widest line, and a glyph's height a line.
static void
_measure(const text_font_t *font, uint8_t spacing, const char *text, int *width, int *height)
{
	int line = 0;

	*width = 0;
	*height = font->glyph_height;
	while (*text != '\0') {
		uint32_t point;

		text = text_utf8_next(text, &point);
		if (point == '\n') {
			line = 0;
			*height += font->glyph_height;
			continue;
		}
		line += text_glyph_advance(font, text_glyph_get(font, point), spacing);
		if (line > *width) {
			*width = line;
		}
	}
}

// The characters of a line whose glyphs are on the screen, handed to liblayer2d's text_vdp1_draw, which makes their
// commands as it makes every other string's: the same pen, the same sprites. A longer run goes in parts.
//? text_vdp1_draw can't cut a string to the screen, so a run is walked twice, here and there: about 230 cycles a
//? character on the screen (cost.py). #379 asks liblayer2d for the cut.
typedef struct text_run {
	char bytes[TEXT_RUN_BYTES + 1];
	uint32_t length;
	int16_t x;
	int16_t y;
} text_run_t;

static void
_run_flush(const text_vdp1_t *vdp1, text_run_t *run)
{
	if (run->length == 0) {
		return;
	}
	run->bytes[run->length] = '\0';
	text_vdp1_draw(vdp1, run->bytes, run->x, run->y, GAME_DEPTH);
	run->length = 0;
}

// Draws the glyphs of the string that have a dot on the screen, and no other: a glyph past the screen would take a
// command for nothing, and one past -1024..1023 would stop the program on draw_list's assert (#373). A glyph on the
// screen has its corner within -255..319 and -255..223 (a glyph is at most 255 dots a side, text_font_t), so the
// cast to the vertices' int16_t keeps it. The pen is in 64 bits: a place minus the camera's is the difference of two
// ints, which an int doesn't hold, and a long string moves it on further.
static void
_draw(const text_vdp1_t *vdp1, const char *text, int x, int y)
{
	const text_font_t * const font = vdp1->font;
	const int64_t left = (int64_t)x - __game2d.camera.x;
	int64_t pen_x = left;
	int64_t pen_y = (int64_t)y - __game2d.camera.y;
	text_run_t run;

	run.length = 0;
	// The pen only goes right along a line and down from one line to the next, so past the bottom nothing is left
	// to draw, and past the right edge nothing more of that line.
	while ((*text != '\0') && (pen_y <= SCREEN_LAST_Y)) {
		const char * const at = text;
		uint32_t point;

		text = text_utf8_next(text, &point);
		if (point == '\n') {
			_run_flush(vdp1, &run);
			pen_x = left;
			pen_y += font->glyph_height;
			continue;
		}
		if ((pen_x > SCREEN_LAST_X) || (pen_y + font->glyph_height <= 0)) {
			continue;
		}

		if (pen_x + font->glyph_width > 0) {
			const uint32_t size = (uint32_t)(text - at);

			if (run.length + size > TEXT_RUN_BYTES) {
				_run_flush(vdp1, &run);
			}
			if (run.length == 0) {
				run.x = (int16_t)pen_x;
				run.y = (int16_t)pen_y;
			}
			for (uint32_t i = 0; i < size; i++) {
				run.bytes[run.length++] = at[i];
			}
		}
		// Without widths every glyph moves the pen by the font's whole width, the missing one too (text.h), so only
		// a font with widths needs the glyph.
		pen_x += text_glyph_advance(font, (font->widths != NULL) ? text_glyph_get(font, point) : TEXT_NO_GLYPH,
		    vdp1->spacing);
	}
	_run_flush(vdp1, &run);
}

void
drawText(const char *text, int x, int y, Color color)
{
	GAME2D_READY("drawText");
	assert((text != NULL) && "drawText: no text");
	__game2d_color_check(color);

	_builtin_vdp1.lut_base = _color_lut(color);
	_draw(&_builtin_vdp1, text, x, y);
}

int
measureText(const char *text)
{
	GAME2D_READY("measureText");
	assert((text != NULL) && "measureText: no text");

	int width;
	int height;

	_measure(&_builtin, 0, text, &width, &height);
	return width;
}

Font
loadFont(const struct text_font *font, const unsigned short *palette, int spacing)
{
	GAME2D_READY("loadFont");
	assert((font != NULL) && (palette != NULL) && "loadFont: no font or palette");
	assert((spacing >= 0) && (spacing <= UINT8_MAX) && "loadFont: a spacing outside 0..255");

	text_vdp1_t vdp1;
	const uint32_t size = (uint32_t)font->glyph_count * font->glyph_size;
	void * const glyphs = sprite_vram_alloc(SPRITE_VRAM_CHAR, size, NULL);
	void * const lut = sprite_vram_alloc(SPRITE_VRAM_LUT, SPRITE_VRAM_LUT_SIZE, NULL);

	assert((glyphs != NULL) && "loadFont: no VDP1 VRAM for the glyphs");
	assert((lut != NULL) && "loadFont: no VDP1 VRAM for the colours");
	vdp1.font = font;
	vdp1.glyph_base = (vdp1_vram_t)(uintptr_t)glyphs;
	vdp1.lut_base = (vdp1_vram_t)(uintptr_t)lut;
	vdp1.spacing = (uint8_t)spacing;
	__game2d_load(vdp1.glyph_base, font->glyphs, size);
	__game2d_load(vdp1.lut_base, palette, SPRITE_VRAM_LUT_SIZE);

	return (Font){ .font = font, .glyphs = vdp1.glyph_base, .colors = vdp1.lut_base, .spacing = vdp1.spacing };
}

void
unloadFont(Font font)
{
	const int glyphs = sprite_vram_free(SPRITE_VRAM_CHAR, (void *)(uintptr_t)font.glyphs);
	const int colors = sprite_vram_free(SPRITE_VRAM_LUT, (void *)(uintptr_t)font.colors);

	assert((glyphs == 0) && (colors == 0) && "unloadFont: not a loaded font");
	(void)glyphs;
	(void)colors;
}

void
drawTextFont(Font font, const char *text, int x, int y)
{
	GAME2D_READY("drawTextFont");
	assert((font.font != NULL) && (text != NULL) && "drawTextFont: no font or text");

	const text_vdp1_t vdp1 = {
		.font = font.font,
		.glyph_base = font.glyphs,
		.lut_base = font.colors,
		.spacing = font.spacing
	};

	_draw(&vdp1, text, x, y);
}
