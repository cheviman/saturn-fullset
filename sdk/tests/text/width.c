/**
 *    Name:         width.c
 *    Description:  liblayer2d's text_width (#1150) against text_vdp1_draw: for each line of a case's string, the
 *                  string up to that line's end is drawn with a glyph after it, and the glyph's command table says
 *                  where the pen was. The farthest of them from the string's x is what text_width must give.
 *                  width.py reads both from VDP2 VRAM.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <string.h>

#include <janus.h>
#include <sprite_vram.h>
#include <draw_list.h>
#include <text.h>
#include "font.h"

// The dots between two glyphs of a font with widths: more than one, so a spacing counted once too few or too many
// shows.
#define WIDTH_SPACING 3

// The results: longwords in VDP2 VRAM's bank A1, which this program doesn't use: MAGIC (written last), the cases, and
// two a case, where the draw put the glyph after the string and what text_width gave. width.py has the same places.
#define RESULTS ((volatile uint32_t *)VDP2_VRAM_ADDR(1, 0x00000))
#define RESULTS_MAGIC 0x57494454UL	// "WIDT"
#define RESULTS_HEAD 2
#define RESULTS_A_CASE 2

// What the control disc changes: the glyph after the string a dot right of where it is, so every case differs.
#ifndef WIDTH_SHIFT
#define WIDTH_SHIFT 0
#endif

// A command table's vertex A x, CMDXA (VDP1 User's Manual ST-013-R3, Table 6.1, p. 94).
#define CMDT_SIZE sizeof(vdp1_cmdt_t)
#define CMDT_XA 0x0C

// The string's x: left enough that the longest case stays inside the vertices' -1024..1023.
#define PEN_X (-500)
// The glyph drawn after the string: in every font here.
#define AFTER '!'
// The longest case's bytes, the glyph after it and the NUL.
#define STRING_MAX 128

// A font without '?': the sheet's characters before it, 20H to 3EH, AFTER among them.
#define GLYPHS_BEFORE_QUESTION ('?' - ' ')

// Which font a case draws with: the font's widths, every glyph its whole width, or widths and no '?'.
#define FONT_WIDTHS 0
#define FONT_FIXED 1
#define FONT_NO_QUESTION 2
#define FONTS 3

typedef struct width_case {
	uint8_t font;
	const char *string;
} width_case_t;

static const width_case_t _cases[] = {
	{ FONT_WIDTHS, "Will it fit? il.,!" },
	{ FONT_FIXED, "Will it fit? il.,!" },
	// The widest line first, in the middle and last; an empty line and a trailing LF.
	{ FONT_WIDTHS, "THE WIDEST LINE\nab\ncd" },
	{ FONT_WIDTHS, "ab\nTHE WIDEST LINE\n\ncd\n" },
	{ FONT_FIXED, "ab\ncd\nTHE WIDEST LINE" },
	// Two- and three-byte UTF-8, a character the font has and two it lacks, which draw its '?'; an ill-formed byte.
	{ FONT_WIDTHS, "\xC3\xA1\xC3\xA3 \xE2\x82\xAC \x80." },
	{ FONT_FIXED, "\xC3\xA1\xC3\xA3 \xE2\x82\xAC \x80." },
	// The same characters with no '?' to draw: the pen moves a whole glyph.
	{ FONT_NO_QUESTION, "12 ab\xE2\x82\xAC" },
	{ FONT_WIDTHS, "" }
};

#define CASES (sizeof(_cases) / sizeof(_cases[0]))

static const text_font_t _font = TEXT_FONT(font, FONT, font_widths);
static text_font_t _fonts[FONTS];
static text_vdp1_t _texts[FONTS];

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}

// The font with widths placed in VDP1 VRAM, and beside it the same glyphs without widths and without '?'.
static void
_texts_set(void)
{
	sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);
	draw_list_init();

	const bool loaded = text_vdp1_load(&_texts[FONT_WIDTHS], &_font, font_palette, WIDTH_SPACING);

	assert(loaded);
	(void)loaded;
	_fonts[FONT_WIDTHS] = _font;
	_fonts[FONT_FIXED] = _font;
	_fonts[FONT_FIXED].widths = NULL;
	_fonts[FONT_NO_QUESTION] = _font;
	_fonts[FONT_NO_QUESTION].glyph_count = GLYPHS_BEFORE_QUESTION;
	assert(text_glyph_get(&_fonts[FONT_NO_QUESTION], 'a') == TEXT_NO_GLYPH);
	for (uint32_t i = 0; i < FONTS; i++) {
		_texts[i] = _texts[FONT_WIDTHS];
		_texts[i].font = &_fonts[i];
	}
}

// Draws the string and returns where its last glyph went, from PEN_X: the last table of the list in VDP1 VRAM, whose
// list is at 00000H (cut.c).
static int32_t
_last_glyph_x(const text_vdp1_t *text, const char *string)
{
	draw_list_begin(NULL);
	(void)text_vdp1_draw(text, string, PEN_X, 0, 0);

	const uint32_t count = draw_list_count_get();

	assert(count > DRAW_LIST_PREAMBLE_COUNT);
	draw_list_submit();
	vdp1_sync();
	vdp1_sync_wait();

	const volatile uint8_t * const table = (const volatile uint8_t *)VDP1_VRAM((count - 1) * CMDT_SIZE);
	const int16_t xa = (int16_t)((table[CMDT_XA] << 8) | table[CMDT_XA + 1]);

	return (int32_t)xa - PEN_X;
}

// The farthest the glyph after a line is from the string's x, the string drawn up to each line's end by
// text_vdp1_draw, its LFs included.
static int32_t
_drawn_width(const text_vdp1_t *text, const char *string)
{
	static char up_to[STRING_MAX];
	const size_t length = strlen(string);
	int32_t widest = 0;

	assert((length + 2) <= sizeof(up_to));
	for (size_t end = 0; end <= length; end++) {
		if ((string[end] != '\n') && (string[end] != '\0')) {
			continue;
		}
		memcpy(up_to, string, end);
		up_to[end] = AFTER;
		up_to[end + 1] = '\0';

		const int32_t x = _last_glyph_x(text, up_to) + WIDTH_SHIFT;

		if (x > widest) {
			widest = x;
		}
	}
	return widest;
}

void
main(void)
{
	_texts_set();

	for (uint32_t c = 0; c < CASES; c++) {
		const width_case_t * const one = &_cases[c];
		const text_vdp1_t * const text = &_texts[one->font];
		volatile uint32_t * const row = &RESULTS[RESULTS_HEAD + (c * RESULTS_A_CASE)];

		row[0] = (uint32_t)_drawn_width(text, one->string);
		row[1] = text_width(text->font, text->spacing, one->string);
	}

	RESULTS[1] = CASES;
	RESULTS[0] = RESULTS_MAGIC;

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
