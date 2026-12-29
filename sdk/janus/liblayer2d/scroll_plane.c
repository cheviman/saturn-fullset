/**
 *    Name:         scroll_plane.c
 *    Description:  Scroll planes (#122): places NBG0 to NBG3's tiles, maps, pictures and palettes in VDP2 VRAM
 *                  and colour RAM, builds their pattern names, writes their registers through Janus's setters,
 *                  works out their cycle patterns (plane_banks, #123) and streams a map into its page as the
 *                  plane scrolls. The pattern name rules are pattern_name.c's since #124. scroll_plane.h says where everything goes; sdk/tests/planes/planes_rules.py works
 *                  the same out apart.
 *    Version:      0.4.0
 *    Created:      23-11-2026
 *    Modified:     28-12-2026 (0.4.0: planes of two pages across for a screen wider than one page's window, and
 *                  plane_map_update without a division, #1143)
 *                  26-12-2026 (0.3.0: planes that share a tile set, and tile sets larger than a bank, #1067)
 *                  24-12-2026 (0.2.0: plane_map_update, and a tile set left empty for the program to write, #1008)
 *                  22-12-2026 (0.1.8: the streaming's pattern names from what the plane fixes, #944)
 *                  21-12-2026 (0.1.7: a jump of whole periods of the map in its page writes nothing, #861)
 *                  21-12-2026 (0.1.6: the tiles that enter and the lines' table without a division or a test each,
 *                  #929)
 *                  14-12-2026 (0.1.5: the colour RAM modes by vdp2/cram.h's names, #760)
 *                  02-12-2026 (#388: plane_layer_usage_add)
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2); each names its page, table or figure.
 */

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include <dbgio/dbgio.h>
#include <vdp2/cram.h>
#include <vdp2/scrn.h>
#include <vdp2/tvmd.h>
#include <vdp2/map.h>
#include <vdp2/vram.h>

#include "pattern_name-internal.h"
#include "scroll_plane.h"

// fix16_t is 16.16 (gamemath/fix16.h): one dot.
#define _FIX16_ONE		0x10000

// A character number counts in 20H bytes (Table 4.2, p. 53), 15 bits of it (Figure 4.9, p. 69).
#define _CHAR_UNIT		PATTERN_NAME_CHAR_UNIT
#define _CHAR_MASK		PATTERN_NAME_CHAR_MASK
// The largest page, 64 x 64 names of two words, and its boundary (Table 4.8, p. 84).
#define _PAGE_BYTES_MAX		0x4000UL
// #1143. Pages across a plane: 2 is PLSZ's 2 H pages x 1 V page (p. 79), pages one after the other, left first (Figure
// 4.13, p. 79), and the plane on a boundary of its own bytes (Table 4.8, p. 84: the map number's low bit unused).
#define _PAGES_WIDE		2
// At 16 colours, the palette number bits the one-word names' supplement holds: 6-4 (Figure 4.10, pp. 71-73).
#define _SUPPLEMENT_PALETTE	0x70U
// Bits a dot by colour count (Table 4.1, p. 53): 16, 256, 2048, 32,768, 16,770,000.
static const uint8_t _BITS[PLANE_BANKS_COLOURS_COUNT] = { 4, 8, 16, 16, 32 };
// Entries a palette: 16 and 256 colours a palette, and 2048 the 11-bit dot (Figure 4.18, p. 111); none in RGB.
static const uint16_t _PALETTE_SIZE[PLANE_BANKS_COLOURS_COUNT] = { 16, 256, 2048, 0, 0 };
// The character colour counts each screen's CHCN bits name (CHCTLA/CHCTLB, pp. 59-61), as bits by
// plane_banks_colours_t, and the screens that take a bit map (NxBMEN, CHCTLA p. 59).
static const uint8_t _SCREEN_COLOURS[PLANE_SCREENS] = { 0x1F, 0x0F, 0x03, 0x03 };
static const bool _SCREEN_BITMAP[PLANE_SCREENS] = { true, true, false, false };

// Bit map sizes (Table 4.9, p. 93), smallest first, and Janus's names for them.
static const uint16_t _BITMAP_W[] = { 512, 512, 1024, 1024 };
static const uint16_t _BITMAP_H[] = { 256, 512, 256, 512 };
static const vdp2_scrn_bitmap_size_t _BITMAP_SIZE[] = {
	VDP2_SCRN_BITMAP_SIZE_512X256, VDP2_SCRN_BITMAP_SIZE_512X512,
	VDP2_SCRN_BITMAP_SIZE_1024X256, VDP2_SCRN_BITMAP_SIZE_1024X512
};
#define _BITMAP_SIZES		(sizeof(_BITMAP_W) / sizeof(_BITMAP_W[0]))


// #128. TVMD HRESO (p. 16): bits 2-0, 010B and up the high resolution and the exclusive monitor.
#define _TVMD_HRESO_MASK	0x0007U
#define _TVMD_HRESO_HIGH	2U

// #125. A line scroll table's fields (Figure 5.4, p. 132): a scroll, 11 integer bits and 8 of fraction; a
// horizontal coordinate increment, 3 and 8; each a 32-bit word, as 16.16. A vertical cell scroll value is a
// scroll's (Figure 5.7, p. 135). Room a display line: the three fields (Figure 5.5, p. 133).
#define _LINE_SCROLL_MASK	0x07FFFF00UL
#define _LINE_ZOOM_MASK		0x0007FF00UL
#define _LINE_ENTRY_BYTES	4
#define _LINE_FIELDS		3
// A vertical cell scroll column is a cell, 8 dots (p. 134); a table entry a column a screen.
#define _COLUMN_DOTS		8
// The coordinate increments (ZMXIN/ZMXDN, p. 127): 3 integer bits, 8 of fraction.
#define _ZOOM_STEP		0x100L
#define _ZOOM_LIMIT		0x80000L
// ZMCTL's designations (p. 129), as Janus names them (vdp2_scrn_reduction_t).
#define _REDUCTION_HALF		2
#define _REDUCTION_QUARTER	4
// TVMD LSMD (bits 7-6, p. 16): 2 single-density interlace, where a line scroll interval counts twice the lines
// (NxLSS, p. 137).
#define _TVMD_LSMD_SHIFT	6
#define _TVMD_LSMD_MASK		0x3U
#define _TVMD_LSMD_SINGLE	2
// SCRCTL (p. 137): NBG0's bits 5-0 (VCSC 0, LSCX 1, LSCY 2, LZMX 3, LSS 5-4), NBG1's 13-8.
#define _SCRCTL_SHIFT_NBG1	8
#define _SCRCTL_SCREEN_MASK	0x3FU
// The mosaic's sizes (MZCTL, p. 118): 1 to 16 dots.
#define _MOSAIC_MAX		16

// Colour RAM (3.4, p. 43): 1024 RGB555 entries in mode 0, 2048 in mode 1, 1024 of 32 bits in mode 2 (RAMCTL CRMD,
// p. 45); two bytes an entry in modes 0 and 1, four in mode 2 (Figure 3.10, p. 44).
#define _CRAM_ENTRIES_MODE_0	1024
#define _CRAM_ENTRIES_MODE_1	2048
#define _CRAM_ENTRIES_MODE_2	1024
#define _CRAM_ENTRY_BYTES	2
#define _CRAM_ENTRY_BYTES_RGB888	4
//? The bits of a mode 2 entry the VDP2 ignores are Figure 3.9's shaded ones, a shading our copy lost: taken as
//? 30-24, between the colour calculation bit and blue. The layer writes the colours as the program gives them.

const plane_layer_config_t PLANE_LAYER_CONFIG_DEFAULT = {
	.cram_first = 0,
	.cram_count = _CRAM_ENTRIES_MODE_1,
	// dbgio's character pattern table at 7C000H, its page at 7E000H and the back screen table at 7FFFEH: the
	// top 4000H bytes of VRAM-B1.
	.reserved = { 0, 0, 0, 0x4000 },
	.cpu_banks = 0,
	// #125: VRAM-B1, under dbgio's bytes.
	.lines_bank = 3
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

// #309. The colour RAM entries of the mode the VDP2 is in, and the CPU address of entry n (Janus's setters take
// the colour RAM addresses as the mode lays them, vdp2_cram_offset_set and the pattern name's palette base).
static uint32_t
_cram_entries(void)
{
	static const uint16_t entries[VDP2_CRAM_MODES] = { _CRAM_ENTRIES_MODE_0, _CRAM_ENTRIES_MODE_1, _CRAM_ENTRIES_MODE_2 };
	const vdp2_cram_mode_t mode = vdp2_cram_mode_get();

	assert((mode < VDP2_CRAM_MODES) || !"plane: colour RAM mode 3 (3.4 names modes 0 to 2, p. 43)");
	return entries[mode];
}

static vdp2_cram_t
_cram_entry(uint32_t n)
{
	const uint32_t bytes = (vdp2_cram_mode_get() == VDP2_CRAM_MODE_2) ? _CRAM_ENTRY_BYTES_RGB888 : _CRAM_ENTRY_BYTES;

	return (vdp2_cram_t)VDP2_CRAM_ADDR(0) + n * bytes;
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
_tiles_bytes(const plane_t *plane)
{
	return (uint32_t)plane->tile_count * _tile_bytes(plane);
}

// #1067. The bytes the plan counts for a tile set. One larger than a bank ends in its last bank with the pages after
// it, which start aligned: up to `align`, the largest page's boundary or the largest plane of names'. A smaller one
// goes after the pages.
static uint32_t
_tiles_room(const plane_t *plane, uint32_t align)
{
	const uint32_t bytes = _tiles_bytes(plane);

	return (bytes <= PLANE_BANKS_BANK_SIZE) ? bytes : ((bytes + align - 1) & ~(align - 1));
}

static uint32_t
_page_bytes(const plane_t *plane, bool two_words)
{
	const uint32_t tiles = plane->big ? PLANE_PAGE_TILES_BIG : PLANE_PAGE_CELLS;

	return tiles * tiles * (two_words ? 4 : 2);
}

// #1143. The bytes of a plane's names: its pages.
static uint32_t
_names_bytes(const plane_state_t *state)
{
	return _page_bytes(state->plane, state->two_words) * state->pages;
}

// #1143. The boundary what follows a tile set larger than a bank needs: a plane of two pages of two-word names is
// 8000H bytes, past the largest page's 4000H. Every plane of one page leaves it at 4000H, as before.
static uint32_t
_names_align(const plane_layer_t *layer)
{
	uint32_t align = _PAGE_BYTES_MAX;

	for (int k = 0; k < PLANE_SCREENS; k++) {
		const plane_state_t * const state = &layer->nbg[k];

		if ((state->plane != NULL) && !state->plane->bitmap && (_names_bytes(state) > align)) {
			align = _names_bytes(state);
		}
	}
	return align;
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

// The pattern name rules are pattern_name.c's (#124 shares them with the rotation planes).
static uint32_t
_palette_number(const plane_t *plane, uint8_t palette)
{
	return pattern_name_palette_number(plane->colours, palette);
}

static bool
_one_word_allowed(const plane_t *plane)
{
	return pattern_name_one_word_allowed(plane->colours, plane->map,
	    (uint32_t)plane->map_width * plane->map_height);
}

static bool
_chars_share(const plane_t *plane, uint32_t first_char, uint32_t tile_chars)
{
	return pattern_name_chars_share(plane->big, plane->tile_count, first_char, tile_chars);
}

// #861. What is left of a jump of `jump` tiles, across or down, once the window has moved by whole periods. A map
// tile is at page tile (tile mod page side) and shows map entry (tile mod map side), so a window moved by a multiple
// of both sides holds the same entries: nothing is written for it. The period is their least common multiple; the
// page's side is a power of two, so their greatest common divisor is the lower of it and the map side's lowest set
// bit. What is left is the shorter way round, -period / 2 to period / 2: a map that scrolls left past its own edge
// goes on as it came.
static int32_t
_jump_rest(int32_t jump, int32_t map_side, int32_t page_side)
{
	const int32_t low = map_side & -map_side;
	const int32_t period = map_side * (page_side / ((low < page_side) ? low : page_side));

	return _mod(jump + (period / 2), period) - (period / 2);
}

// Writes map tiles [x0, x0 + w) x [y0, y0 + h) into the page at `pn` (its VRAM address), each at its page tile, the
// first one the map's entry (map_first, map_y), their names in one word or two (two_words is a constant in each of the
// two copies the compiler makes). What the plane fixes in a name is worked out once before the loops
// (pattern_name_fix), and the name of the entry before is kept while the entry is the same, as a sky's or a floor's are
// (#944). The map's remainder is the caller's for the first tile and row and goes round with them after: two divisions
// a tile were most of what one cost (#929). The page's tiles a side are 32 or 64, so its remainders are masks, a
// negative tile's too.
static inline void __always_inline
_window_names(const plane_state_t *state, const pattern_name_fixed_t *fixed, bool two_words, uint32_t pn, int32_t x0,
    int32_t y0, uint32_t map_first, uint32_t map_y, int32_t w, int32_t h)
{
	const plane_t * const plane = state->plane;
	const uint32_t map_width = plane->map_width;
	const uint32_t map_height = plane->map_height;
	const uint32_t page_width = (uint32_t)state->page_tiles;
	const uint32_t page_mask = page_width - 1;
	// The page's entries, a power of two: a row further is a page_width further, round.
	const uint32_t page_last = page_width * page_width - 1;
	const plane_cell_t *row = &plane->map[map_y * map_width];
	uint32_t page_row = ((uint32_t)y0 & page_mask) * page_width;
	volatile uint32_t * const page2 = (volatile uint32_t *)VDP2_VRAM_ADDR(0, pn);
	volatile uint16_t * const page1 = (volatile uint16_t *)VDP2_VRAM_ADDR(0, pn);
	plane_cell_t kept = row[map_first];
	uint32_t word = two_words ? pattern_name_two(fixed, kept) : pattern_name_one(fixed, kept);

	for (int32_t y = 0; y < h; y++) {
		uint32_t map_x = map_first;
		uint32_t page_x = (uint32_t)x0 & page_mask;

		for (int32_t x = 0; x < w; x++) {
			const plane_cell_t cell = row[map_x];

			if (cell != kept) {
				kept = cell;
				word = two_words ? pattern_name_two(fixed, cell) : pattern_name_one(fixed, cell);
			}
			if (two_words) {
				page2[page_row + page_x] = word;
			} else {
				page1[page_row + page_x] = (uint16_t)word;
			}
			if (++map_x == map_width) {
				map_x = 0;
			}
			page_x = (page_x + 1) & page_mask;
		}
		row += map_width;
		if (++map_y == map_height) {
			map_y = 0;
			row = plane->map;
		}
		page_row = (page_row + page_width) & page_last;
	}
}

// #1143. _window_names over the plane's pages: in a plane of two, the box is cut where it crosses from one page to the
// other (the page of a map tile x is bit 6 of it, bit 5 for 16x16 tiles), and each part is written in its page.
static inline void __always_inline
_window_pages(const plane_state_t *state, const pattern_name_fixed_t *fixed, bool two_words, int32_t x0, int32_t y0,
    uint32_t map_x, uint32_t map_y, int32_t w, int32_t h)
{
	if (state->pages == 1) {
		_window_names(state, fixed, two_words, state->pn_vram, x0, y0, map_x, map_y, w, h);
		return;
	}
	const uint32_t side = (uint32_t)state->page_tiles;
	const uint32_t page_bytes = side * side * (two_words ? 4 : 2);

	while (w > 0) {
		const int32_t rest = (int32_t)(side - ((uint32_t)x0 & (side - 1)));
		const int32_t part = (w < rest) ? w : rest;

		_window_names(state, fixed, two_words, state->pn_vram + (((uint32_t)x0 & side) ? page_bytes : 0), x0, y0,
		    map_x, map_y, part, h);
		x0 += part;
		w -= part;
		map_x += (uint32_t)part;
		while (map_x >= state->plane->map_width) {
			map_x -= state->plane->map_width;
		}
	}
}

// Writes map tiles [x0, x0 + w) x [y0, y0 + h) wherever the plane holds them. w and h are above 0.
static void
_window_write(const plane_state_t *state, int32_t x0, int32_t y0, int32_t w, int32_t h)
{
	const plane_t * const plane = state->plane;
	const pattern_name_fixed_t fixed = pattern_name_fix(plane->colours, plane->big, state->first_char,
	    state->tile_chars);
	const uint32_t map_x = (uint32_t)_mod(x0, (int32_t)plane->map_width);
	const uint32_t map_y = (uint32_t)_mod(y0, (int32_t)plane->map_height);

	if (state->two_words) {
		_window_pages(state, &fixed, true, x0, y0, map_x, map_y, w, h);
	} else {
		_window_pages(state, &fixed, false, x0, y0, map_x, map_y, w, h);
	}
}

// #1143. plane_map_update's writer: the names of a box of the map's entries (`from`, a row every map_width) at the
// plane's tiles (x, y) and on, cut where it crosses a page. A box is a few tiles, so it has no kept name and none of
// the streaming's rounds of the map: what a call costs is mostly what it writes.
static inline void __always_inline
_box_names(const plane_state_t *state, const pattern_name_fixed_t *fixed, bool two_words, uint32_t x, uint32_t y,
    const plane_cell_t *from, uint32_t w, uint32_t h)
{
	const uint32_t side = (uint32_t)state->page_tiles;
	const uint32_t mask = side - 1;
	const uint32_t last = side * side - 1;
	const uint32_t stride = state->plane->map_width;
	// The second page's bit of a plane tile across, 0 in a plane of one page.
	const uint32_t second = (state->pages == _PAGES_WIDE) ? side : 0;
	const uint32_t first_row = (y & mask) * side;

	while (w > 0) {
		const uint32_t column = x & mask;
		const uint32_t part = (w < (side - column)) ? w : (side - column);
		const uint32_t pn = state->pn_vram + ((x & second) ? (side * side * (two_words ? 4 : 2)) : 0);
		const plane_cell_t *row = from;
		uint32_t page_row = first_row;

		for (uint32_t lines = h; lines > 0; lines--) {
			if (two_words) {
				volatile uint32_t *to = (volatile uint32_t *)VDP2_VRAM_ADDR(0, pn) + page_row + column;

				for (uint32_t i = 0; i < part; i++) {
					*to++ = pattern_name_two(fixed, row[i]);
				}
			} else {
				volatile uint16_t *to = (volatile uint16_t *)VDP2_VRAM_ADDR(0, pn) + page_row + column;

				for (uint32_t i = 0; i < part; i++) {
					*to++ = (uint16_t)pattern_name_one(fixed, row[i]);
				}
			}
			row += stride;
			page_row = (page_row + side) & last;
		}
		x += part;
		from += part;
		w -= part;
	}
}

// #1143. Where the window's first tile is in the map, kept for plane_map_update, which then divides nothing.
static void
_window_at(plane_state_t *state, int32_t x, int32_t y)
{
	state->window_x = x;
	state->window_y = y;
	state->window_map_x = (uint16_t)_mod(x, (int32_t)state->plane->map_width);
	state->window_map_y = (uint16_t)_mod(y, (int32_t)state->plane->map_height);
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

// bytes: a multiple of 4.
static void
_zero(uint32_t vram, uint32_t bytes)
{
	volatile uint32_t * const clear = (volatile uint32_t *)VDP2_VRAM_ADDR(0, vram);

	for (uint32_t i = 0; i < (bytes / 4); i++) {
		clear[i] = 0;
	}
}

// _box_names in one word and in two, each a function of its own: inlined in plane_map_update it shared its registers
// with the loops over the copies, and a call spent its time on the stack.
static void __noinline
_box_names_one(const plane_state_t *state, const pattern_name_fixed_t *fixed, uint32_t x, uint32_t y,
    const plane_cell_t *from, uint32_t w, uint32_t h)
{
	_box_names(state, fixed, false, x, y, from, w, h);
}

static void __noinline
_box_names_two(const plane_state_t *state, const pattern_name_fixed_t *fixed, uint32_t x, uint32_t y,
    const plane_cell_t *from, uint32_t w, uint32_t h)
{
	_box_names(state, fixed, true, x, y, from, w, h);
}

// #125. Whether the plane shows rows or columns its scroll's window doesn't hold, and whether its map fills its page.
static bool
_moves_rows(const plane_t *plane)
{
	return plane->line_scroll || plane->column_scroll || (plane->reduction > 1);
}

static bool
_page_whole(const plane_t *plane)
{
	const uint32_t page = plane->big ? PLANE_PAGE_TILES_BIG : PLANE_PAGE_CELLS;

	return plane->bitmap || (((page % plane->map_width) == 0) && ((page % plane->map_height) == 0));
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
	// #125: the reduction, the line scroll and the vertical cell scroll are NBG0's and NBG1's (pp. 129, 131).
	assert(((plane->reduction <= 1) || (plane->reduction == _REDUCTION_HALF) ||
	    (plane->reduction == _REDUCTION_QUARTER)) || !"plane: a reduction other than none, 1/2 or 1/4 (ZMCTL)");
	assert((k <= 1) || !_moves_rows(plane) ||
	    !"plane: a reduction, line scroll or cell scroll on NBG2 or NBG3 (NBG0 and NBG1 only, p. 129, p. 131)");
	assert((plane->priority <= 7) || !"plane: a priority above 7");
	if (_PALETTE_SIZE[plane->colours] != 0) {
		const bool rgb888 = (vdp2_cram_mode_get() == VDP2_CRAM_MODE_2);

		// #309: 3.4 (p. 43) gives mode 2 1024 colours, and in it a 2048-colour dot reads 1024 (Table 4.1's note,
		// p. 53): the layer's 2048-colour palette is mode 1's. Mode 0's are as few, and the fit below refused them.
		assert((plane->colours != PLANE_BANKS_COLOURS_2048) || (vdp2_cram_mode_get() == VDP2_CRAM_MODE_1) ||
		    !"plane: 2048 colours in colour RAM mode 0 or 2 (1024 colours there, Table 4.1's note)");
		assert(!rgb888 || ((plane->palettes32 != NULL) && (plane->palettes == NULL)) ||
		    !"plane: colour RAM mode 2 takes 32-bit palettes (palettes32, Figure 3.9)");
		assert(rgb888 || (plane->palettes32 == NULL) ||
		    !"plane: 32-bit palettes (palettes32) and colour RAM not in mode 2 (Figure 3.9)");
		assert((((plane->palettes != NULL) || (plane->palettes32 != NULL)) && (plane->palette_count > 0)) ||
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
	assert((plane->tile_count > 0) || !"plane: cells and no tiles");
	assert((_tiles_bytes(plane) <= (PLANE_BANKS_BANKS * PLANE_BANKS_BANK_SIZE)) ||
	    !"plane: a tile set larger than the VDP2's VRAM");
	assert(((plane->map != NULL) && (plane->map_width > 0) && (plane->map_height > 0)) ||
	    !"plane: cells and no map");
	// #125: a plane whose rows or columns leave its scroll's window has its whole map in its page.
	assert(!(_moves_rows(plane)) || _page_whole(plane) ||
	    !"plane: a line scroll, cell scroll or reduction needs a map that fills its page (a side dividing it)");
	const uint32_t dots = plane->big ? PLANE_TILE_DOTS_BIG : PLANE_CELL_DOTS;
	const uint32_t page = plane->big ? PLANE_PAGE_TILES_BIG : PLANE_PAGE_CELLS;

	// A map that fills its page whole is in the page whatever the scroll, so the screen may be wider or taller than
	// a page (640 and 704 dots, #126): the page repeats over the plane's four planes (scroll_plane.h). One that
	// doesn't takes a plane of two pages across where the screen is wider than a page's window (#1143).
	assert(_page_whole(plane) || ((width / dots + 1) <= (page * _PAGES_WIDE)) ||
	    !"plane: the screen is wider than two pages' window");
	assert(_page_whole(plane) || ((height / dots + 1) <= page) || !"plane: the screen is taller than a page's window");
	const uint32_t entries = (uint32_t)plane->map_width * plane->map_height;

	for (uint32_t i = 0; i < entries; i++) {
		assert((PLANE_CELL_TILE(plane->map[i]) < plane->tile_count) || !"plane: a map entry past the tile set");
		assert((_PALETTE_SIZE[plane->colours] == 0) || (PLANE_CELL_PALETTE(plane->map[i]) < plane->palette_count) ||
		    !"plane: a map entry past the palettes");
	}
}

// #1067. The planes that say another's tile set, once all are in the layer.
static void
_shared_check(const plane_layer_t *layer)
{
	for (int k = 0; k < PLANE_SCREENS; k++) {
		const plane_t * const plane = layer->nbg[k].plane;

		if ((plane == NULL) || (plane->cg_shared == 0)) {
			continue;
		}
		const int from = plane->cg_shared - 1;
		const plane_t * const owner = (from < k) ? layer->nbg[from].plane : NULL;

		(void)owner;	// only the asserts read it
		assert(!plane->bitmap || !"plane: a bit map shares no tile set (plane_t.cg_shared)");
		assert(((owner != NULL) && !owner->bitmap && (owner->cg_shared == 0)) ||
		    !"plane: a tile set shared with no earlier plane that has one of its own (plane_t.cg_shared)");
		assert((_tiles_bytes(plane) <= _tiles_bytes(owner)) || !"plane: more bytes of tiles than the set it shares has");
	}
}

// #125. The vertical cell scroll table's bytes: a 32-bit entry a column a screen that takes it.
static uint32_t
_columns(const plane_layer_t *layer)
{
	return (uint32_t)layer->width / _COLUMN_DOTS + 1;
}

static uint32_t
_columns_bytes(const plane_layer_t *layer)
{
	uint32_t screens = 0;

	for (int k = 0; k < 2; k++) {
		screens += ((layer->nbg[k].plane != NULL) && layer->nbg[k].plane->column_scroll) ? 1 : 0;
	}
	return screens * _columns(layer) * _LINE_ENTRY_BYTES;
}

// #125. A line scroll table's room: three fields a display line.
static uint32_t
_lines_room(const plane_layer_t *layer)
{
	return (uint32_t)layer->height * _LINE_FIELDS * _LINE_ENTRY_BYTES;
}

static uint32_t
_lines_bytes(const plane_layer_t *layer)
{
	uint32_t screens = 0;

	for (int k = 0; k < 2; k++) {
		screens += ((layer->nbg[k].plane != NULL) && layer->nbg[k].plane->line_scroll) ? 1 : 0;
	}
	return screens * _lines_room(layer);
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
		s->reduction = (plane->reduction > 1) ? plane->reduction : 1;
		s->vcs = plane->column_scroll;
		s->pn_bank = plane->pn_bank;
		s->cg_bank = plane->cg_bank;
		s->cg_shared = plane->cg_shared;
		if (plane->bitmap) {
			// Its own bytes: plane_banks starts a bit map at its bank's start, one a bank (Table 4.11, p. 97's
			// 20000H boundary), and plans other data, or the bytes a program keeps, after it in its last bank
			// (#214). _place() puts it there first.
			s->cg_size = _bitmap_bytes(plane);
		} else {
			s->pn_size = _names_bytes(state);
			s->cg_size = _tiles_room(plane, _names_align(layer));
		}
	}
	// Four timings a cycle in high resolution and on the exclusive monitor, HRESO 010B to 111B (p. 31: "the
	// high-resolution or special monitor mode"; #128: the exclusive 320 and 352 were planned with eight).
	screens->hires = ((vdp2_regs_get()->tvmd & _TVMD_HRESO_MASK) >= _TVMD_HRESO_HIGH);
	screens->vcs_bank = PLANE_BANKS_ANY;
	screens->vcs_size = _columns_bytes(layer);
	screens->cpu_banks = config->cpu_banks;
	// dbgio's NBG3 is planned with the planes while it is started (#345).
	screens->dbgio = dbgio_vdp2_default_started();
	// The bytes the program keeps (or dbgio's, #345) and, under them in their bank, #125's line scroll tables: the plan goes
	// around both, or refuses the planes that don't fit (#179).
	const uint32_t lines = _lines_bytes(layer);

	assert((lines == 0) || (config->lines_bank < PLANE_BANKS_BANKS));
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		screens->reserved[b] = plane_banks_kept((uint8_t)b, config->reserved[b]) + (((lines != 0) && (b == config->lines_bank)) ? lines : 0);
	}
	const plane_banks_fail_t fail = set ? plane_banks_set(screens, &layer->plan) :
	    plane_banks_work_out(screens, &layer->plan);

	// A refusal stops plane_banks_set with its own assert; work_out's is the same set of screens.
	if (fail.lack != PLANE_BANKS_FED) {
		(void)plane_banks_set(screens, &layer->plan);
	}
}

// #1067. Whether the plane has a tile set of its own larger than a bank.
static bool
_starts_bank(const plane_t *plane)
{
	return (plane->cg_shared == 0) && (_tiles_bytes(plane) > PLANE_BANKS_BANK_SIZE);
}

// Places the data in its banks (scroll_plane.h): returns the bytes each bank holds.
static void
_place(plane_layer_t *layer, uint32_t used[PLANE_BANKS_BANKS])
{
	memset(used, 0, sizeof(uint32_t) * PLANE_BANKS_BANKS);
	// Bit maps first (Table 4.11, p. 97) and the tile sets larger than a bank (#1067), each from its bank's start; the
	// rest of its last bank follows it.
	for (int k = 0; k < PLANE_SCREENS; k++) {
		plane_state_t * const state = &layer->nbg[k];

		if ((state->plane == NULL) || (!state->plane->bitmap && !_starts_bank(state->plane))) {
			continue;
		}
		const uint8_t b = layer->plan.cg_bank[k];
		uint32_t left = state->plane->bitmap ? _bitmap_bytes(state->plane) :
		    _tiles_room(state->plane, _names_align(layer));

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
				sizes[k] = _names_bytes(state);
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
		if (state->plane->cg_shared != 0) {
			// An earlier screen's, placed by now.
			state->cg_vram = layer->nbg[state->plane->cg_shared - 1].cg_vram;
		} else if (!_starts_bank(state->plane)) {
			const uint8_t b = layer->plan.cg_bank[k];

			state->cg_vram = (uint32_t)b * PLANE_BANKS_BANK_SIZE + used[b];
			used[b] += _tiles_bytes(state->plane);
		}
		state->tile_chars = (uint16_t)(_tile_bytes(state->plane) / _CHAR_UNIT);
		state->first_char = (uint16_t)((state->cg_vram / _CHAR_UNIT) & _CHAR_MASK);
	}
	// #125: the vertical cell scroll table, after the tile sets in its bank.
	layer->columns_screens = 0;
	for (int k = 0; k < 2; k++) {
		if ((layer->nbg[k].plane != NULL) && layer->nbg[k].plane->column_scroll) {
			layer->columns_screens |= (uint8_t)(1U << k);
		}
	}
	if (layer->columns_screens != 0) {
		const uint8_t b = layer->plan.vcs_bank;

		layer->columns_vram = (uint32_t)b * PLANE_BANKS_BANK_SIZE + used[b];
		used[b] += _columns_bytes(layer);
	}
}

static void
_cram_place(plane_layer_t *layer, const plane_layer_config_t *config)
{
	const uint32_t entries = _cram_entries();
	uint32_t next = config->cram_first;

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
	// The colour RAM the palettes take, told before plane_layer_set writes them: it stops on dbgio's colours while
	// dbgio is started, and a dbgio started later stops on theirs (dbgio.h, #355). No palettes give it all back.
	dbgio_vdp2_cram_claim(DBGIO_VDP2_CRAM_PLANES, _cram_entry(config->cram_first), _cram_entry(next));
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
	_shared_check(layer);
	for (int k = 0; k < PLANE_SCREENS; k++) {
		plane_state_t * const state = &layer->nbg[k];

		if ((state->plane != NULL) && !state->plane->bitmap) {
			const uint32_t dots = state->plane->big ? PLANE_TILE_DOTS_BIG : PLANE_CELL_DOTS;

			state->two_words = !_one_word_allowed(state->plane);
			state->page_tiles = (uint8_t)(state->plane->big ? PLANE_PAGE_TILES_BIG : PLANE_PAGE_CELLS);
			const uint32_t span_x = layer->width / dots + 1;
			const uint32_t span_y = layer->height / dots + 1;

			// #1143: two pages across where one page's window doesn't hold the screen and the map has to stream.
			state->pages = (uint8_t)((!_page_whole(state->plane) && (span_x > state->page_tiles)) ? _PAGES_WIDE : 1);
			const uint32_t window = (uint32_t)state->page_tiles * state->pages;

			// A screen wider or taller than the page (#126, a page-whole map only) takes no margin.
			state->margin_x = (uint8_t)((window > span_x) ? ((window - span_x) / 2) : 0);
			state->margin_y = (uint8_t)((state->page_tiles > span_y) ? ((state->page_tiles - span_y) / 2) : 0);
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
	// #125: the line scroll tables at the end of their bank, under its reserved bytes, NBG0's then NBG1's.
	// The plan left them their room (_plan), so no data of the planes reaches them.
	const uint32_t lines = _lines_bytes(layer);

	if (lines != 0) {
		uint32_t at = ((uint32_t)config->lines_bank + 1) * PLANE_BANKS_BANK_SIZE -
		    plane_banks_kept(config->lines_bank, config->reserved[config->lines_bank]) - lines;

		for (int k = 0; k < 2; k++) {
			if ((layer->nbg[k].plane != NULL) && layer->nbg[k].plane->line_scroll) {
				layer->nbg[k].lines_vram = at;
				at += _lines_room(layer);
			}
		}
	}
	_cram_place(layer, config);

	const vdp2_scrn_disp_t shown = vdp2_scrn_display_get();
	uint16_t disp = (uint16_t)shown;

	for (int k = 0; k < PLANE_SCREENS; k++) {
		// dbgio's screen is on or off as dbgio has it (#345).
		if ((k == PLANE_BANKS_DBGIO_SCREEN) && dbgio_vdp2_default_started()) {
			continue;
		}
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
			const uint32_t colours = (uint32_t)plane->palette_count * _PALETTE_SIZE[plane->colours];

			// A long word an entry in mode 2, a word in modes 0 and 1 (Figure 3.10, p. 44); the CPU reaches colour
			// RAM in words and long words only (1.2, p. 3).
			if (plane->palettes32 != NULL) {
				volatile uint32_t * const cram = (volatile uint32_t *)(uintptr_t)_cram_entry(state->cram_region);

				for (uint32_t i = 0; i < colours; i++) {
					cram[i] = plane->palettes32[i];
				}
			} else {
				volatile uint16_t * const cram = (volatile uint16_t *)(uintptr_t)_cram_entry(state->cram_region);

				for (uint32_t i = 0; i < colours; i++) {
					cram[i] = plane->palettes[i];
				}
			}
			vdp2_cram_offset_set(plane->screen, _cram_entry(state->cram_region));
		} else {
			vdp2_cram_offset_set(plane->screen, _cram_entry(0));
		}
		if (plane->bitmap) {
			const uint8_t size = _bitmap_size(plane);
			const uint32_t stride = (uint32_t)_BITMAP_W[size] * _BITS[plane->colours] / 8;
			const uint32_t row = (uint32_t)plane->picture_width * _BITS[plane->colours] / 8;
			_zero(state->cg_vram, _bitmap_bytes(plane));
			for (uint32_t y = 0; (plane->picture != NULL) && (y < plane->picture_height); y++) {
				_copy16(state->cg_vram + y * stride, (const uint8_t *)plane->picture + y * row, row);
			}
			const vdp2_scrn_bitmap_format_t format = {
				.scroll_screen = plane->screen,
				.ccc = (vdp2_scrn_ccc_t)plane->colours,
				.bitmap_size = _BITMAP_SIZE[size],
				.palette_base = _cram_entry(0),
				.bitmap_base = VDP2_VRAM_ADDR(0, state->cg_vram)
			};

			vdp2_scrn_bitmap_format_set(&format);
		} else {
			if (plane->cg_shared != 0) {
				// Written with its own plane, an earlier screen's (#1067).
			} else if (plane->tiles != NULL) {
				_copy16(state->cg_vram, plane->tiles, _tiles_bytes(plane));
			} else {
				_zero(state->cg_vram, _tiles_bytes(plane));
			}
			// The supplement's palette bits 6-4 (16 colours) come, in Janus, from the palette base's palette
			// number: the map's shared bits, as a colour RAM address of that palette number (in the mode's layout:
			// Janus reads mode 2's at four bytes an entry, #309).
			const uint32_t high = _palette_number(plane, PLANE_CELL_PALETTE(plane->map[0])) & _SUPPLEMENT_PALETTE;
			const vdp2_scrn_cell_format_t format = {
				.scroll_screen = plane->screen,
				.ccc = (vdp2_scrn_ccc_t)plane->colours,
				.char_size = plane->big ? VDP2_SCRN_CHAR_SIZE_2X2 : VDP2_SCRN_CHAR_SIZE_1X1,
				.pnd_size = state->two_words ? 2 : 1,
				.aux_mode = VDP2_SCRN_AUX_MODE_0,
				.plane_size = (state->pages == _PAGES_WIDE) ? VDP2_SCRN_PLANE_SIZE_2X1 : VDP2_SCRN_PLANE_SIZE_1X1,
				.cpd_base = VDP2_VRAM_ADDR(0, state->cg_vram),
				.palette_base = _cram_entry(high * _PALETTE_SIZE[PLANE_BANKS_COLOURS_16])
			};
			const vdp2_scrn_normal_map_t map = {
				.plane_a = VDP2_VRAM_ADDR(0, state->pn_vram),
				.plane_b = VDP2_VRAM_ADDR(0, state->pn_vram),
				.plane_c = VDP2_VRAM_ADDR(0, state->pn_vram),
				.plane_d = VDP2_VRAM_ADDR(0, state->pn_vram)
			};

			vdp2_scrn_cell_format_set(&format, &map);
			_window_at(state, -(int32_t)state->margin_x, -(int32_t)state->margin_y);
			_window_write(state, state->window_x, state->window_y, (int32_t)state->page_tiles * state->pages,
			    state->page_tiles);
		}
		// #125: NBG0's and NBG1's reduction designation, increments of 1, no line scroll and the cell scroll's
		// table at zero.
		if (k <= 1) {
			const vdp2_scrn_reduction_t designation = (plane->reduction == _REDUCTION_QUARTER) ?
			    VDP2_SCRN_REDUCTION_QUARTER : ((plane->reduction == _REDUCTION_HALF) ? VDP2_SCRN_REDUCTION_HALF :
			    VDP2_SCRN_REDUCTION_NONE);
			const fix16_vec2_t one = { .x = FIX16(1.0), .y = FIX16(1.0) };
			vdp2_ioregs_t * const regs = vdp2_regs_get();

			vdp2_scrn_reduction_set(plane->screen, designation);
			vdp2_scrn_reduction_xy_set(plane->screen, &one);
			state->zoom_x = FIX16(1.0);
			state->zoom_y = FIX16(1.0);
			regs->scrctl &= (uint16_t)~(_SCRCTL_SCREEN_MASK << (k * _SCRCTL_SHIFT_NBG1));
			if (plane->column_scroll) {
				const vdp2_scrn_vcs_format_t vcs = {
					.scroll_screen = plane->screen,
					.table_base = VDP2_VRAM_ADDR(0, layer->columns_vram)
				};

				vdp2_scrn_vcs_set(&vcs);
			}
		}
		vdp2_scrn_priority_set(plane->screen, plane->priority);
		vdp2_scrn_scroll_x_set(plane->screen, 0);
		vdp2_scrn_scroll_y_set(plane->screen, 0);
		disp |= (uint16_t)((1U << k) | (plane->opaque ? (0x0100U << k) : 0));
	}
	vdp2_scrn_display_set((vdp2_scrn_disp_t)disp);
	for (uint32_t i = 0; i < (_columns_bytes(layer) / _LINE_ENTRY_BYTES); i++) {
		((volatile uint32_t *)VDP2_VRAM_ADDR(0, layer->columns_vram))[i] = 0;
	}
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
	// The window's tiles across and down: the plane's pages (#1143).
	const int32_t pt = state->page_tiles;
	const int32_t ptx = pt * state->pages;
	// Each side a constant, so its division is a shift: by a side read at run time it is libgcc's loop, twice a frame
	// for each plane that scrolls (#929).
	const int32_t nx = (plane->big ? _floor_div(_dots(x), PLANE_TILE_DOTS_BIG) :
	    _floor_div(_dots(x), PLANE_CELL_DOTS)) - state->margin_x;
	const int32_t ny = (plane->big ? _floor_div(_dots(y), PLANE_TILE_DOTS_BIG) :
	    _floor_div(_dots(y), PLANE_CELL_DOTS)) - state->margin_y;
	int32_t dx = nx - state->window_x;
	int32_t dy = ny - state->window_y;

	// Only a jump pays for the divisions: a scroll of under a page never gets here.
	if ((dx >= ptx) || (dx <= -ptx)) {
		dx = _jump_rest(dx, plane->map_width, ptx);
	}
	if ((dy >= pt) || (dy <= -pt)) {
		dy = _jump_rest(dy, plane->map_height, pt);
	}
	if ((dx >= ptx) || (dx <= -ptx) || (dy >= pt) || (dy <= -pt)) {
		_window_write(state, nx, ny, ptx, pt);
	} else {
		// The columns that enter, over the new window's rows; then the rows that enter, over its columns. The
		// window they enter is the one before, moved by whole periods: it starts at nx - dx, ny - dy.
		if (dx > 0) {
			_window_write(state, nx - dx + ptx, ny, dx, pt);
		} else if (dx < 0) {
			_window_write(state, nx, ny, -dx, pt);
		}
		if (dy > 0) {
			_window_write(state, nx, ny - dy + pt, ptx, dy);
		} else if (dy < 0) {
			_window_write(state, nx, ny, ptx, -dy);
		}
	}
	if ((nx != state->window_x) || (ny != state->window_y)) {
		_window_at(state, nx, ny);
	}
}

void
plane_map_update(plane_layer_t *layer, vdp2_scrn_t screen, uint16_t column, uint16_t row, uint16_t width,
    uint16_t height)
{
	assert(layer != NULL);
	const plane_state_t * const state = &layer->nbg[_screen_index(screen)];
	const plane_t * const plane = state->plane;

	assert((plane != NULL) || !"plane: no plane on that screen");
	assert(!plane->bitmap || !"plane: a bit map has no map");
	assert(((((uint32_t)column + width) <= plane->map_width) && (((uint32_t)row + height) <= plane->map_height)) ||
	    !"plane: a box outside the map");
	const int32_t right = state->window_x + (int32_t)state->page_tiles * state->pages;
	const int32_t bottom = state->window_y + state->page_tiles;
	// The map repeats past its edges, so the window holds the box once each map_width x map_height tiles: from the copy
	// that starts at the window's first tile or before it, what the window has of each. The window's first tile in the
	// map is kept (_window_at), so a box's place takes no division: a program that changes hundreds of small boxes a
	// frame pays the writes (#1143). Each copy's first tile in the map is the box's, further by what the window cuts.
	int32_t before_x = (int32_t)state->window_map_x - column;
	int32_t before_y = (int32_t)state->window_map_y - row;

	before_x += (before_x < 0) ? plane->map_width : 0;
	before_y += (before_y < 0) ? plane->map_height : 0;
	const pattern_name_fixed_t fixed = pattern_name_fix(plane->colours, plane->big, state->first_char,
	    state->tile_chars);

	for (int32_t y = state->window_y - before_y; y < bottom; y += plane->map_height) {
		const int32_t y0 = (y > state->window_y) ? y : state->window_y;
		const int32_t y1 = ((y + height) < bottom) ? (y + height) : bottom;

		for (int32_t x = state->window_x - before_x; (x < right) && (y0 < y1); x += plane->map_width) {
			const int32_t x0 = (x > state->window_x) ? x : state->window_x;
			const int32_t x1 = ((x + width) < right) ? (x + width) : right;

			if (x0 >= x1) {
				continue;
			}
			const plane_cell_t * const from = &plane->map[((uint32_t)(row + (y0 - y)) * plane->map_width) +
			    (uint32_t)(column + (x0 - x))];

			(state->two_words ? _box_names_two : _box_names_one)(state, &fixed, (uint32_t)x0, (uint32_t)y0, from,
			    (uint32_t)(x1 - x0), (uint32_t)(y1 - y0));
		}
	}
}

// #125.
static plane_state_t *
_effect_state(plane_layer_t *layer, vdp2_scrn_t screen)
{
	assert(layer != NULL);
	assert(((screen == VDP2_SCRN_NBG0) || (screen == VDP2_SCRN_NBG1)) ||
	    !"plane: the zoom, line scroll and cell scroll are NBG0's and NBG1's");
	plane_state_t * const state = &layer->nbg[_screen_index(screen)];

	assert((state->plane != NULL) || !"plane: no plane on that screen");
	return state;
}

// The furthest horizontal increment the plane's ZMCTL designation allows (p. 129).
static fix16_t
_zoom_x_limit(const plane_t *plane)
{
	return (fix16_t)((plane->reduction > 1) ? plane->reduction : 1) * FIX16(1.0);
}

void
plane_zoom_set(plane_layer_t *layer, vdp2_scrn_t screen, fix16_t x, fix16_t y)
{
	plane_state_t * const state = _effect_state(layer, screen);
	const plane_t * const plane = state->plane;

	assert(((x >= _ZOOM_STEP) && (y >= _ZOOM_STEP)) || !"plane: a coordinate increment under 1/256");
	assert(((x < _ZOOM_LIMIT) && (y < _ZOOM_LIMIT)) || !"plane: a coordinate increment of 8 or more (3 bits)");
	assert((x <= _zoom_x_limit(plane)) ||
	    !"plane: a horizontal reduction past the plane's ZMCTL designation (p. 129)");
	assert(((y <= FIX16(1.0)) || _page_whole(plane)) ||
	    !"plane: a vertical reduction needs a map that fills its page");
	const fix16_vec2_t zoom = { .x = x, .y = y };

	vdp2_scrn_reduction_xy_set(screen, &zoom);
	state->zoom_x = x;
	state->zoom_y = y;
}

// One value of every line into the line table: entry longwords from one line's to the next.
static void
_lines_column_write(volatile uint32_t *table, uint32_t entry, const fix16_t *values, uint32_t count, uint32_t mask)
{
	for (uint32_t i = 0; i < count; i++) {
		*table = (uint32_t)values[i] & mask;
		table += entry;
	}
}

void
plane_lines_set(plane_layer_t *layer, vdp2_scrn_t screen, const plane_lines_t *lines)
{
	plane_state_t * const state = _effect_state(layer, screen);
	const plane_t * const plane = state->plane;
	const int k = _screen_index(screen);
	vdp2_ioregs_t * const regs = vdp2_regs_get();

	assert(plane->line_scroll || !"plane: no line scroll table for the plane (plane_t.line_scroll)");
	if ((lines == NULL) || ((lines->x == NULL) && (lines->y == NULL) && (lines->zoom == NULL))) {
		// Everything of the screen's but its cell scroll bit (VCSC, bit 0).
		regs->scrctl &= (uint16_t)~((_SCRCTL_SCREEN_MASK & ~1U) << (k * _SCRCTL_SHIFT_NBG1));
		return;
	}
	assert((lines->interval <= 3) || !"plane: a line scroll interval past NxLSS's 3 (p. 137)");
	const uint32_t lsmd = ((uint32_t)regs->tvmd >> _TVMD_LSMD_SHIFT) & _TVMD_LSMD_MASK;
	const uint32_t per = (uint32_t)((lsmd == _TVMD_LSMD_SINGLE) ? 2 : 1) << lines->interval;
	const uint32_t count = ((uint32_t)layer->height + per - 1) / per;
	volatile uint32_t * const table = (volatile uint32_t *)VDP2_VRAM_ADDR(0, state->lines_vram);
	// A line's entry has the values given, in this order; each is written down its own column, so no line asks which
	// there are (#929).
	const uint32_t entry = ((lines->x != NULL) ? 1U : 0U) + ((lines->y != NULL) ? 1U : 0U) +
	    ((lines->zoom != NULL) ? 1U : 0U);
	uint32_t at = 0;

	if (lines->x != NULL) {
		_lines_column_write(&table[at++], entry, lines->x, count, _LINE_SCROLL_MASK);
	}
	if (lines->y != NULL) {
		_lines_column_write(&table[at++], entry, lines->y, count, _LINE_SCROLL_MASK);
	}
	if (lines->zoom != NULL) {
		const fix16_t limit = _zoom_x_limit(plane);

		(void)limit;	// only the assert reads it
		for (uint32_t i = 0; i < count; i++) {
			assert(((lines->zoom[i] >= _ZOOM_STEP) && (lines->zoom[i] <= limit)) ||
			    !"plane: a line's horizontal increment under 1/256 or past the ZMCTL designation (p. 129)");
		}
		_lines_column_write(&table[at++], entry, lines->zoom, count, _LINE_ZOOM_MASK);
	}
	const vdp2_scrn_ls_format_t format = {
		.scroll_screen = screen,
		.table_base = VDP2_VRAM_ADDR(0, state->lines_vram),
		.interval = (uint8_t)(1U << lines->interval),
		.type = (vdp2_scrn_ls_type_t)(((lines->x != NULL) ? VDP2_SCRN_LS_TYPE_HORZ : 0) |
		    ((lines->y != NULL) ? VDP2_SCRN_LS_TYPE_VERT : 0) | ((lines->zoom != NULL) ? VDP2_SCRN_LS_TYPE_ZOOM_HORZ : 0))
	};

	vdp2_scrn_ls_set(&format);
}

void
plane_columns_set(plane_layer_t *layer, vdp2_scrn_t screen, const fix16_t *values)
{
	plane_state_t * const state = _effect_state(layer, screen);
	const int k = _screen_index(screen);

	assert(state->plane->column_scroll || !"plane: no cell scroll for the plane (plane_t.column_scroll)");
	assert(values != NULL);
	const uint32_t both = (layer->columns_screens == 3) ? 2 : 1;
	const uint32_t slot = ((both == 2) && (k == 1)) ? 1 : 0;
	volatile uint32_t * const table = (volatile uint32_t *)VDP2_VRAM_ADDR(0, layer->columns_vram);

	for (uint32_t c = 0; c < _columns(layer); c++) {
		table[c * both + slot] = (uint32_t)values[c] & _LINE_SCROLL_MASK;
	}
}

void
plane_mosaic_set(plane_layer_t *layer, uint8_t screens, uint8_t h, uint8_t v)
{
	assert(layer != NULL);
	assert(((h >= 1) && (h <= _MOSAIC_MAX) && (v >= 1) && (v <= _MOSAIC_MAX)) ||
	    !"plane: a mosaic size outside 1 to 16 dots (MZCTL, p. 118)");
	for (int k = 0; k < 2; k++) {
		const plane_t * const plane = layer->nbg[k].plane;

		assert(((screens & (1U << k)) == 0) || (plane == NULL) || !plane->column_scroll ||
		    !"plane: the mosaic and the cell scroll on one screen (p. 117)");
	}
	vdp2_scrn_mosaic_set((vdp2_scrn_t)(screens & (VDP2_SCRN_NBG0 | VDP2_SCRN_NBG1 | VDP2_SCRN_NBG2 |
	    VDP2_SCRN_NBG3 | VDP2_SCRN_RBG0)));
	vdp2_scrn_mosaic_horizontal_set(h);
	vdp2_scrn_mosaic_vertical_set(v);
}

vdp2_vram_t
plane_vram_get(const plane_layer_t *layer, vdp2_scrn_t screen)
{
	assert(layer != NULL);
	const plane_state_t * const state = &layer->nbg[_screen_index(screen)];

	assert((state->plane != NULL) || !"plane: no plane on that screen");
	return VDP2_VRAM_ADDR(0, state->cg_vram);
}

// #388's include is here and not with the others: a line added above would move the __LINE__ of every
// assert below it, and a program that doesn't use what follows has to stay the same byte for byte.
#include <vdp2/usage.h>

// #388: the pieces as _place and plane_layer_set put them. The colour RAM isn't added: the palettes' is what
// _cram_place told dbgio_vdp2_cram_claim, which vdp2_usage_get reads.
bool
plane_layer_usage_add(const plane_layer_t *layer)
{
	assert(layer != NULL);

	bool kept = true;

	vdp2_usage_clear(layer);
	for (int k = 0; k < PLANE_SCREENS; k++) {
		const plane_state_t * const state = &layer->nbg[k];
		const plane_t * const plane = state->plane;

		if (plane == NULL) {
			continue;
		}
		if (plane->bitmap) {
			kept = vdp2_usage_add(layer, VDP2_USAGE_VRAM, state->cg_vram, _bitmap_bytes(plane)) && kept;
		} else {
			kept = vdp2_usage_add(layer, VDP2_USAGE_VRAM, state->pn_vram, _names_bytes(state)) && kept;
			if (plane->cg_shared == 0) {
				kept = vdp2_usage_add(layer, VDP2_USAGE_VRAM, state->cg_vram, _tiles_bytes(plane)) && kept;
			}
		}
		if ((k < 2) && plane->line_scroll) {
			kept = vdp2_usage_add(layer, VDP2_USAGE_VRAM, state->lines_vram, _lines_room(layer)) && kept;
		}
	}
	if (layer->columns_screens != 0) {
		kept = vdp2_usage_add(layer, VDP2_USAGE_VRAM, layer->columns_vram, _columns_bytes(layer)) && kept;
	}

	return kept;
}
