/**
 *    Name:         cell_cache.c
 *    Description:  cell_cache.h: the books of the places (which cell is in each, how many positions in sight show it, the
 *                  free ones by the age they left the screen), what each position in sight shows, and the names.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <string.h>

#include <vdp2/scrn.h>

#include "cell_cache.h"

/* CONTROLS of sdk/tests/cell_cache, never defined by a build of the library. TAKE_SHOWN: the place given away is the
 * next one in turn, on the screen or not. NO_PARTIAL: the cells cut by an edge of the view are left out. */

#define NO_PLACE	0xFFFF
#define NO_CELL		0xFFFF
/* A two-word name's palette is its bits 22 to 16 (ST-058-R2 Figure 4.9, p. 69). */
#define NAME_PALETTE	16
/* A character number counts 20H bytes (Table 4.2, p. 53). */
#define NUMBER_BYTES	0x20
/* A page of 8 x 8 characters is 64 x 64 names (Table 4.8, p. 84). */
#define PAGE_SHIFT	6
#define PAGE_MASK	63

/* A place. */
typedef struct record {
	uint16_t cell;	/* NO_CELL when empty */
	uint16_t refs;	/* positions in sight that show it, and one for each cell_cache_keep */
	uint32_t left;	/* the picture it stopped being shown at */
	uint16_t older;	/* the free places, with refs 0, from the oldest */
	uint16_t newer;
} record_t;

/* A position in sight. */
typedef struct entry {
	uint16_t cell;	/* NO_CELL where the map has none */
	uint16_t place;	/* NO_PLACE with a cell: not there yet */
	uint16_t changed;
} entry_t;

static_assert(sizeof(record_t) == 12, "CELL_CACHE_WORK_BYTES counts 12 bytes a place");
static_assert(sizeof(entry_t) == 6, "CELL_CACHE_WORK_BYTES counts 6 bytes a position");

static int32_t
_floor_div(int32_t value, int32_t by)
{
	const int32_t q = value / by;

	return ((value % by) < 0) ? (q - 1) : q;
}

static uint32_t
_floor_mod(int32_t value, int32_t by)
{
	const int32_t r = value % by;

	return (uint32_t)((r < 0) ? (r + by) : r);
}

static bool
_rect_has(const cell_cache_rect_t *rect, int32_t x, int32_t y)
{
	return (x >= rect->x0) && (x < rect->x1) && (y >= rect->y0) && (y < rect->y1);
}

/* The parts of a that aren't in b, up to 4 rectangles. */
static uint32_t
_rect_minus(const cell_cache_rect_t *a, const cell_cache_rect_t *b, cell_cache_rect_t *out)
{
	const cell_cache_rect_t both = {
		(a->x0 > b->x0) ? a->x0 : b->x0, (a->y0 > b->y0) ? a->y0 : b->y0,
		(a->x1 < b->x1) ? a->x1 : b->x1, (a->y1 < b->y1) ? a->y1 : b->y1
	};
	uint32_t count = 0;

	if ((both.x0 >= both.x1) || (both.y0 >= both.y1)) {
		out[0] = *a;
		return 1;
	}
	if (a->y0 < both.y0) {
		out[count++] = (cell_cache_rect_t){ a->x0, a->y0, a->x1, both.y0 };
	}
	if (both.y1 < a->y1) {
		out[count++] = (cell_cache_rect_t){ a->x0, both.y1, a->x1, a->y1 };
	}
	if (a->x0 < both.x0) {
		out[count++] = (cell_cache_rect_t){ a->x0, both.y0, both.x0, both.y1 };
	}
	if (both.x1 < a->x1) {
		out[count++] = (cell_cache_rect_t){ both.x1, both.y0, a->x1, both.y1 };
	}
	return count;
}

static entry_t *
_entry(const cell_cache_t *cache, uint32_t plane, int32_t x, int32_t y)
{
	const uint32_t at = (_floor_mod(y, (int32_t)cache->grid_y) * cache->grid_x) +
	    _floor_mod(x, (int32_t)cache->grid_x);

	return (entry_t *)cache->entry + (plane * cache->grid_x * cache->grid_y) + at;
}

static void
_free_remove(cell_cache_t *cache, uint32_t place)
{
	record_t * const record = cache->record;
	const uint16_t older = record[place].older, newer = record[place].newer;

	if (older == NO_PLACE) {
		cache->oldest = newer;
	} else {
		record[older].newer = newer;
	}
	if (newer == NO_PLACE) {
		cache->newest = older;
	} else {
		record[newer].older = older;
	}
}

/* Onto the free list's newest end: the list stays in the order of `left`. */
static void
_free_add(cell_cache_t *cache, uint32_t place)
{
	record_t * const record = cache->record;

	record[place].left = cache->picture;
	record[place].older = cache->newest;
	record[place].newer = NO_PLACE;
	if (cache->newest == NO_PLACE) {
		cache->oldest = (uint16_t)place;
	} else {
		record[cache->newest].newer = (uint16_t)place;
	}
	cache->newest = (uint16_t)place;
}

static void
_release(cell_cache_t *cache, uint32_t place)
{
	record_t * const record = cache->record;

	if (--record[place].refs == 0) {
		_free_add(cache, place);
	}
}

/* The place a new cell takes, or NO_PLACE: the free one that left the screen longest ago, if it wasn't on the picture
 * the VDP2 still shows. */
static uint32_t
_victim(cell_cache_t *cache)
{
	record_t * const record = cache->record;

#ifdef CELL_CACHE_CONTROL_TAKE_SHOWN
	static uint32_t turn;

	for (uint32_t i = 0; i < cache->config.places; i++) {
		const uint32_t place = turn++ % cache->config.places;

		/* A kept cell stays: the last picture's `left` marks it (cell_cache_keep). */
		if (record[place].left != UINT32_MAX) {
			return place;
		}
	}
	return NO_PLACE;
#else
	const uint16_t place = cache->oldest;

	return ((place != NO_PLACE) && (record[place].left < cache->picture)) ? place : NO_PLACE;
#endif
}

/* One position more shows the cell: its place, loaded if it has to be; NO_PLACE when it can't be now. */
static uint32_t
_take(cell_cache_t *cache, uint32_t cell)
{
	record_t * const record = cache->record;
	assert(cell < cache->config.cells);

	uint32_t place = cache->place_of[cell];

	if (place != NO_PLACE) {
		if (record[place].refs++ == 0) {
			_free_remove(cache, place);
		}
		return place;
	}
	if ((cache->refused[cell / 32] & (1UL << (cell % 32))) != 0) {
		return NO_PLACE;
	}
	place = _victim(cache);
	if (place == NO_PLACE) {
		cache->stats.full++;
		return NO_PLACE;
	}
	if (!cache->config.load(cache->config.user, cell, cache->buffer, cache->buffer_palettes)) {
		cache->refused[cell / 32] |= 1UL << (cell % 32);
		cache->stats.refusals++;
		return NO_PLACE;
	}

	const uint32_t characters = (uint32_t)cache->config.side * cache->config.side;
	const uint32_t longs = characters * cache->char_step * (NUMBER_BYTES / 4);

	if (record[place].cell != NO_CELL) {
		cache->place_of[record[place].cell] = NO_PLACE;
		cache->stats.evictions++;
		cache->stats.used--;
	}
#ifdef CELL_CACHE_CONTROL_TAKE_SHOWN
	if (record[place].refs == 0) {
		_free_remove(cache, place);
	}
#else
	_free_remove(cache, place);
#endif
	record[place].cell = (uint16_t)cell;
	record[place].refs = 1;
	cache->place_of[cell] = (uint16_t)place;
	cache->stats.used++;
	cache->stats.loads++;

	volatile uint32_t * const to = (volatile uint32_t *)page_plane_copy_get(cache->config.planes,
	    PAGE_PLANE_SHOWN)->chars + (cache->config.chars_offset / 4) + (place * longs);

	for (uint32_t i = 0; i < longs; i++) {
		to[i] = cache->buffer[i];
	}
	memcpy(cache->palettes + (place * characters), cache->buffer_palettes, characters);
	return place;
}

/* The names of a cell's position that are within clip (names of the map). */
static void
_names_cell(const cell_cache_t *cache, uint32_t plane, int32_t cx, int32_t cy, const cell_cache_rect_t *clip)
{
	const entry_t * const entry = _entry(cache, plane, cx, cy);
	const int32_t side = cache->config.side;
	const int32_t left = cx * side, top = cy * side;
	const int32_t x0 = (left > clip->x0) ? left : clip->x0, x1 = ((left + side) < clip->x1) ? (left + side) : clip->x1;
	const int32_t y0 = (top > clip->y0) ? top : clip->y0, y1 = ((top + side) < clip->y1) ? (top + side) : clip->y1;
	uint32_t place = entry->place;

	if ((entry->cell != NO_CELL) && (place == NO_PLACE) &&
	    (cache->config.plane[plane].stand_in != CELL_CACHE_NONE) && ((cache->stand_in_kept & (1U << plane)) != 0)) {
		place = cache->place_of[cache->config.plane[plane].stand_in];
	}

	const bool shown = place != NO_PLACE;	/* else every name is none_name */
	const uint32_t first = shown ? (cache->first_char + (place * (uint32_t)(side * side) * cache->char_step)) : 0;
	const uint8_t * const palettes = shown ? (cache->palettes + (place * (uint32_t)(side * side))) : NULL;

	for (int32_t y = y0; y < y1; y++) {
		const uint32_t page_y = ((uint32_t)y >> PAGE_SHIFT) & cache->pages_y[plane];
		const uint32_t row = ((uint32_t)y & PAGE_MASK) << PAGE_SHIFT;

		for (int32_t x = x0; x < x1; x++) {
			const uint32_t page = (page_y << 1) | (((uint32_t)x >> PAGE_SHIFT) & cache->pages_x[plane]);
			uint32_t name = cache->config.plane[plane].none_name;

			if (shown) {
				const uint32_t character = (uint32_t)(((y - top) * side) + (x - left));

				name = ((uint32_t)palettes[character] << NAME_PALETTE) |
				    (first + (character * cache->char_step));
			}
			cache->page[plane][page][row | ((uint32_t)x & PAGE_MASK)] = name;
		}
	}
}

/* The names within clip of every position that has some there. */
static void
_names_write(const cell_cache_t *cache, const cell_cache_rect_t *clip)
{
	const int32_t side = cache->config.side;
	const int32_t x0 = _floor_div(clip->x0, side), x1 = _floor_div(clip->x1 - 1, side) + 1;
	const int32_t y0 = _floor_div(clip->y0, side), y1 = _floor_div(clip->y1 - 1, side) + 1;

	for (uint32_t plane = 0; plane < cache->config.plane_count; plane++) {
		for (int32_t y = y0; y < y1; y++) {
			for (int32_t x = x0; x < x1; x++) {
				if (_rect_has(&cache->cells, x, y)) {
					_names_cell(cache, plane, x, y, clip);
				}
			}
		}
	}
}

/* A position comes into sight, or is asked again. */
static void
_entry_ask(cell_cache_t *cache, uint32_t plane, int32_t x, int32_t y)
{
	entry_t * const entry = _entry(cache, plane, x, y);
	const uint32_t cell = cache->config.at(cache->config.user, plane, x, y);

	entry->cell = (cell == CELL_CACHE_NONE) ? NO_CELL : (uint16_t)cell;
	entry->place = NO_PLACE;
	entry->changed = 0;
	if (cell != CELL_CACHE_NONE) {
		entry->place = (uint16_t)_take(cache, cell);
		if (entry->place == NO_PLACE) {
			cache->stats.missing++;
		}
	}
}

/* A position leaves the screen, or what it showed. */
static void
_entry_drop(cell_cache_t *cache, uint32_t plane, int32_t x, int32_t y)
{
	entry_t * const entry = _entry(cache, plane, x, y);

	if (entry->changed != 0) {
		cache->changed--;
		entry->changed = 0;
	}
	if (entry->place != NO_PLACE) {
		_release(cache, entry->place);
	} else if (entry->cell != NO_CELL) {
		cache->stats.missing--;
	}
}

void
cell_cache_reset(cell_cache_t *cache)
{
	const cell_cache_config_t * const config = &cache->config;
	record_t * const record = cache->record;

	cache->stats = (cell_cache_stats_t){ .places = config->places };
	cache->oldest = NO_PLACE;
	cache->newest = NO_PLACE;
	cache->picture = 0;
	for (uint32_t i = 0; i < config->places; i++) {
		record[i] = (record_t){ .cell = NO_CELL };
		_free_add(cache, i);
	}
	/* Past 0, the empty places' `left`. */
	cache->picture = 1;
	memset(cache->place_of, 0xFF, config->cells * sizeof(cache->place_of[0]));
	memset(cache->refused, 0, ((config->cells + 31) / 32) * 4);
	cache->stand_in_kept = 0;
	cache->changed = 0;
	cache->drawn = false;
}

void
cell_cache_set(cell_cache_t *cache, const cell_cache_config_t *config)
{
	assert((config->planes != NULL) && (config->at != NULL) && (config->load != NULL) && (config->work != NULL));
	assert((config->plane_count >= 1) && (config->plane_count <= CELL_CACHE_PLANES_MAX));
	assert((config->side >= 1) && (config->side <= CELL_CACHE_SIDE_MAX));
	assert((config->places >= 1) && (config->places <= CELL_CACHE_PLACES_MAX));
	assert((config->cells >= 1) && (config->cells <= CELL_CACHE_CELLS_MAX));
	assert((((uintptr_t)config->work) & 3) == 0);
	/* One copy: the names are a ring written as the view moves. */
	assert(config->planes->layout.copies == 1);

	memset(cache, 0, sizeof(*cache));
	cache->config = *config;

	const page_plane_copy_t * const copy = page_plane_copy_get(config->planes, PAGE_PLANE_SHOWN);

	cache->view_names_x = CELL_CACHE_VIEW_NAMES((uint32_t)config->width);
	cache->view_names_y = CELL_CACHE_VIEW_NAMES((uint32_t)config->height);
	cache->grid_x = CELL_CACHE_VIEW_CELLS((uint32_t)config->width, config->side);
	cache->grid_y = CELL_CACHE_VIEW_CELLS((uint32_t)config->height, config->side);

	for (uint32_t plane = 0; plane < config->plane_count; plane++) {
		const vdp2_scrn_t screen = config->plane[plane].screen;
		const uint32_t k = (screen == VDP2_SCRN_NBG0) ? 0 : (screen == VDP2_SCRN_NBG1) ? 1 :
		    (screen == VDP2_SCRN_NBG2) ? 2 : 3;
		const page_plane_screen_t * const nbg = &config->planes->layout.nbg[k];
		const uint32_t pages_x = (nbg->plane_size == VDP2_SCRN_PLANE_SIZE_1X1) ? 1 : 2;
		const uint32_t pages_y = (nbg->plane_size == VDP2_SCRN_PLANE_SIZE_2X2) ? 2 : 1;
		/* page[] counts the smallest page of the layout: 4 of them for a screen of 8 x 8 among 16 x 16. */
		const uint32_t units = PAGE_PLANE_PAGE_BYTES / config->planes->page_bytes;
		const uint32_t colours = (nbg->colours == PLANE_BANKS_COLOURS_16) ? 1 : 2;

		assert((screen == VDP2_SCRN_NBG0) || (screen == VDP2_SCRN_NBG1) || (screen == VDP2_SCRN_NBG2) ||
		    (screen == VDP2_SCRN_NBG3));
		assert(nbg->on && (nbg->char_size == VDP2_SCRN_CHAR_SIZE_1X1) && (nbg->own_char_bytes == 0));
		assert((nbg->colours == PLANE_BANKS_COLOURS_16) || (nbg->colours == PLANE_BANKS_COLOURS_256));
		assert((plane == 0) || (colours == cache->char_step));
		assert((nbg->map[1] == nbg->map[0]) && (nbg->map[2] == nbg->map[0]) && (nbg->map[3] == nbg->map[0]));
		assert((cache->view_names_x <= (pages_x << PAGE_SHIFT)) &&
		    (cache->view_names_y <= (pages_y << PAGE_SHIFT)));

		assert((config->plane[plane].stand_in == CELL_CACHE_NONE) || (config->plane[plane].stand_in < config->cells));
		cache->char_step = colours;
		cache->pages_x[plane] = (uint8_t)(pages_x - 1);
		cache->pages_y[plane] = (uint8_t)(pages_y - 1);
		/* Indexed by (down << 1) | across. */
		for (uint32_t y = 0; y < pages_y; y++) {
			for (uint32_t x = 0; x < pages_x; x++) {
				cache->page[plane][(y << 1) | x] = copy->page[nbg->map[0] + (((y * pages_x) + x) * units)];
			}
		}
	}

	const uint32_t characters = (uint32_t)config->side * config->side;
	const uint32_t cell_bytes = characters * cache->char_step * NUMBER_BYTES;

	assert((config->chars_offset % (cache->char_step * NUMBER_BYTES)) == 0);
	assert((config->chars_offset + (config->places * cell_bytes)) <= config->planes->layout.char_bytes);
	cache->first_char = copy->first_char + (config->chars_offset / NUMBER_BYTES);

	/* The work RAM: the longwords first, then the halfwords, then the bytes. */
	uint8_t *at = config->work;

	cache->record = at;
	at += config->places * sizeof(record_t);
	cache->refused = (uint32_t *)(void *)at;
	at += ((config->cells + 31) / 32) * 4;
	cache->buffer = (uint32_t *)(void *)at;
	at += cell_bytes;
	cache->place_of = (uint16_t *)(void *)at;
	at += config->cells * 2;
	cache->entry = at;
	at += config->plane_count * cache->grid_x * cache->grid_y * sizeof(entry_t);
	cache->palettes = at;
	at += config->places * characters;
	cache->buffer_palettes = at;
	at += characters;
	assert((uint32_t)(at - (uint8_t *)config->work) <= config->work_bytes);

	cell_cache_reset(cache);
}

bool
cell_cache_keep(cell_cache_t *cache, uint32_t cell)
{
	assert(cell < cache->config.cells);

	cache->refused[cell / 32] &= ~(1UL << (cell % 32));

	const uint32_t place = _take(cache, cell);

	if (place == NO_PLACE) {
		return false;
	}
#ifdef CELL_CACHE_CONTROL_TAKE_SHOWN
	((record_t *)cache->record)[place].left = UINT32_MAX;
#endif
	return true;
}

void
cell_cache_view_set(cell_cache_t *cache, int32_t x, int32_t y)
{
	cache->view_x = x;
	cache->view_y = y;
}

void
cell_cache_cell_changed(cell_cache_t *cache, uint32_t plane, int32_t x, int32_t y)
{
	assert(plane < cache->config.plane_count);

	if (!cache->drawn || !_rect_has(&cache->cells, x, y)) {
		return;
	}

	entry_t * const entry = _entry(cache, plane, x, y);

	if (entry->changed == 0) {
		entry->changed = 1;
		cache->changed++;
	}
}

/* A cell loaded past what is in sight, up to the budget: true while there is some left. */
static void
_margin(cell_cache_t *cache, const cell_cache_rect_t *strip, uint32_t *budget)
{
	record_t * const record = cache->record;

	for (uint32_t plane = 0; plane < cache->config.plane_count; plane++) {
		for (int32_t y = strip->y0; y < strip->y1; y++) {
			for (int32_t x = strip->x0; x < strip->x1; x++) {
				if (*budget == 0) {
					return;
				}

				const uint32_t cell = cache->config.at(cache->config.user, plane, x, y);

				if (cell == CELL_CACHE_NONE) {
					continue;
				}
				assert(cell < cache->config.cells);

				uint32_t place = cache->place_of[cell];

				if (place != NO_PLACE) {
					/* It is about to be needed: it becomes the newest of the free ones. */
					if (record[place].refs == 0) {
						_free_remove(cache, place);
						_free_add(cache, place);
					}
					continue;
				}
				/* A margin that finds no room isn't one the cache lacked (stats.full). */
				if (_victim(cache) == NO_PLACE) {
					return;
				}
				place = _take(cache, cell);
				if (place != NO_PLACE) {
					_release(cache, place);
					cache->stats.prefetches++;
					(*budget)--;
				}
			}
		}
	}
}

void
cell_cache_update(cell_cache_t *cache, uint32_t budget)
{
	const int32_t side = cache->config.side;
	cell_cache_rect_t names = {
		.x0 = _floor_div(cache->view_x, 8), .y0 = _floor_div(cache->view_y, 8)
	};

	names.x1 = names.x0 + (int32_t)cache->view_names_x;
	names.y1 = names.y0 + (int32_t)cache->view_names_y;

#ifdef CELL_CACHE_CONTROL_NO_PARTIAL
	const cell_cache_rect_t cells = {
		_floor_div(names.x0 + side - 1, side), _floor_div(names.y0 + side - 1, side),
		_floor_div(names.x1, side), _floor_div(names.y1, side)
	};
#else
	const cell_cache_rect_t cells = {
		_floor_div(names.x0, side), _floor_div(names.y0, side),
		_floor_div(names.x1 - 1, side) + 1, _floor_div(names.y1 - 1, side) + 1
	};
#endif
	const cell_cache_rect_t was_cells = cache->cells, was_names = cache->names;
	const bool drawn = cache->drawn;
	cell_cache_rect_t part[4];
	uint32_t parts;

	cache->picture++;
	memset(cache->refused, 0, ((cache->config.cells + 31) / 32) * 4);

	for (uint32_t plane = 0; plane < cache->config.plane_count; plane++) {
		const uint32_t stand_in = cache->config.plane[plane].stand_in;

		if ((stand_in != CELL_CACHE_NONE) && ((cache->stand_in_kept & (1U << plane)) == 0) &&
		    cell_cache_keep(cache, stand_in)) {
			cache->stand_in_kept |= (uint8_t)(1U << plane);
		}
	}

	/* What left the screen, first: its ring positions are the ones of what comes in. */
	if (drawn) {
		parts = _rect_minus(&was_cells, &cells, part);
		for (uint32_t p = 0; p < parts; p++) {
			for (uint32_t plane = 0; plane < cache->config.plane_count; plane++) {
				for (int32_t y = part[p].y0; y < part[p].y1; y++) {
					for (int32_t x = part[p].x0; x < part[p].x1; x++) {
						_entry_drop(cache, plane, x, y);
					}
				}
			}
		}
	}
	cache->cells = cells;
	cache->names = names;

	/* What stays and was told as changed, or is still missing: before what comes in takes places. */
	if (drawn && ((cache->changed != 0) || (cache->stats.missing != 0))) {
		for (uint32_t plane = 0; plane < cache->config.plane_count; plane++) {
			for (int32_t y = cells.y0; y < cells.y1; y++) {
				for (int32_t x = cells.x0; x < cells.x1; x++) {
					if (!_rect_has(&was_cells, x, y)) {
						continue;
					}

					entry_t * const entry = _entry(cache, plane, x, y);

					if (entry->changed != 0) {
						_entry_drop(cache, plane, x, y);
						_entry_ask(cache, plane, x, y);
					} else if ((entry->place == NO_PLACE) && (entry->cell != NO_CELL)) {
						const uint32_t place = _take(cache, entry->cell);

						if (place == NO_PLACE) {
							continue;
						}
						entry->place = (uint16_t)place;
						cache->stats.missing--;
					} else {
						continue;
					}
					_names_cell(cache, plane, x, y, &names);
				}
			}
		}
	}

	/* What comes in. */
	if (drawn) {
		parts = _rect_minus(&cells, &was_cells, part);
	} else {
		part[0] = cells;
		parts = 1;
	}
	for (uint32_t p = 0; p < parts; p++) {
		for (uint32_t plane = 0; plane < cache->config.plane_count; plane++) {
			for (int32_t y = part[p].y0; y < part[p].y1; y++) {
				for (int32_t x = part[p].x0; x < part[p].x1; x++) {
					_entry_ask(cache, plane, x, y);
				}
			}
		}
	}

	/* The names that weren't in sight. */
	if (drawn) {
		parts = _rect_minus(&names, &was_names, part);
	} else {
		part[0] = names;
		parts = 1;
	}
	for (uint32_t p = 0; p < parts; p++) {
		_names_write(cache, &part[p]);
	}

	for (uint32_t plane = 0; plane < cache->config.plane_count; plane++) {
		const vdp2_scrn_t screen = cache->config.plane[plane].screen;
		const uint32_t ring_x = ((cache->pages_x[plane] + 1UL) << PAGE_SHIFT) * 8;
		const uint32_t ring_y = ((cache->pages_y[plane] + 1UL) << PAGE_SHIFT) * 8;

		vdp2_scrn_scroll_x_set(screen, (fix16_t)(((uint32_t)cache->view_x & (ring_x - 1)) << 16));
		vdp2_scrn_scroll_y_set(screen, (fix16_t)(((uint32_t)cache->view_y & (ring_y - 1)) << 16));
	}

	/* The margin: the column and the row of cells past the view, on the side it moves to. */
	if (drawn && (budget != 0)) {
		if (cache->view_x != cache->shown_x) {
			const int32_t x = (cache->view_x > cache->shown_x) ? cells.x1 : (cells.x0 - 1);
			const cell_cache_rect_t column = { x, cells.y0, x + 1, cells.y1 };

			_margin(cache, &column, &budget);
		}
		if (cache->view_y != cache->shown_y) {
			const int32_t y = (cache->view_y > cache->shown_y) ? cells.y1 : (cells.y0 - 1);
			const cell_cache_rect_t row = { cells.x0, y, cells.x1, y + 1 };

			_margin(cache, &row, &budget);
		}
	}
	cache->shown_x = cache->view_x;
	cache->shown_y = cache->view_y;
	cache->drawn = true;
}

const cell_cache_stats_t *
cell_cache_stats_get(const cell_cache_t *cache)
{
	return &cache->stats;
}
