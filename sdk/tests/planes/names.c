/**
 *    Name:         names.c
 *    Description:  The scroll planes' pattern names (#944): random maps in every format (four colour counts, 8x8 and
 *                  16x16 tiles, one- and two-word names) on NBG0, scrolled along a path of small moves, jumps and
 *                  whole periods. After the first placement and after each move the page in VDP2 VRAM is hashed, and
 *                  names.py works the same hashes out from the map and planes_rules' pattern name rules alone.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <scroll_plane.h>

// names.py has the same numbers.
#define NAMES_MAGIC		0x4E414D45UL	// "NAME"
#define NAMES_SEED		0x9E3779B9UL
// A prime each, so the map's wrap, the page's and a whole period fall apart; small enough that a whole period
// of each is a scroll fix16 holds.
#define NAMES_MAP_WIDTH		41
#define NAMES_MAP_HEIGHT	29
#define NAMES_TILES		40
// The longs a case writes before its hashes: two_words, first_char.
#define NAMES_CASE_HEAD		2
// FNV-1a's prime, taking a pattern name at a time instead of a byte.
#define NAMES_HASH_PRIME	16777619UL
#define NAMES_HASH_START	2166136261UL
// The results are at the end of bank A1, in the bytes the layer keeps for the program.
#define NAMES_RESERVED_A1	0x4000
#define RESULTS			((volatile uint32_t *)VDP2_VRAM_ADDR(1, 0x20000 - NAMES_RESERVED_A1))

typedef struct format {
	plane_banks_colours_t colours;
	bool big;
	bool two_words;
} format_t;

// names.py's FORMATS has the same, in this order.
static const format_t _FORMATS[] = {
	{ PLANE_BANKS_COLOURS_16, false, false },       { PLANE_BANKS_COLOURS_16, false, true },
	{ PLANE_BANKS_COLOURS_16, true, false },        { PLANE_BANKS_COLOURS_16, true, true },
	{ PLANE_BANKS_COLOURS_256, false, false },      { PLANE_BANKS_COLOURS_256, false, true },
	{ PLANE_BANKS_COLOURS_256, true, false },       { PLANE_BANKS_COLOURS_256, true, true },
	{ PLANE_BANKS_COLOURS_2048, false, false },     { PLANE_BANKS_COLOURS_2048, false, true },
	{ PLANE_BANKS_COLOURS_2048, true, false },      { PLANE_BANKS_COLOURS_2048, true, true },
	{ PLANE_BANKS_COLOURS_32768, false, false },    { PLANE_BANKS_COLOURS_32768, false, true },
	{ PLANE_BANKS_COLOURS_32768, true, false },     { PLANE_BANKS_COLOURS_32768, true, true }
	// No 16,770,000 colours: the layer refuses a cell plane of them, as no cycle pattern feeds NBG0's eight reads
	// (plane_banks), and their names are those of 32,768 colours.
};

#define FORMATS		(sizeof(_FORMATS) / sizeof(_FORMATS[0]))

// The scroll in dots after each move; names.py has the same. 20,992 is a whole period of the map's width in a page
// of 64 tiles of 8 dots (lcm(41, 64) = 2,624 tiles) and in one of 32 tiles of 16 dots (1,312), 14,848 one of its
// height (lcm(29, 64) = 1,856 tiles of 8 dots).
static const int32_t _PATH[][2] = {
	{ 9, 0 }, { 17, 0 }, { 17, 17 }, { -8, 14 }, { -48, -26 }, { -40, -9 }, { 600, -9 }, { -1000, -777 },
	{ 4003, 3001 }, { 20992 + 4019, 3001 }, { 20992 + 4011, 14848 + 3009 }, { -3, -3 }, { 511, 511 }, { 0, 0 }
};

#define STEPS		(sizeof(_PATH) / sizeof(_PATH[0]))

static uint32_t _random_state = NAMES_SEED;
static plane_cell_t _map[NAMES_MAP_WIDTH * NAMES_MAP_HEIGHT];
// The tiles' dots don't matter to the names: zeros, the largest set (16x16 tiles of 32 bits a dot).
static uint8_t _tiles[NAMES_TILES * 4 * PLANE_CELL_DOTS * PLANE_CELL_DOTS * 4];
static uint16_t _palettes[2048];
static plane_layer_t _layer;

// xorshift32 (Marsaglia, 2003); names.py's is the same.
static uint32_t
_random(uint32_t below)
{
	_random_state ^= _random_state << 13;
	_random_state ^= _random_state >> 17;
	_random_state ^= _random_state << 5;
	return _random_state % below;
}

// A map entry of this format; names.py's cell() draws the same numbers in the same order.
static plane_cell_t
_cell(const format_t *format)
{
	const uint32_t tile = _random(NAMES_TILES);
	uint32_t palette = 0;

	switch (format->colours) {
	case PLANE_BANKS_COLOURS_16:
		// One word: one group of 16 palettes, so the supplement holds bits 6-4 and they aren't zero. Two:
		// palettes of several groups.
		palette = format->two_words ? _random(64) : (16 + _random(16));
		break;
	case PLANE_BANKS_COLOURS_256:
		palette = _random(8);
		break;
	case PLANE_BANKS_COLOURS_2048:
		palette = 0;
		break;
	default:
		// RGB: no palette, and the names must not take these bits.
		palette = _random(256);
		break;
	}
	uint32_t flags = _random(4);

	if (format->two_words) {
		flags |= _random(4) << 2;
	}
	return PLANE_CELL(tile, palette, flags);
}

static uint32_t
_page_hash(const plane_state_t *state)
{
	const uint32_t entries = (uint32_t)state->page_tiles * state->page_tiles;
	uint32_t hash = NAMES_HASH_START;

	for (uint32_t i = 0; i < entries; i++) {
		const uint32_t name = state->two_words ?
		    ((volatile uint32_t *)VDP2_VRAM_ADDR(0, state->pn_vram))[i] :
		    ((volatile uint16_t *)VDP2_VRAM_ADDR(0, state->pn_vram))[i];

		hash = (hash ^ name) * NAMES_HASH_PRIME;
	}
	return hash;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_clear();
}

void
main(void)
{
	const plane_layer_config_t config = {
		.cram_first = 0,
		.cram_count = 2048,
		.reserved = { 0, NAMES_RESERVED_A1, 0, 0 },
		.cpu_banks = 0,
		.lines_bank = 3
	};
	volatile uint32_t *out = RESULTS + 2;

	RESULTS[0] = 0;
	for (uint32_t f = 0; f < FORMATS; f++) {
		const format_t * const format = &_FORMATS[f];

		for (uint32_t i = 0; i < (NAMES_MAP_WIDTH * NAMES_MAP_HEIGHT); i++) {
			// Half the entries repeat the one before, as a sky's or a floor's do.
			_map[i] = ((i > 0) && (_random(2) == 0)) ? _map[i - 1] : _cell(format);
		}
		const bool paletted = (format->colours <= PLANE_BANKS_COLOURS_2048);
		const plane_t plane = {
			.screen = VDP2_SCRN_NBG0,
			.colours = format->colours,
			.big = format->big,
			.tiles = _tiles,
			.tile_count = NAMES_TILES,
			.map = _map,
			.map_width = NAMES_MAP_WIDTH,
			.map_height = NAMES_MAP_HEIGHT,
			.palettes = paletted ? _palettes : NULL,
			// The most palettes the format takes (8 of 256 colours, 1 of 2048).
			.palette_count = (format->colours == PLANE_BANKS_COLOURS_16) ? 64 :
			    ((format->colours == PLANE_BANKS_COLOURS_256) ? 8 : (paletted ? 1 : 0)),
			.priority = 1
		};

		plane_layer_set(&_layer, &plane, 1, &config);
		const plane_state_t * const state = &_layer.nbg[0];

		*out++ = state->two_words ? 1 : 0;
		*out++ = state->first_char;
		*out++ = _page_hash(state);
		for (uint32_t s = 0; s < STEPS; s++) {
			plane_scroll_set(&_layer, VDP2_SCRN_NBG0, (fix16_t)(_PATH[s][0] * 0x10000),
			    (fix16_t)(_PATH[s][1] * 0x10000));
			*out++ = _page_hash(state);
		}
	}
	RESULTS[1] = FORMATS;
	RESULTS[0] = NAMES_MAGIC;
	for (;;) {
	}
}
