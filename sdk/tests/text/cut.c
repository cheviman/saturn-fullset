/**
 *    Name:         cut.c
 *    Description:  liblayer2d's text_vdp1_draw_cut (#379): for each case the string is drawn whole by text_vdp1_draw
 *                  in one frame and cut to a box by text_vdp1_draw_cut in the next, and the command tables each list
 *                  put in VDP1 VRAM are compared: the cut list must be the whole one's tables with a dot in the box,
 *                  the same bytes in the same order. cut.py reads the results from VDP2 VRAM.
 *    Version:      0.1.0
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 */

#include <string.h>

#include <janus.h>
#include <sprite_vram.h>
#include <draw_list.h>
#include <text.h>
#include "font.h"

// The dots between two glyphs of the font with widths: any, the same for both calls.
#define CUT_SPACING 1

// The results: longwords in VDP2 VRAM's bank A1, which this program doesn't use: MAGIC (written last), the cases, and
// three a case. cut.py has the same places.
#define RESULTS ((volatile uint32_t *)VDP2_VRAM_ADDR(1, 0x00000))
#define RESULTS_MAGIC 0x43555454UL	// "CUTT"
#define RESULTS_HEAD 2
#define RESULTS_A_CASE 3
// No table of the cut list differs from its pair.
#define NO_DIFFERENCE 0xFFFFFFFFUL

// What the control disc changes: the cut string a dot right, so every glyph's table differs from the whole one's.
#ifndef CUT_SHIFT_X
#define CUT_SHIFT_X 0
#endif

// A command table's bytes (VDP1 User's Manual ST-013-R3, Table 6.1, p. 94): CMDLINK, which the list may fill with a
// table's place, CMDSIZE (the width / 8 in bits 13-8, the height in bits 7-0, §6.5) and vertex A, CMDXA and CMDYA.
#define CMDT_SIZE sizeof(vdp1_cmdt_t)
#define CMDT_LINK 0x02
#define CMDT_LINK_END 0x04
#define CMDT_SIZE_WORD 0x0A
#define CMDT_XA 0x0C
#define CMDT_YA 0x0E
#define CMDSIZE_WIDTH_SHIFT 8
#define CMDSIZE_WIDTH_MASK 0x3F
#define CMDSIZE_WIDTH_UNIT 8
#define CMDSIZE_HEIGHT_MASK 0xFF

// The tables a list of a case holds at most, the preamble's among them: no case has more glyphs.
#define TABLES_MAX 128

// The display, and a box all the vertices' range a cut box may take (text.h).
#define SCREEN_BOX { 0, 0, 319, 223 }
#define WHOLE_BOX { TEXT_BOX_MIN, TEXT_BOX_MIN, TEXT_BOX_MAX, TEXT_BOX_MAX }
#define SMALL_BOX { 100, 100, 140, 120 }

// Which font a case draws with: the font's widths, or every glyph its whole width.
#define FONT_WIDTHS 0
#define FONT_FIXED 1

typedef struct cut_case {
	uint8_t font;
	const char *string;
	int16_t x;
	int16_t y;
	text_box_t box;
} cut_case_t;

// Every glyph of every string is inside -1024..1023 drawn whole, as text_vdp1_draw needs.
static const cut_case_t _cases[] = {
	// Off the left and the top, three lines.
	{ FONT_WIDTHS, "LEFT EDGE\nSECOND LINE\nTHIRD", -40, -10, SCREEN_BOX },
	// A line past the right side.
	{ FONT_WIDTHS, "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG", 250, 100, SCREEN_BOX },
	// Nothing to cut: the cut list is the whole one.
	{ FONT_WIDTHS, "ALL\nINSIDE", 10, 10, WHOLE_BOX },
	// Lines above the top and below the bottom.
	{ FONT_WIDTHS, "A\nB\nC\nD\nE\nF\nG\nH\nI\nJ\nK\nL\nM\nN\nO\nP\nQ", 100, -60, SCREEN_BOX },
	// A font without widths off both sides and the bottom.
	{ FONT_FIXED, "FIXED WIDTH RUNS OFF\nBOTH SIDES OF THE SCREEN", -30, 210, SCREEN_BOX },
	// Two- and three-byte UTF-8 and characters the font lacks, which draw its '?'.
	{ FONT_WIDTHS, "A\xC3\xA3o \xE2\x82\xAC!", -5, 50, SCREEN_BOX },
	// A box smaller than the screen, cut on its four sides.
	{ FONT_FIXED, "ABCDEFGHIJ\nKLMNOPQRST\nUVWXYZ", 90, 92, SMALL_BOX }
};

#define CASES (sizeof(_cases) / sizeof(_cases[0]))

static const text_font_t _font = TEXT_FONT(font, FONT, font_widths);
static text_font_t _font_fixed;
static text_vdp1_t _texts[2];

static uint8_t _whole[TABLES_MAX][CMDT_SIZE];
static uint8_t _cut[TABLES_MAX][CMDT_SIZE];

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}

// The font with widths placed in VDP1 VRAM, and the same glyphs without widths beside it.
static void
_texts_set(void)
{
	sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);
	draw_list_init();

	const bool loaded = text_vdp1_load(&_texts[FONT_WIDTHS], &_font, font_palette, CUT_SPACING);

	assert(loaded);
	(void)loaded;
	_font_fixed = _font;
	_font_fixed.widths = NULL;
	_texts[FONT_FIXED] = _texts[FONT_WIDTHS];
	_texts[FONT_FIXED].font = &_font_fixed;
}

// Puts the frame's list in VDP1 VRAM and copies its glyphs' tables, the ones after the preamble, into tables;
// returns how many. The list is at VDP1 VRAM's 00000H, where the VDP1 fetches it every frame (§5.4, p. 66), the table
// Janus keeps out of its partitions (draw_list.c): their cmdt_base is the table after it.
static uint32_t
_list_take(uint8_t tables[][CMDT_SIZE])
{
	const uint32_t count = draw_list_count_get();

	assert(count <= TABLES_MAX);
	draw_list_submit();
	vdp1_sync();
	vdp1_sync_wait();

	const volatile uint8_t * const vram = (const volatile uint8_t *)VDP1_VRAM(0);

	for (uint32_t i = DRAW_LIST_PREAMBLE_COUNT; i < count; i++) {
		for (uint32_t b = 0; b < CMDT_SIZE; b++) {
			tables[i - DRAW_LIST_PREAMBLE_COUNT][b] = vram[(i * CMDT_SIZE) + b];
		}
	}
	return count - DRAW_LIST_PREAMBLE_COUNT;
}

static int32_t
_word(const uint8_t *table, uint32_t at)
{
	return (int16_t)((table[at] << 8) | table[at + 1]);
}

// The table's sprite has a dot in the box.
static bool
_in_box(const uint8_t *table, const text_box_t *box)
{
	const uint32_t size = (uint16_t)_word(table, CMDT_SIZE_WORD);
	const int32_t width = (int32_t)((size >> CMDSIZE_WIDTH_SHIFT) & CMDSIZE_WIDTH_MASK) * CMDSIZE_WIDTH_UNIT;
	const int32_t height = (int32_t)(size & CMDSIZE_HEIGHT_MASK);
	const int32_t xa = _word(table, CMDT_XA);
	const int32_t ya = _word(table, CMDT_YA);

	return ((xa + width) > box->left) && (xa <= box->right) && ((ya + height) > box->top) && (ya <= box->bottom);
}

// Two tables are the same command, all but CMDLINK.
static bool
_same(const uint8_t *a, const uint8_t *b)
{
	return (memcmp(a, b, CMDT_LINK) == 0) && (memcmp(&a[CMDT_LINK_END], &b[CMDT_LINK_END], CMDT_SIZE -
	    CMDT_LINK_END) == 0);
}

void
main(void)
{
	_texts_set();

	for (uint32_t c = 0; c < CASES; c++) {
		const cut_case_t * const one = &_cases[c];
		const text_vdp1_t * const text = &_texts[one->font];

		draw_list_begin(NULL);
		(void)text_vdp1_draw(text, one->string, one->x, one->y, 0);

		const uint32_t whole = _list_take(_whole);

		draw_list_begin(NULL);
		(void)text_vdp1_draw_cut(text, one->string, (int32_t)one->x + CUT_SHIFT_X, one->y, &one->box, 0);

		const uint32_t cut = _list_take(_cut);

		// The whole list's tables in the box, in their order.
		uint32_t kept = 0;

		for (uint32_t i = 0; i < whole; i++) {
			if (_in_box(_whole[i], &one->box)) {
				(void)memmove(_whole[kept], _whole[i], CMDT_SIZE);
				kept++;
			}
		}

		uint32_t differs = NO_DIFFERENCE;

		for (uint32_t i = 0; (i < kept) && (i < cut); i++) {
			if (!_same(_whole[i], _cut[i])) {
				differs = i;
				break;
			}
		}

		volatile uint32_t * const row = &RESULTS[RESULTS_HEAD + (c * RESULTS_A_CASE)];

		row[0] = kept;
		row[1] = cut;
		row[2] = differs;
	}

	RESULTS[1] = CASES;
	RESULTS[0] = RESULTS_MAGIC;

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
