/**
 *    Name:         cell_cache.h
 *    Description:  The cells of a map that are in sight, kept in VDP2 VRAM, over page_plane (#1223): for a map with more
 *                  different cells than fit. A cell is N x N characters with a palette each; the planes share a fixed
 *                  number of places; the cache writes the names that come in at the edges, asks the program for a
 *                  cell's characters when it needs them and gives the oldest place that isn't on the screen.
 *                  sdk/tests/cell_cache judges it.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief The cells of a map that are in sight, kept in VDP2 VRAM, over page_plane.h (#1223).
 *
 * scroll_plane.h needs a map's whole tile set in VRAM. This is for a map whose different cells don't fit: a cell of 48 x
 * 48 dots in 16 colours takes 1152 bytes, and 384 KB hold 341. The program answers which cell is where
 * (cell_cache_config_t.at) and gives a cell's characters and palettes when asked (load), and the cache does the rest.
 *
 * ### Cells, places and planes
 *
 * A cell is side x side characters of 8 x 8 dots, side the program's, with a palette for each character. Its number is
 * the program's, below cell_cache_config_t.cells. The places are a region of the layout's characters, shared by the
 * planes: a cell that two planes, or two positions, show takes one place. Each plane is one of page_plane's screens,
 * in two-word names of 8 x 8 characters, its map of planes A to D all the same one (ST-058-R2 p. 87): the plane's
 * 64 or 128 names by 64 or 128 are a ring, and a name's place in it is its place in the map without the high bits. The
 * ring holds the screen and one name more in each direction: 41 x 29 names at 320 x 224, 81 x 57 at 640 x 448.
 *
 * ### A picture
 *
 * @code
 * vdp2_sync_wait();                          // the last picture's registers are taken: in the V blank
 * cell_cache_view_set(&cache, x, y);         // the view's corner, in dots
 * cell_cache_update(&cache, 2);              // names, characters, scroll registers
 * vdp2_sync();
 * @endcode
 *
 * One cell_cache_update() a picture shown, and one only: it counts the pictures by its calls, to know which places the
 * screen still reads. The names and characters are written while they are on the screen's VRAM: what comes in at an
 * edge is past what the picture shows as long as the view moved at most the ring's size less the screen's since that
 * picture (ring 512 dots high under 448: 56 dots; ring 1024 wide under 640: 376). A larger step, and a cell that
 * changes or arrives while it is in sight, may be on the screen half written for one field.
 *
 * ### Room
 *
 * A place is given to another cell only when no name in sight shows it, in this picture nor in the one before, which the
 * VDP2 still shows. Of those that are free, the one that left the screen longest ago goes first. So there must be places
 * for the cells of two consecutive pictures; after a jump with fewer than twice what is in sight, some cells show their
 * stand-in until the next picture.
 *
 * A cell that isn't there (load() said not yet, or there was no place) shows the plane's stand-in cell, or its none_name,
 * and is asked again every picture until it comes: the program only has to answer load() with true then.
 *
 * ### A third kind, always resident
 *
 * cell_cache_keep() loads a cell and never gives its place away: a border, a shade, what must never be missing. The
 * planes' stand-ins are kept by the cache itself. Characters the program places outside the cache's region and names
 * with none_name are never touched either.
 *
 * Only the master calls these, or one CPU at a time with the other's cache purged.
 *
 * Costs: measured, at cell_cache_update().
 */

#ifndef _LAYER2D_CELL_CACHE_H_
#define _LAYER2D_CELL_CACHE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include "page_plane.h"

__BEGIN_DECLS

/// No cell: what cell_cache_config_t.at answers where the map has none, and a stand_in that isn't one.
#define CELL_CACHE_NONE 0xFFFFFFFFUL

/// The planes a cache takes, page_plane's screens.
#define CELL_CACHE_PLANES_MAX 4
/// The most characters along a cell's side.
#define CELL_CACHE_SIDE_MAX 8
/// The most places, and the most cell numbers: both are kept in 16 bits, one value of which is "none".
#define CELL_CACHE_PLACES_MAX 0xFFFF
/// The most cell numbers (cell_cache_config_t.cells).
#define CELL_CACHE_CELLS_MAX 0xFFFF

/// The names along a view of d dots: the screen's, and one for a view that isn't on a name's edge.
#define CELL_CACHE_VIEW_NAMES(d) ((((d) + 7) / 8) + 1)
/// The most cells of side s that a view of d dots touches.
#define CELL_CACHE_VIEW_CELLS(d, s) (((CELL_CACHE_VIEW_NAMES(d) + (s) - 2) / (s)) + 1)

/// The bytes of work RAM of a cache: places places, cell numbers below cells, cells of side x side characters of
/// char_bytes bytes each (32 in 16 colours, 64 in 256), on planes planes under a screen of width x height dots.
#define CELL_CACHE_WORK_BYTES(places, cells, side, char_bytes, planes, width, height)                                 \
	(((places) * 12UL) + ((places) * (side) * (side)) + ((cells) * 2UL) + ((((cells) + 31UL) / 32UL) * 4UL) +    \
	    ((planes) * CELL_CACHE_VIEW_CELLS(width, side) * CELL_CACHE_VIEW_CELLS(height, side) * 6UL) +            \
	    ((side) * (side) * (char_bytes)) + ((side) * (side)) + 32UL)

/** One plane of a cell cache. */
typedef struct cell_cache_plane {
	/** A screen of the page_plane layout that is on, VDP2_SCRN_NBG0 to VDP2_SCRN_NBG3. */
	vdp2_scrn_t screen;
	/// The cell shown where a cell isn't there yet, which the cache keeps from the first cell_cache_update() that load()
	/// answers it at (ask it there at once: what is missing before shows none_name until it moves or comes);
	/// CELL_CACHE_NONE for none_name.
	uint32_t stand_in;
	/// The whole pattern name (ST-058-R2 Figure 4.9, p. 69) where the map has no cell, and where one isn't there with
	/// no stand-in: a character of the program's own, outside the cache's region.
	uint32_t none_name;
} cell_cache_plane_t;

/** What a program asks of a cell cache. */
typedef struct cell_cache_config {
	/** The screens, set with page_plane_set(): one copy, two-word names of 8 x 8 characters. */
	page_plane_t *planes;
	/** How many planes use the cache, 1 to CELL_CACHE_PLANES_MAX; all of one colour count, 16 or 256. */
	uint8_t plane_count;
	/** The planes. */
	cell_cache_plane_t plane[CELL_CACHE_PLANES_MAX];
	/** The characters along a cell's side, 1 to CELL_CACHE_SIDE_MAX. */
	uint8_t side;
	/** The screen's dots across and down. */
	uint16_t width;
	/** The screen's dots down. */
	uint16_t height;
	/// Where the places start in the layout's characters, in bytes, a multiple of the character's bytes. The places
	/// take places x side x side characters from there.
	uint32_t chars_offset;
	/** How many places. */
	uint32_t places;
	/** The cell numbers are below this, 1 to CELL_CACHE_CELLS_MAX. */
	uint32_t cells;
	/**
	 * The map: the cell of a plane at (x, y), counted in cells, either sign, or CELL_CACHE_NONE. Asked as a cell
	 * comes into sight and after cell_cache_cell_changed().
	 */
	uint32_t (*at)(void *user, uint32_t plane, int32_t x, int32_t y);
	/**
	 * A cell's characters and palettes: fills chars with its side x side characters, row after row, and palettes with
	 * one palette for each, bits 22 to 16 of its name (Figure 4.9). False for "not yet", leaving what it wrote
	 * unused; it is asked again every picture while the cell is wanted. May not call the cache.
	 */
	bool (*load)(void *user, uint32_t cell, uint32_t *chars, uint8_t *palettes);
	/** The program's, given to at and load. */
	void *user;
	/** CELL_CACHE_WORK_BYTES() of work RAM, 4-byte aligned, the cache's while it is used. */
	void *work;
	/** The bytes of work. */
	uint32_t work_bytes;
} cell_cache_config_t;

/** What a cache did since cell_cache_set() or cell_cache_reset(), and what it holds. */
typedef struct cell_cache_stats {
	/** The places of the cache. */
	uint32_t places;
	/** The places that hold a cell. */
	uint32_t used;
	/** The cells loaded. */
	uint32_t loads;
	/** Of the loads, the ones past what was needed (the budget of cell_cache_update()). */
	uint32_t prefetches;
	/** The cells that gave up their place to another. */
	uint32_t evictions;
	/** The times load() said "not yet". */
	uint32_t refusals;
	/** The times no place could be given: every one was on the screen or had just left it. */
	uint32_t full;
	/** The positions in sight that show a stand-in or none_name in place of their cell, now. */
	uint32_t missing;
} cell_cache_stats_t;

/** The cells a rectangle of the map takes, x1 and y1 past its last. */
typedef struct cell_cache_rect {
	/** The first column. */
	int32_t x0;
	/** The first row. */
	int32_t y0;
	/** Past the last column. */
	int32_t x1;
	/** Past the last row. */
	int32_t y1;
} cell_cache_rect_t;

/** The cache's state. The fields are the cache's: read stats with cell_cache_stats_get(). */
typedef struct cell_cache {
	/** The configuration, copied. */
	cell_cache_config_t config;
	/** The places' records, the cache's own type. */
	void *record;
	/** Where each cell number is, or none. */
	uint16_t *place_of;
	/** A bit for each cell number that load() refused this picture. */
	uint32_t *refused;
	/** What each plane's positions in sight show, the cache's own type. */
	void *entry;
	/** The palettes of each place. */
	uint8_t *palettes;
	/** The buffer load() writes, and the palettes of it. */
	uint32_t *buffer;
	/** The palettes load() writes. */
	uint8_t *buffer_palettes;
	/** The first character number of the places. */
	uint32_t first_char;
	/** Character numbers of one character: 1 in 16 colours, 2 in 256. */
	uint32_t char_step;
	/** Each plane's first page of names (the planes of its map). */
	uint32_t *page[CELL_CACHE_PLANES_MAX][4];
	/** The pages across less one, of each plane. */
	uint8_t pages_x[CELL_CACHE_PLANES_MAX];
	/** The pages down less one, of each plane. */
	uint8_t pages_y[CELL_CACHE_PLANES_MAX];
	/** Bit n: plane n's stand-in is kept. */
	uint8_t stand_in_kept;
	/** True once the names in sight have been written. */
	bool drawn;
	/** The view's corner asked, in dots. */
	int32_t view_x;
	/** The view's corner asked, down. */
	int32_t view_y;
	/** The view's corner of the last picture. */
	int32_t shown_x;
	/** The view's corner of the last picture, down. */
	int32_t shown_y;
	/** The names in sight and written, in names of the map. */
	cell_cache_rect_t names;
	/** The cells they touch. */
	cell_cache_rect_t cells;
	/** The names across and down a view. */
	uint32_t view_names_x;
	/** The names down. */
	uint32_t view_names_y;
	/** The positions of entry across, for each plane. */
	uint32_t grid_x;
	/** The positions of entry down. */
	uint32_t grid_y;
	/** The pictures, counted by cell_cache_update(). */
	uint32_t picture;
	/** The oldest free place. */
	uint16_t oldest;
	/** The newest free place. */
	uint16_t newest;
	/** The positions told as changed and not yet taken. */
	uint32_t changed;
	/** The counts. */
	cell_cache_stats_t stats;
} cell_cache_t;

/**
 * Sets a cache up: lays the books out in work, takes the planes' pages and places. It writes no VRAM and calls neither
 * at nor load: the first cell_cache_update() does. Every name of the planes outside what gets into sight stays as
 * page_plane_set() left it.
 *
 * @param cache The cache, filled.
 * @param config What to keep; copied into cache.
 *
 * ### Example
 * @code{.c}
 * extern page_plane_t planes; // NBG0 and NBG1 of 16 colours, plane 2X1, 384 KB of characters
 * extern uint32_t ground_at(void *user, uint32_t plane, int32_t x, int32_t y);
 * extern bool ground_load(void *user, uint32_t cell, uint32_t *chars, uint8_t *palettes);
 * static uint32_t work[CELL_CACHE_WORK_BYTES(320, 1000, 6, 32, 2, 640, 448) / 4 + 1];
 * static cell_cache_t cache;
 *
 * void start(uint32_t blank_name) {
 * 	const cell_cache_config_t config = {
 * 		.planes = &planes, .plane_count = 2, .side = 6, .width = 640, .height = 448, .places = 320, .cells = 1000,
 * 		.plane = { { .screen = VDP2_SCRN_NBG0, .stand_in = 0, .none_name = blank_name },
 * 		    { .screen = VDP2_SCRN_NBG1, .stand_in = CELL_CACHE_NONE, .none_name = blank_name } },
 * 		.at = ground_at, .load = ground_load, .work = work, .work_bytes = sizeof(work)
 * 	};
 * 	cell_cache_set(&cache, &config);
 * }
 * @endcode
 */
extern void cell_cache_set(cell_cache_t *cache, const cell_cache_config_t *config);

/**
 * Forgets every cell, the kept ones too, and the names in sight: for a new map over the same screens. The next
 * cell_cache_update() writes all of the view. Do it with the planes off the screen, or what is on it may show other
 * cells for a picture.
 *
 * @param cache The cache, set.
 *
 * ### Example
 * @code{.c}
 * extern cell_cache_t cache;
 * cell_cache_reset(&cache);
 * @endcode
 */
extern void cell_cache_reset(cell_cache_t *cache);

/**
 * Loads a cell and keeps it for good (the file's top, "A third kind"). Writes its characters now: call it where VRAM
 * writes are fine.
 *
 * @param cache The cache, set.
 * @param cell A cell number.
 * @return True when it is in its place; false when load() said not yet or there is no place to give, and nothing is
 *  kept.
 *
 * ### Example
 * @code{.c}
 * extern cell_cache_t cache;
 * while (!cell_cache_keep(&cache, 999)) {
 * 	// the border's cell is on its way
 * }
 * @endcode
 */
extern bool cell_cache_keep(cell_cache_t *cache, uint32_t cell);

/**
 * The view's corner for the next cell_cache_update(), in dots of the map, either sign. Writes nothing.
 *
 * @param cache The cache, set.
 * @param x Dots across.
 * @param y Dots down.
 *
 * ### Example
 * @code{.c}
 * extern cell_cache_t cache;
 * cell_cache_view_set(&cache, 960, -16);
 * @endcode
 */
extern void cell_cache_view_set(cell_cache_t *cache, int32_t x, int32_t y);

/**
 * The map changed at a position: if it is in sight, the next cell_cache_update() asks at() again and writes its names.
 * Out of sight there is nothing to do, as at() is asked when it comes in.
 *
 * @param cache The cache, set.
 * @param plane The plane, below plane_count.
 * @param x The position, in cells.
 * @param y The position, in cells.
 *
 * ### Example
 * @code{.c}
 * extern cell_cache_t cache;
 * cell_cache_cell_changed(&cache, 1, 12, 7); // something lies on that cell now
 * @endcode
 */
extern void cell_cache_cell_changed(cell_cache_t *cache, uint32_t plane, int32_t x, int32_t y);

/**
 * A picture's work (the file's top, "A picture"): releases the cells that left the screen, takes the changed positions,
 * asks again for what was missing, loads what comes in, writes the names that are new, sets the scroll registers of the
 * planes (which the next vdp2_sync() takes) and loads up to budget cells past the view, on the side it is moving to.
 *
 * Costs, in SH-2 cycles on the native emulator (not measured on the console), with the VDP2 showing the planes and a
 * load() that does next to nothing, so the program's own unpacking comes on top. sdk/tests/cell_cache prints them.
 *
 * | cells                 | a cell loaded | 16 dots further, 1 plane | 2 planes       | a still picture |
 * | 3 x 3, 16 colours     | 1300 to 1350  | 23000 to 24000           | 40000 to 42000 | about 2200      |
 * | 3 x 3, 256 colours    | 1950          |                          | 47000          | about 2200      |
 * | 6 x 6, 16 colours     | 3000 to 3150  | 15000 to 16500           | 25000 to 28000 | about 2200      |
 *
 * A 16-dot step takes in a column of cells, so its figure includes their loads.
 *
 * @param cache The cache, set.
 * @param budget The most cells to load past what is needed.
 *
 * ### Example
 * @code{.c}
 * extern cell_cache_t cache;
 * vdp2_sync_wait();
 * cell_cache_view_set(&cache, 16, 0);
 * cell_cache_update(&cache, 4);
 * vdp2_sync();
 * @endcode
 */
extern void cell_cache_update(cell_cache_t *cache, uint32_t budget);

/**
 * The cache's counts.
 *
 * @param cache The cache, set.
 * @return They, valid as long as the cache.
 *
 * ### Example
 * @code{.c}
 * extern cell_cache_t cache;
 * const bool whole = cell_cache_stats_get(&cache)->missing == 0;
 * @endcode
 */
extern const cell_cache_stats_t *cell_cache_stats_get(const cell_cache_t *cache);

__END_DECLS

#endif /* !_LAYER2D_CELL_CACHE_H_ */
