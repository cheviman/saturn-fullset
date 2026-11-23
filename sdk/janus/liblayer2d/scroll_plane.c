/**
 *    Name:         scroll_plane.c
 *    Description:  Scroll planes (#122): places NBG0 to NBG3's tiles, maps, pictures and palettes in VDP2 VRAM
 *                  and colour RAM, builds their pattern names, writes their registers through Janus's setters,
 *                  works out their cycle patterns (plane_banks, #123) and streams a map into its page as the
 *                  plane scrolls. scroll_plane.h says where everything goes; sdk/tests/planes/planes_rules.py works
 *                  the same out apart.
 *    Version:      0.1.0
 *    Created:      23-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2); each names its page, table or figure.
 */

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include <vdp2/cram.h>
#include <vdp2/scrn.h>
#include <vdp2/tvmd.h>
#include <vdp2/vram.h>

#include "scroll_plane.h"

// fix16_t is 16.16 (gamemath/fix16.h): one dot.
#define _FIX16_ONE		0x10000

// A character number counts in 20H bytes (Table 4.2, p. 53), 15 bits of it (Figure 4.9, p. 69).
#define _CHAR_UNIT		0x20U
#define _CHAR_MASK		0x7FFFU
// Bits a dot by colour count (Table 4.1, p. 53): 16, 256, 2048, 32,768, 16,770,000.
static const uint8_t _BITS[PLANE_BANKS_COLOURS_COUNT] = { 4, 8, 16, 16, 32 };
// Entries a palette: 16 and 256 colours a palette, and 2048 the 11-bit dot (Figure 4.18, p. 111); none in RGB.
static const uint16_t _PALETTE_SIZE[PLANE_BANKS_COLOURS_COUNT] = { 16, 256, 2048, 0, 0 };
// The character colour counts each screen's CHCN bits name (CHCTLA/CHCTLB, pp. 59-61), as bits by
// plane_banks_colours_t, and the screens that take a bit map (NxBMEN, CHCTLA p. 59).
static const uint8_t _SCREEN_COLOURS[PLANE_SCREENS] = { 0x1F, 0x0F, 0x03, 0x03 };
static const bool _SCREEN_BITMAP[PLANE_SCREENS] = { true, true, false, false };

// Two-word pattern name data (Figure 4.9, p. 69): vertical flip bit 31, horizontal 30, special priority 29,
// special colour calculation 28, palette number bits 22-16, character number bits 14-0.
#define _PN2_FLIP_V		31
#define _PN2_FLIP_H		30
#define _PN2_PR			29
#define _PN2_CC			28
#define _PN2_PALETTE		16
#define _PN2_PALETTE_MASK	0x7FU
// One-word pattern name data, supplement mode 0 (Table 4.6, p. 70; Figure 4.10 (1), (3), (5), (7), pp. 71-73):
// palette bits 15-12 (bits 3-0 of the number at 16 colours, bits 6-4 otherwise, in 14-12), vertical flip 11,
// horizontal 10, character number bits 9-0 (bits 9-0 of the number for 1x1 cells, bits 11-2 for 2x2).
#define _PN1_PALETTE		12
#define _PN1_FLIP_V		11
#define _PN1_FLIP_H		10
#define _PN1_CHAR_MASK		0x3FFU
// The character number bits the supplement holds (Figure 4.10): 14-10 for 1x1 cells, 14-12 and 1-0 for 2x2.
#define _SUPPLEMENT_CHARS_1X1	0x7C00U
#define _SUPPLEMENT_CHARS_2X2	0x7003U
// At 16 colours, the palette number bits the supplement holds: 6-4.
#define _SUPPLEMENT_PALETTE	0x70U

// Bit map sizes (Table 4.9, p. 93), smallest first, and Janus's names for them.
static const uint16_t _BITMAP_W[] = { 512, 512, 1024, 1024 };
static const uint16_t _BITMAP_H[] = { 256, 512, 256, 512 };
static const vdp2_scrn_bitmap_size_t _BITMAP_SIZE[] = {
	VDP2_SCRN_BITMAP_SIZE_512X256, VDP2_SCRN_BITMAP_SIZE_512X512,
	VDP2_SCRN_BITMAP_SIZE_1024X256, VDP2_SCRN_BITMAP_SIZE_1024X512
};
#define _BITMAP_SIZES		(sizeof(_BITMAP_W) / sizeof(_BITMAP_W[0]))

// Hi-res and exclusive monitor modes are 640 dots wide or more (TVMD HRESO, p. 16).
#define _HIRES_WIDTH		640

// Colour RAM: 2048 entries in mode 1, 1024 in mode 0 (p. 43); mode 2 is 32 bits an entry, which the layer's
// RGB555 palettes don't fill.
#define _CRAM_ENTRIES_MODE_0	1024
#define _CRAM_ENTRIES_MODE_1	2048

const plane_layer_config_t PLANE_LAYER_CONFIG_DEFAULT = {
	.cram_first = 0,
	.cram_count = _CRAM_ENTRIES_MODE_1,
	// dbgio's character pattern table at 7C000H, its page at 7E000H and the back screen table at 7FFFEH: the
	// top 4000H bytes of VRAM-B1.
	.reserved = { 0, 0, 0, 0x4000 },
	.cpu_banks = 0
};

static int
_screen_index(vdp2_scrn_t screen)
{
	switch (screen) {
	case VDP2_SCRN_NBG0:
		return 0;
	case VDP2_SCRN_NBG1:
		return 1;
	case VDP2_SCRN_NBG2:
		return 2;
	case VDP2_SCRN_NBG3:
		return 3;
	default:
		assert(!"plane: a plane goes on NBG0 to NBG3");
		return -1;
	}
}

static int32_t
_floor_div(int32_t a, int32_t b)
{
	int32_t q = a / b;

	return ((a % b) != 0 && ((a < 0) != (b < 0))) ? (q - 1) : q;
}

static int32_t
_mod(int32_t a, int32_t m)
{
	int32_t r = a % m;

	return (r < 0) ? (r + m) : r;
}

// The whole dots of a fix16 scroll, rounded down.
static int32_t
_dots(fix16_t value)
{
	return _floor_div((int32_t)value, (int32_t)_FIX16_ONE);
}

static uint32_t
_tile_bytes(const plane_t *plane)
{
	const uint32_t cells = plane->big ? 4 : 1;

	return cells * PLANE_CELL_DOTS * PLANE_CELL_DOTS * _BITS[plane->colours] / 8;
}

static uint32_t
_page_bytes(const plane_t *plane, bool two_words)
{
	const uint32_t tiles = plane->big ? PLANE_PAGE_TILES_BIG : PLANE_PAGE_CELLS;

	return tiles * tiles * (two_words ? 4 : 2);
}

static uint8_t
_bitmap_size(const plane_t *plane)
{
	for (uint8_t i = 0; i < _BITMAP_SIZES; i++) {
		if ((plane->picture_width <= _BITMAP_W[i]) && (plane->picture_height <= _BITMAP_H[i])) {
			return i;
		}
	}
	assert(!"plane: a picture larger than 1024 x 512 dots (Table 4.9)");
	return 0;
}

static uint32_t
_bitmap_bytes(const plane_t *plane)
{
	const uint8_t size = _bitmap_size(plane);

	return (uint32_t)_BITMAP_W[size] * _BITMAP_H[size] * _BITS[plane->colours] / 8;
}

// A palette number of the map's palette index (scroll_plane.h: i at 16 colours, i << 4 at 256, Figure 4.18).
//? Figure 4.18 gives the bit map's dot colour code; Figures 10.3 and 10.4, a scroll dot's colour RAM address,
//? are pictures our copy lost. Cells take it as Table 4.6's palette bits say (7 at 16 colours, 6-4 otherwise).
static uint32_t
_palette_number(const plane_t *plane, uint8_t palette)
{
	switch (plane->colours) {
	case PLANE_BANKS_COLOURS_16:
		return palette;
	case PLANE_BANKS_COLOURS_256:
		return (uint32_t)palette << 4;
	default:
		return 0;
	}
}

// The map's part of the one-word test: no special priority or colour calculation bit and, at 16 colours,
// one value of the palette number's bits 6-4.
static bool
_one_word_allowed(const plane_t *plane)
{
	const uint32_t entries = (uint32_t)plane->map_width * plane->map_height;
	const uint32_t high = _palette_number(plane, PLANE_CELL_PALETTE(plane->map[0])) & _SUPPLEMENT_PALETTE;

	for (uint32_t i = 0; i < entries; i++) {
		const plane_cell_t cell = plane->map[i];

		if ((PLANE_CELL_FLAGS(cell) & (PLANE_SPECIAL_PRIORITY | PLANE_SPECIAL_COLOR)) != 0) {
			return false;
		}
		if ((plane->colours == PLANE_BANKS_COLOURS_16) &&
		    ((_palette_number(plane, PLANE_CELL_PALETTE(cell)) & _SUPPLEMENT_PALETTE) != high)) {
			return false;
		}
	}
	return true;
}

// The character part: every tile's character number has the supplement's bits of the first one.
static bool
_chars_share(const plane_t *plane, uint32_t first_char, uint32_t tile_chars)
{
	const uint32_t bits = plane->big ? _SUPPLEMENT_CHARS_2X2 : _SUPPLEMENT_CHARS_1X1;
	const uint32_t last = first_char + (uint32_t)(plane->tile_count - 1) * tile_chars;

	for (uint32_t c = first_char; c <= last; c += tile_chars) {
		if ((c & bits) != (first_char & bits)) {
			return false;
		}
	}
	return true;
}

static uint32_t
_pattern_name(const plane_state_t *state, plane_cell_t cell)
{
	const plane_t * const plane = state->plane;
	const uint32_t flags = PLANE_CELL_FLAGS(cell);
	const uint32_t flip_h = ((flags & PLANE_FLIP_H) != 0) ? 1 : 0;
	const uint32_t flip_v = ((flags & PLANE_FLIP_V) != 0) ? 1 : 0;
	const uint32_t palette = _palette_number(plane, PLANE_CELL_PALETTE(cell));
	const uint32_t chr = (state->first_char + (uint32_t)PLANE_CELL_TILE(cell) * state->tile_chars) & _CHAR_MASK;

	if (state->two_words) {
		return (flip_v << _PN2_FLIP_V) | (flip_h << _PN2_FLIP_H) |
		    ((((flags & PLANE_SPECIAL_PRIORITY) != 0) ? 1U : 0U) << _PN2_PR) |
		    ((((flags & PLANE_SPECIAL_COLOR) != 0) ? 1U : 0U) << _PN2_CC) |
		    ((palette & _PN2_PALETTE_MASK) << _PN2_PALETTE) | chr;
	}
	const uint32_t pal_field = (plane->colours == PLANE_BANKS_COLOURS_16) ? (palette & 0x0F) :
	    ((palette >> 4) & 0x07);
	const uint32_t chr_field = plane->big ? ((chr >> 2) & _PN1_CHAR_MASK) : (chr & _PN1_CHAR_MASK);

	return (pal_field << _PN1_PALETTE) | (flip_v << _PN1_FLIP_V) | (flip_h << _PN1_FLIP_H) | chr_field;
}

// Writes map tiles [x0, x0 + w) x [y0, y0 + h) into the page, each at its page tile.
static void
_window_write(const plane_state_t *state, int32_t x0, int32_t y0, int32_t w, int32_t h)
{
	const plane_t * const plane = state->plane;
	const int32_t pt = state->page_tiles;

	for (int32_t y = y0; y < (y0 + h); y++) {
		const uint32_t row = (uint32_t)_mod(y, plane->map_height) * plane->map_width;
		const uint32_t page_row = (uint32_t)_mod(y, pt) * (uint32_t)pt;

		for (int32_t x = x0; x < (x0 + w); x++) {
			const plane_cell_t cell = plane->map[row + (uint32_t)_mod(x, plane->map_width)];
			const uint32_t word = _pattern_name(state, cell);
			const uint32_t at = page_row + (uint32_t)_mod(x, pt);

			if (state->two_words) {
				((volatile uint32_t *)VDP2_VRAM_ADDR(0, state->pn_vram))[at] = word;
			} else {
				((volatile uint16_t *)VDP2_VRAM_ADDR(0, state->pn_vram))[at] = (uint16_t)word;
			}
		}
	}
}

static void
_copy16(uint32_t vram, const void *data, uint32_t bytes)
{
	const uint16_t *src = (const uint16_t *)data;
	volatile uint16_t * const dst = (volatile uint16_t *)VDP2_VRAM_ADDR(0, vram);

	assert(((uintptr_t)data & 1) == 0);
	for (uint32_t i = 0; i < (bytes / 2); i++) {
		dst[i] = src[i];
	}
}

static void
_check(const plane_t *plane, uint16_t width, uint16_t height)
{
	const int k = _screen_index(plane->screen);

	assert((plane->colours < PLANE_BANKS_COLOURS_COUNT) || !"plane: a colour count that isn't one");
	// Each screen's colour counts (pp. 59-61).
	assert((k != 0) || ((_SCREEN_COLOURS[0] >> plane->colours) & 1) || !"plane: NBG0 can't take these colours");
	assert((k != 1) || ((_SCREEN_COLOURS[1] >> plane->colours) & 1) ||
	    !"plane: NBG1 can't take 16,770,000 colours");
	assert((k != 2) || ((_SCREEN_COLOURS[2] >> plane->colours) & 1) ||
	    !"plane: NBG2 can't take 2048 or more colours");
	assert((k != 3) || ((_SCREEN_COLOURS[3] >> plane->colours) & 1) ||
	    !"plane: NBG3 can't take 2048 or more colours");
	assert(!plane->bitmap || _SCREEN_BITMAP[k] || !"plane: a bit map on NBG2 or NBG3 (CHCTLA NxBMEN)");
	assert((plane->priority <= 7) || !"plane: a priority above 7");
	if (_PALETTE_SIZE[plane->colours] != 0) {
		assert(((plane->palettes != NULL) && (plane->palette_count > 0)) ||
		    !"plane: palette colours and no palette");
		assert(!plane->bitmap || (plane->palette_count == 1) || !"plane: a bit map takes one palette");
		assert((plane->colours != PLANE_BANKS_COLOURS_256) || (plane->palette_count <= 8) ||
		    !"plane: more than 8 palettes of 256 colours (palette number bits 6-4)");
		assert((plane->colours != PLANE_BANKS_COLOURS_2048) || (plane->palette_count == 1) ||
		    !"plane: 2048 colours take one palette");
		assert((plane->colours != PLANE_BANKS_COLOURS_16) || (plane->palette_count <= 128) ||
		    !"plane: more than 128 palettes of 16 colours (palette number, 7 bits)");
	}
	if (plane->bitmap) {
		assert((((uint32_t)plane->picture_width * _BITS[plane->colours]) % 16 == 0) ||
		    !"plane: a picture's row isn't whole 16-bit words");
		(void)_bitmap_size(plane);
		return;
	}
	assert(((plane->tiles != NULL) && (plane->tile_count > 0)) || !"plane: cells and no tiles");
	assert(((uint32_t)plane->tile_count * _tile_bytes(plane) <= PLANE_BANKS_BANK_SIZE) ||
	    !"plane: a tile set larger than a bank");
	assert(((plane->map != NULL) && (plane->map_width > 0) && (plane->map_height > 0)) ||
	    !"plane: cells and no map");
	const uint32_t dots = plane->big ? PLANE_TILE_DOTS_BIG : PLANE_CELL_DOTS;
	const uint32_t page = plane->big ? PLANE_PAGE_TILES_BIG : PLANE_PAGE_CELLS;

	assert(((width / dots + 1) <= page) || !"plane: the screen is wider than a page's window");
	assert(((height / dots + 1) <= page) || !"plane: the screen is taller than a page's window");
	const uint32_t entries = (uint32_t)plane->map_width * plane->map_height;

	for (uint32_t i = 0; i < entries; i++) {
		assert((PLANE_CELL_TILE(plane->map[i]) < plane->tile_count) || !"plane: a map entry past the tile set");
		assert((_PALETTE_SIZE[plane->colours] == 0) || (PLANE_CELL_PALETTE(plane->map[i]) < plane->palette_count) ||
		    !"plane: a map entry past the palettes");
	}
}

// Fills the screens plane_banks plans from and works it out; the plan's banks and the screens' sizes.
static void
_plan(plane_layer_t *layer, plane_banks_screens_t *screens, bool set, const plane_layer_config_t *config)
{
	memset(screens, 0, sizeof(*screens));
	for (int k = 0; k < PLANE_SCREENS; k++) {
		const plane_state_t * const state = &layer->nbg[k];
		const plane_t * const plane = state->plane;
		plane_banks_screen_t * const s = &screens->nbg[k];

		s->pn_bank = PLANE_BANKS_ANY;
		s->cg_bank = PLANE_BANKS_ANY;
		if (plane == NULL) {
			continue;
		}
		s->on = true;
		s->bitmap = plane->bitmap;
		s->colours = plane->colours;
		s->reduction = 1;
		s->pn_bank = plane->pn_bank;
		s->cg_bank = plane->cg_bank;
		if (plane->bitmap) {
			// Whole banks: a bit map's boundary is 20000H (Table 4.11, p. 97), so no other data shares them.
			const uint32_t bytes = _bitmap_bytes(plane);

			s->cg_size = ((bytes + PLANE_BANKS_BANK_SIZE - 1) / PLANE_BANKS_BANK_SIZE) * PLANE_BANKS_BANK_SIZE;
		} else {
			s->pn_size = _page_bytes(plane, state->two_words);
			s->cg_size = (uint32_t)plane->tile_count * _tile_bytes(plane);
		}
	}
	screens->hires = (layer->width >= _HIRES_WIDTH);
	screens->vcs_bank = PLANE_BANKS_ANY;
	screens->cpu_banks = config->cpu_banks;
	const plane_banks_fail_t fail = set ? plane_banks_set(screens, &layer->plan) :
	    plane_banks_work_out(screens, &layer->plan);

	// A refusal stops plane_banks_set with its own assert; work_out's is the same set of screens.
	if (fail.lack != PLANE_BANKS_FED) {
		(void)plane_banks_set(screens, &layer->plan);
	}
}

// Places the data in its banks (scroll_plane.h): returns the bytes each bank holds.
static void
_place(plane_layer_t *layer, uint32_t used[PLANE_BANKS_BANKS])
{
	memset(used, 0, sizeof(uint32_t) * PLANE_BANKS_BANKS);
	// Bit maps, alone in their banks.
	for (int k = 0; k < PLANE_SCREENS; k++) {
		plane_state_t * const state = &layer->nbg[k];

		if ((state->plane == NULL) || !state->plane->bitmap) {
			continue;
		}
		const uint8_t b = layer->plan.cg_bank[k];
		uint32_t left = _bitmap_bytes(state->plane);

		state->cg_vram = (uint32_t)b * PLANE_BANKS_BANK_SIZE;
		for (uint8_t i = b; left > 0; i++) {
			const uint32_t part = (left < PLANE_BANKS_BANK_SIZE) ? left : PLANE_BANKS_BANK_SIZE;

			used[i] += part;
			left -= part;
		}
	}
	// Pattern name tables, larger pages first, then by screen.
	for (uint8_t b = 0; b < PLANE_BANKS_BANKS; b++) {
		uint32_t sizes[PLANE_SCREENS];
		bool done[PLANE_SCREENS];

		for (int k = 0; k < PLANE_SCREENS; k++) {
			const plane_state_t * const state = &layer->nbg[k];

			done[k] = true;
			sizes[k] = 0;
			if ((state->plane != NULL) && !state->plane->bitmap && (layer->plan.pn_bank[k] == b)) {
				done[k] = false;
				sizes[k] = _page_bytes(state->plane, state->two_words);
			}
		}
		for (;;) {
			int pick = -1;

			for (int k = 0; k < PLANE_SCREENS; k++) {
				if (!done[k] && ((pick < 0) || (sizes[k] > sizes[pick]))) {
					pick = k;
				}
			}
			if (pick < 0) {
				break;
			}
			layer->nbg[pick].pn_vram = (uint32_t)b * PLANE_BANKS_BANK_SIZE + used[b];
			used[b] += sizes[pick];
			done[pick] = true;
		}
	}
	// Tile sets, by screen.
	for (int k = 0; k < PLANE_SCREENS; k++) {
		plane_state_t * const state = &layer->nbg[k];

		if ((state->plane == NULL) || state->plane->bitmap) {
			continue;
		}
		const uint8_t b = layer->plan.cg_bank[k];

		state->cg_vram = (uint32_t)b * PLANE_BANKS_BANK_SIZE + used[b];
		used[b] += (uint32_t)state->plane->tile_count * _tile_bytes(state->plane);
		state->tile_chars = (uint16_t)(_tile_bytes(state->plane) / _CHAR_UNIT);
		state->first_char = (uint16_t)((state->cg_vram / _CHAR_UNIT) & _CHAR_MASK);
	}
}

static void
_cram_place(plane_layer_t *layer, const plane_layer_config_t *config)
{
	const uint32_t entries = (vdp2_cram_mode_get() == 0) ? _CRAM_ENTRIES_MODE_0 : _CRAM_ENTRIES_MODE_1;
	uint32_t next = config->cram_first;

	assert((vdp2_cram_mode_get() != 2) || !"plane: colour RAM mode 2 (the palettes are RGB555)");
	assert(((config->cram_first % PLANE_CRAM_BLOCK) == 0) || !"plane: cram_first not on a 256-entry boundary");
	for (int k = 0; k < PLANE_SCREENS; k++) {
		plane_state_t * const state = &layer->nbg[k];

		if ((state->plane == NULL) || (_PALETTE_SIZE[state->plane->colours] == 0)) {
			continue;
		}
		const uint32_t region = ((next + PLANE_CRAM_BLOCK - 1) / PLANE_CRAM_BLOCK) * PLANE_CRAM_BLOCK;

		next = region + (uint32_t)state->plane->palette_count * _PALETTE_SIZE[state->plane->colours];
		assert(((next <= (uint32_t)config->cram_first + config->cram_count) && (next <= entries)) ||
		    !"plane: the palettes don't fit in the colour RAM given");
		state->cram_region = (uint16_t)region;
	}
}

void
plane_layer_set(plane_layer_t *layer, const plane_t *planes, uint8_t count, const plane_layer_config_t *config)
{
	assert(layer != NULL);
	assert((planes != NULL) || (count == 0));
	assert(config != NULL);
	assert((count <= PLANE_SCREENS) || !"plane: more planes than NBG0 to NBG3");
	memset(layer, 0, sizeof(*layer));
	vdp2_tvmd_display_res_get(&layer->width, &layer->height);
	for (uint8_t i = 0; i < count; i++) {
		const int k = _screen_index(planes[i].screen);

		assert((layer->nbg[k].plane == NULL) || !"plane: two planes on one screen");
		_check(&planes[i], layer->width, layer->height);
		layer->nbg[k].plane = &planes[i];
	}
	for (int k = 0; k < PLANE_SCREENS; k++) {
		plane_state_t * const state = &layer->nbg[k];

		if ((state->plane != NULL) && !state->plane->bitmap) {
			const uint32_t dots = state->plane->big ? PLANE_TILE_DOTS_BIG : PLANE_CELL_DOTS;

			state->two_words = !_one_word_allowed(state->plane);
			state->page_tiles = (uint8_t)(state->plane->big ? PLANE_PAGE_TILES_BIG : PLANE_PAGE_CELLS);
			state->margin_x = (uint8_t)((state->page_tiles - (layer->width / dots + 1)) / 2);
			state->margin_y = (uint8_t)((state->page_tiles - (layer->height / dots + 1)) / 2);
		}
	}

	// The word size in rounds (scroll_plane.h): a one-word plane whose characters, where they land, don't share the
	// supplement's bits goes to two words and the plan is made again; each round moves one plane, so at most
	// four rounds follow the first.
	plane_banks_screens_t screens;
	uint32_t used[PLANE_BANKS_BANKS];

	for (;;) {
		bool again = false;

		_plan(layer, &screens, false, config);
		_place(layer, used);
		for (int k = 0; (k < PLANE_SCREENS) && !again; k++) {
			plane_state_t * const state = &layer->nbg[k];

			if ((state->plane != NULL) && !state->plane->bitmap && !state->two_words &&
			    !_chars_share(state->plane, state->first_char, state->tile_chars)) {
				state->two_words = true;
				again = true;
			}
		}
		if (!again) {
			break;
		}
	}
	_plan(layer, &screens, true, config);
	for (uint8_t b = 0; b < PLANE_BANKS_BANKS; b++) {
		assert((used[b] <= PLANE_BANKS_BANK_SIZE - config->reserved[b]) ||
		    !"plane: the planes' data runs into a bank's reserved bytes (#179)");
	}
	_cram_place(layer, config);

	const vdp2_scrn_disp_t shown = vdp2_scrn_display_get();
	uint16_t disp = (uint16_t)shown;

	for (int k = 0; k < PLANE_SCREENS; k++) {
		// BGON: NxON bit k, NxTPON bit 8 + k (p. 49).
		disp &= (uint16_t)~((1U << k) | (0x0100U << k));
	}
	for (int k = 0; k < PLANE_SCREENS; k++) {
		plane_state_t * const state = &layer->nbg[k];
		const plane_t * const plane = state->plane;

		if (plane == NULL) {
			continue;
		}
		if (_PALETTE_SIZE[plane->colours] != 0) {
			volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(state->cram_region);
			const uint32_t words = (uint32_t)plane->palette_count * _PALETTE_SIZE[plane->colours];

			for (uint32_t i = 0; i < words; i++) {
				cram[i] = plane->palettes[i];
			}
			vdp2_cram_offset_set(plane->screen, VDP2_CRAM_ADDR(state->cram_region));
		} else {
			vdp2_cram_offset_set(plane->screen, VDP2_CRAM_ADDR(0));
		}
		if (plane->bitmap) {
			const uint8_t size = _bitmap_size(plane);
			const uint32_t stride = (uint32_t)_BITMAP_W[size] * _BITS[plane->colours] / 8;
			const uint32_t row = (uint32_t)plane->picture_width * _BITS[plane->colours] / 8;
			volatile uint32_t * const clear = (volatile uint32_t *)VDP2_VRAM_ADDR(0, state->cg_vram);

			for (uint32_t i = 0; i < (_bitmap_bytes(plane) / 4); i++) {
				clear[i] = 0;
			}
			for (uint32_t y = 0; (plane->picture != NULL) && (y < plane->picture_height); y++) {
				_copy16(state->cg_vram + y * stride, (const uint8_t *)plane->picture + y * row, row);
			}
			const vdp2_scrn_bitmap_format_t format = {
				.scroll_screen = plane->screen,
				.ccc = (vdp2_scrn_ccc_t)plane->colours,
				.bitmap_size = _BITMAP_SIZE[size],
				.palette_base = VDP2_CRAM_ADDR(0),
				.bitmap_base = VDP2_VRAM_ADDR(0, state->cg_vram)
			};

			vdp2_scrn_bitmap_format_set(&format);
		} else {
			_copy16(state->cg_vram, plane->tiles, (uint32_t)plane->tile_count * _tile_bytes(plane));
			// The supplement's palette bits 6-4 (16 colours) come, in Janus, from the palette base's palette
			// number: the map's shared bits, as a colour RAM address of that palette number.
			const uint32_t high = _palette_number(plane, PLANE_CELL_PALETTE(plane->map[0])) & _SUPPLEMENT_PALETTE;
			const vdp2_scrn_cell_format_t format = {
				.scroll_screen = plane->screen,
				.ccc = (vdp2_scrn_ccc_t)plane->colours,
				.char_size = plane->big ? VDP2_SCRN_CHAR_SIZE_2X2 : VDP2_SCRN_CHAR_SIZE_1X1,
				.pnd_size = state->two_words ? 2 : 1,
				.aux_mode = VDP2_SCRN_AUX_MODE_0,
				.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
				.cpd_base = VDP2_VRAM_ADDR(0, state->cg_vram),
				.palette_base = VDP2_CRAM_ADDR(high * 16)
			};
			const vdp2_scrn_normal_map_t map = {
				.plane_a = VDP2_VRAM_ADDR(0, state->pn_vram),
				.plane_b = VDP2_VRAM_ADDR(0, state->pn_vram),
				.plane_c = VDP2_VRAM_ADDR(0, state->pn_vram),
				.plane_d = VDP2_VRAM_ADDR(0, state->pn_vram)
			};

			vdp2_scrn_cell_format_set(&format, &map);
			state->window_x = -(int32_t)state->margin_x;
			state->window_y = -(int32_t)state->margin_y;
			_window_write(state, state->window_x, state->window_y, state->page_tiles, state->page_tiles);
		}
		vdp2_scrn_priority_set(plane->screen, plane->priority);
		vdp2_scrn_scroll_x_set(plane->screen, 0);
		vdp2_scrn_scroll_y_set(plane->screen, 0);
		disp |= (uint16_t)((1U << k) | (plane->opaque ? (0x0100U << k) : 0));
	}
	vdp2_scrn_display_set((vdp2_scrn_disp_t)disp);
}

void
plane_scroll_set(plane_layer_t *layer, vdp2_scrn_t screen, fix16_t x, fix16_t y)
{
	assert(layer != NULL);
	plane_state_t * const state = &layer->nbg[_screen_index(screen)];
	const plane_t * const plane = state->plane;

	assert((plane != NULL) || !"plane: no plane on that screen");
	// NBG2 and NBG3 have whole-dot scroll registers only (SCXN2, SCXN3, p. 123).
	assert(((screen != VDP2_SCRN_NBG2) && (screen != VDP2_SCRN_NBG3)) ||
	    (((x & (_FIX16_ONE - 1)) == 0) && ((y & (_FIX16_ONE - 1)) == 0)) ||
	    !"plane: a fractional scroll on NBG2 or NBG3");
	state->scroll_x = x;
	state->scroll_y = y;
	vdp2_scrn_scroll_x_set(screen, x);
	vdp2_scrn_scroll_y_set(screen, y);
	if (plane->bitmap) {
		return;
	}
	const int32_t dots = plane->big ? PLANE_TILE_DOTS_BIG : PLANE_CELL_DOTS;
	const int32_t pt = state->page_tiles;
	const int32_t nx = _floor_div(_dots(x), dots) - state->margin_x;
	const int32_t ny = _floor_div(_dots(y), dots) - state->margin_y;
	const int32_t dx = nx - state->window_x;
	const int32_t dy = ny - state->window_y;

	if ((dx >= pt) || (dx <= -pt) || (dy >= pt) || (dy <= -pt)) {
		_window_write(state, nx, ny, pt, pt);
	} else {
		// The columns that enter, over the new window's rows; then the rows that enter, over its columns.
		if (dx > 0) {
			_window_write(state, state->window_x + pt, ny, dx, pt);
		} else if (dx < 0) {
			_window_write(state, nx, ny, -dx, pt);
		}
		if (dy > 0) {
			_window_write(state, nx, state->window_y + pt, pt, dy);
		} else if (dy < 0) {
			_window_write(state, nx, ny, pt, -dy);
		}
	}
	state->window_x = nx;
	state->window_y = ny;
}

vdp2_vram_t
plane_vram_get(const plane_layer_t *layer, vdp2_scrn_t screen)
{
	assert(layer != NULL);
	const plane_state_t * const state = &layer->nbg[_screen_index(screen)];

	assert((state->plane != NULL) || !"plane: no plane on that screen");
	return VDP2_VRAM_ADDR(0, state->cg_vram);
}
