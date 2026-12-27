/**
 *    Name:         tile_map.c
 *    Description:  libgame2d's tile maps (#46): satasset's tile sets and maps on the VDP2's scroll planes, through
 *                  liblayer2d's scroll_plane (#122), each shown in the frames that draw it.
 *    Version:      0.8.0
 *    Created:      30-11-2026
 *    Modified:     26-12-2026 (0.8.0: maps over one tile set, its tiles in VRAM once, #1074);
 *                  22-12-2026 (0.7.3: the display stays off from a load to its frame, #920);
 *                  21-12-2026 (0.7.2: a mosaic's size is every map's that has one, #859);
 *                  21-12-2026 (0.7.1: getTile by shifts, #929);
 *                  12-12-2026 (#720: the tile maps beside the rotation map; #721: the maps behind numbered from 1; #718: blend, windows, the tables' VRAM; #717: line scroll and mosaic; #716: a load says the registers are new; 01-12: #385 a map from before unloadTileMaps stops on an assert)
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2).
 */

#include <stddef.h>
#include <stdlib.h>

#include <vdp.h>

#include "../liblayer2d/loading.h"
#include "../liblayer2d/rotation_plane.h"
#include "../liblayer2d/scroll_plane.h"

#include "../liblayer2d/window.h"

#include "game2d-internal.h"

// satasset's map is the two-word pattern name (docs/decisions.md, #129; Figure 4.9, p. 69): vertical flip bit 31,
// horizontal flip bit 30, the palette number in bits 22-16 and the character number in bits 14-0, both from 0. A
// character number counts in 20H bytes (Table 4.2, p. 53), and a palette number in 16 colours, so a 256-colour
// bank is 16 of them.
#define NAME_FLIP_V		0x80000000U
#define NAME_FLIP_H		0x40000000U
#define NAME_PALETTE(name)	(((name) >> 16) & 0x7F)
#define NAME_CHAR(name)		((name) & 0x7FFF)
#define CHAR_SIZE		0x20
#define PALETTE_SIZE		16

// The pattern names' bank: VRAM-B1, with timings for the CPU (p. 35), as drawTileMap writes the tiles that come into
// view whenever it is called. All of them in one bank keeps to p. 33, which lets no more than two be read, and in
// dbgio's one, so the screen of an assert reads its names from that bank too (#344).
#define NAMES_BANK		3

// BGON (p. 49): NxON bit x, and NxTPON bit 8 + x, which shows the transparent code.
#define BGON_ON(map)		(1U << (map))
#define BGON_OPAQUE(map)	(0x100U << (map))

// The scroll is a fix16_t's integer part.
#define SCROLL_MIN		INT16_MIN
#define SCROLL_MAX		INT16_MAX

static plane_t _planes[GAME_TILE_MAPS_MAX];
static plane_cell_t *_cells[GAME_TILE_MAPS_MAX];
static bool _front[GAME_TILE_MAPS_MAX];
static bool _drawn[GAME_TILE_MAPS_MAX];
// Where drawTileMap put each map this frame: a load puts the planes back at (0, 0), and those drawn go back here.
static fix16_t _scroll_x[GAME_TILE_MAPS_MAX];
static fix16_t _scroll_y[GAME_TILE_MAPS_MAX];
static plane_layer_t _layer;
static uint8_t _count;
// The unloadTileMaps calls so far: a map keeps the number it was loaded under, and one from before the last unload is
// no longer the map at its index (#385). It comes round after 2^32 unloads, past any game's.
static uint32_t _unloads;

static const vdp2_scrn_t _screens[GAME_TILE_MAPS_MAX] = {
	VDP2_SCRN_NBG0, VDP2_SCRN_NBG1, VDP2_SCRN_NBG2, VDP2_SCRN_NBG3
};

// setTileMapLineScroll's maps (#717): NBG0 and NBG1, the screens with a line scroll table (ST-058-R2 5.3, p. 131).
#define LINE_MAPS		2
// A line's offset: the table's horizontal scroll keeps 11 integer bits (Figure 5.5, p. 133; scroll_plane.c's mask).
#define LINE_OFFSET_MIN		(-1024)
#define LINE_OFFSET_MAX		1023
// The mosaic's blocks: 1 to 16 dots each way (MZCTL, p. 118); 1 is none.
#define MOSAIC_MAX		16

// Each line map's table as setTileMapLineScroll left it this frame, and FRAME_SYNC_FIELD's of the frame before,
// which endFrame commits a field later (setFrameSync): the plane's horizontal scroll a line adds, as fix16_t.
static fix16_t _line_x[LINE_MAPS][GAME_LINE_SCROLL_LINES];
static fix16_t _line_x_shown[LINE_MAPS][GAME_LINE_SCROLL_LINES];
static bool _line_on[LINE_MAPS];
static bool _line_on_shown[LINE_MAPS];
// Each map's mosaic size, 1 for none.
static uint8_t _mosaic[GAME_TILE_MAPS_MAX];
// #718: each map's share of its colour plus 1 (0: no colour calculation).
static uint8_t _blend[GAME_TILE_MAPS_MAX];
// The tables' VRAM is kept out of the maps' (__game2d_tables_reserve).
static bool _tables_reserved;
// #720: a rotation map is loaded: VRAM-A0 and A1 are RBG0's, and its tables and colour RAM are kept.
static bool _rotation;
// A share is the VDP2's ratio n read the other way: top : second = (31 - n) : (n + 1) (ST-058-R2 pp. 243-244).
#define BLEND_RATIO_TOP		31
// window_screen_set's screen of each map: NBG0 to NBG3 in order.
static const window_screen_t _window_screens[GAME_TILE_MAPS_MAX] = {
	WINDOW_SCREEN_NBG0, WINDOW_SCREEN_NBG1, WINDOW_SCREEN_NBG2, WINDOW_SCREEN_NBG3
};

// The maps this frame has drawn so far on, and the others off.
static void
_display_set(void)
{
	const vdp2_scrn_disp_t shown = vdp2_scrn_display_get();
	uint16_t display = (uint16_t)shown;

	for (uint32_t i = 0; i < _count; i++) {
		display &= (uint16_t)~(BGON_ON(i) | BGON_OPAQUE(i));
		display |= (uint16_t)(_drawn[i] ? BGON_ON(i) : 0);
	}
	vdp2_scrn_display_set((vdp2_scrn_disp_t)display);
}

// endFrame's: the maps the frame drew are shown with it, and the next frame has drawn none. Only here is _drawn
// cleared: a load in the middle of a frame (_planes_set) keeps what the frame drew before it (#374).
static void
_frame_end(void)
{
	_display_set();
	for (uint32_t i = 0; i < GAME_TILE_MAPS_MAX; i++) {
		_drawn[i] = false;
	}
}

// The maps behind take 1 up, in load order, and those in front PRIORITY_FRONT_FIRST up: the numbers between are
// free for drawSpriteBlend's sprites (#721), whose number follows.
static void
_priorities_set(void)
{
	// RBG0 is behind every tile map: PRIORITY_MAP_FIRST, and the maps behind from the number over it (#720).
	uint8_t behind = _rotation ? 1 : 0;

	for (uint32_t i = 0; i < _count; i++) {
		behind = (uint8_t)(behind + (_front[i] ? 0 : 1));
	}
	// With four screens behind, the number under the sprites' is taken and drawSpriteBlend's is the one over them:
	// the maps in front start past it.
	uint8_t front = (behind < GAME_TILE_MAPS_MAX) ? PRIORITY_FRONT_FIRST : (uint8_t)(PRIORITY_BLEND_OVER + 1);

	behind = _rotation ? 1 : 0;
	for (uint32_t i = 0; i < _count; i++) {
		if (_front[i]) {
			assert((front <= PRIORITY_LAST) && "setTileMapFront: more maps in front than priorities over the sprites");
			vdp2_scrn_priority_set(_screens[i], front);
			front++;
		} else {
			vdp2_scrn_priority_set(_screens[i], PRIORITY_MAP_FIRST + behind);
			behind++;
		}
	}
	__game2d_blend_priority_set(behind);
}

// The line map i's table x: the CPU writes it into VRAM now and turns the screen's line scroll on in Janus's VDP2
// register shadow (plane_lines_set): one horizontal scroll a display line.
static void
_lines_write(uint32_t i, const fix16_t *x)
{
	const plane_lines_t lines = { .interval = 0, .x = x, .y = NULL, .zoom = NULL };

	plane_lines_set(&_layer, _screens[i], &lines);
}

// The VBLANK-IN's (frame.c, __game2d.tables_write): the tables of the frame whose registers were just committed, in
// the vertical blank, so the lines change with the registers and not in the middle of a field (#717).
static void
_tables_write(bool shown)
{
	for (uint32_t i = 0; (i < LINE_MAPS) && (i < _count); i++) {
		if (shown ? _line_on_shown[i] : _line_on[i]) {
			_lines_write(i, shown ? _line_x_shown[i] : _line_x[i]);
		}
	}
}

// FRAME_SYNC_FIELD's, after the commit: this frame's tables are the next commit's.
static void
_tables_keep(void)
{
	memcpy(_line_x_shown, _line_x, sizeof(_line_x));
	memcpy(_line_on_shown, _line_on, sizeof(_line_on));
}

// The mosaic of every map that has one: one size for all the screens (MZCTL holds one, p. 118), in Janus's VDP2
// register shadow.
static void
_mosaic_set(void)
{
	uint8_t screens = 0;
	uint8_t size = 1;

	for (uint32_t i = 0; i < _count; i++) {
		if (_mosaic[i] > 1) {
			screens |= (uint8_t)_screens[i];
			size = _mosaic[i];
		}
	}
	plane_mosaic_set(&_layer, screens, size, size);
}

static uint32_t
_tiles_bytes(const plane_t *plane)
{
	const uint32_t side = plane->big ? PLANE_TILE_DOTS_BIG : PLANE_CELL_DOTS;
	const uint32_t dots = plane->tile_count * side * side;

	return (plane->colours == PLANE_BANKS_COLOURS_256) ? dots : (dots / 2);
}

// #1074: a map whose tiles, by their address, are an earlier one's reads that one's in VRAM. The address is enough:
// _planes_set writes every map's tiles, so two maps over one array always have the same bytes. A map with more bytes
// than the earlier one has tiles of its own, as plane_t.cg_shared asks.
static void
_tiles_share(void)
{
	uint32_t colours_256 = 0;

	for (uint32_t i = 0; i < _count; i++) {
		colours_256 += (_planes[i].colours == PLANE_BANKS_COLOURS_256) ? 1 : 0;
	}
	for (uint32_t i = 0; i < _count; i++) {
		_planes[i].cg_shared = 0;
		// Beside a rotation map there is one bank free of names, VRAM-B0, and four maps of 256 colours reading
		// it take its eight timings (Table 3.3, p. 34), with none left for the CPU's in B1: the fourth reads its own.
		if (_rotation && (colours_256 == GAME_TILE_MAPS_MAX) && (i == (GAME_TILE_MAPS_MAX - 1))) {
			break;
		}
		for (uint32_t from = 0; from < i; from++) {
			if ((_planes[from].tiles == _planes[i].tiles) && (_planes[from].cg_shared == 0) &&
			    (_tiles_bytes(&_planes[i]) <= _tiles_bytes(&_planes[from]))) {
				_planes[i].cg_shared = PLANE_BANKS_CG_SHARED(from);
				break;
			}
		}
	}
}

// The maps' planes placed again, all of them: the plan of their banks and reads is one for all (plane_banks). With
// the display off, the CPU reaches any bank, timings or not (p. 35 asks for them in the display interval), and it
// stays off until the frame is shown (__game2d_display_hold).
static void
_planes_set(void)
{
	plane_layer_config_t config = PLANE_LAYER_CONFIG_DEFAULT;

	config.cram_first = CRAM_MAPS_FIRST;
	config.cram_count = _rotation ? (CRAM_ROTATION_FIRST - CRAM_MAPS_FIRST) : CRAM_MAPS_COUNT;
	// rotation_map.c puts RBG0's tables under libgame2d's whether these are kept or not.
	if (_tables_reserved || _rotation) {
		config.reserved[GAME_TABLES_BANK] += GAME_TABLES_BYTES;
	}
	if (_rotation) {
		// A bank RBG0 reads is its own in every cycle (RAMCTL RDBS, p. 149; p. 31): the maps keep to VRAM-B.
		config.reserved[VDP2_VRAM_BANK_A0] = PLANE_BANKS_BANK_SIZE;
		config.reserved[VDP2_VRAM_BANK_A1] = PLANE_BANKS_BANK_SIZE;
		config.reserved[GAME_TABLES_BANK] += ROTATION_TABLES_END_BYTES;
	}
	config.cpu_banks = (uint8_t)(1U << NAMES_BANK);

	__game2d_display_hold();

	_tiles_share();
	plane_layer_set(&_layer, _planes, _count, &config);
	_priorities_set();
	// plane_layer_set took the line scroll and the mosaic off (#717): they go back, the tables written now while the
	// display is off.
	for (uint32_t i = 0; (i < LINE_MAPS) && (i < _count); i++) {
		if (_line_on[i]) {
			_lines_write(i, _line_x[i]);
		}
	}
	_mosaic_set();
	// plane_layer_set put every plane at scroll (0, 0) with its window there: a map this frame drew before the load
	// goes back where it was drawn, its window written again by the CPU while the display is off (#374).
	for (uint32_t i = 0; i < _count; i++) {
		if (_drawn[i]) {
			plane_scroll_set(&_layer, _screens[i], _scroll_x[i], _scroll_y[i]);
		}
	}
	_display_set();

	__game2d_regs_fresh();
	vdp2_sync();
	vdp2_sync_wait();
}

void
__game2d_map_cells(const TileMapAsset *asset, plane_cell_t *cells)
{
	const uint32_t entries = (uint32_t)asset->mapWidth * asset->mapHeight;
	const uint32_t tile_chars = asset->tileSize / CHAR_SIZE;
	const uint32_t bank_palettes = (asset->bpp == BPP_256) ? (GAME_SPRITE_PALETTE_SIZE / PALETTE_SIZE) : 1;

	for (uint32_t i = 0; i < entries; i++) {
		const uint32_t name = asset->map[i];

		cells[i] = PLANE_CELL(NAME_CHAR(name) / tile_chars, NAME_PALETTE(name) / bank_palettes,
		    (((name & NAME_FLIP_H) != 0) ? PLANE_FLIP_H : 0) | (((name & NAME_FLIP_V) != 0) ? PLANE_FLIP_V : 0));
	}
}

TileMap
loadTileMap(const TileMapAsset *asset)
{
	GAME2D_READY("loadTileMap");
	assert((asset != NULL) && (asset->tiles != NULL) && (asset->map != NULL) && (asset->palettes != NULL) &&
	    "loadTileMap: no map");
	assert(((asset->bpp == BPP_16) || (asset->bpp == BPP_256)) && "loadTileMap: tiles of 4 or 8 bits a dot");
	assert(((asset->tileSide == PLANE_CELL_DOTS) || (asset->tileSide == PLANE_TILE_DOTS_BIG)) &&
	    "loadTileMap: tiles of 8x8 or 16x16 dots");
	assert((_count < GAME_TILE_MAPS_MAX) && "loadTileMap: more than GAME_TILE_MAPS_MAX maps");

	const uint32_t entries = (uint32_t)asset->mapWidth * asset->mapHeight;
	plane_cell_t * const cells = malloc(entries * sizeof(plane_cell_t));

	assert((cells != NULL) && "loadTileMap: no work RAM for the map");

	__game2d_map_cells(asset, cells);

	const uint8_t index = _count;

	_cells[index] = cells;
	_front[index] = false;
	_planes[index] = (plane_t){
		.screen = _screens[index],
		.colours = (asset->bpp == BPP_16) ? PLANE_BANKS_COLOURS_16 : PLANE_BANKS_COLOURS_256,
		.tiles = asset->tiles,
		.tile_count = asset->tileCount,
		.big = (asset->tileSide == PLANE_TILE_DOTS_BIG),
		.map = cells,
		.map_width = asset->mapWidth,
		.map_height = asset->mapHeight,
		.palettes = asset->palettes,
		.palette_count = asset->paletteCount,
		.priority = (uint8_t)(PRIORITY_MAP_FIRST + index),
		.pn_bank = NAMES_BANK,
		.cg_bank = PLANE_BANKS_ANY
	};
	_count++;
	_planes_set();
	__game2d.frame_end = _frame_end;

	return (TileMap){
		.index = index,
		.width = asset->mapWidth * asset->tileSide,
		.height = asset->mapHeight * asset->tileSide,
		.unloads = _unloads
	};
}

void
unloadTileMaps(void)
{
	GAME2D_READY("unloadTileMaps");

	for (uint32_t i = 0; i < GAME_TILE_MAPS_MAX; i++) {
		_drawn[i] = false;
	}
	// The planes off the screen before their maps go, and the screen with them, as the loads that may follow keep it
	// (#920); none loaded, nothing to hide.
	if (_count > 0) {
		_display_set();
		__game2d_display_hold();
	}

	for (uint32_t i = 0; i < _count; i++) {
		free(_cells[i]);
		_cells[i] = NULL;
	}
	_count = 0;
	_unloads++;
	__game2d.frame_end = NULL;
	// The maps' line scroll and mosaic go with them (#717); the next placement turns both off.
	for (uint32_t i = 0; i < LINE_MAPS; i++) {
		_line_on[i] = false;
		_line_on_shown[i] = false;
	}
	for (uint32_t i = 0; i < GAME_TILE_MAPS_MAX; i++) {
		_mosaic[i] = 1;
		// The screens' colour calculation and windows off: the next maps start without them (#718).
		if (_blend[i] != 0) {
			vdp2_scrn_cc_unset(_screens[i]);
		}
		_blend[i] = 0;
		window_screen_set(_window_screens[i], NULL);
	}
	__game2d.tables_write = NULL;
	__game2d.tables_keep = NULL;
}

static void
_check(TileMap map)
{
	assert((map.width != 0) && (map.index < _count) && "game2d: a tile map that isn't loaded (loadTileMap)");
	// The index alone would pass once another map takes it after an unload, and act on that map.
	assert((map.unloads == _unloads) && "game2d: a tile map from before unloadTileMaps");
	(void)map;
}

void
setTileMapFront(TileMap map, bool front)
{
	_check(map);
	_front[map.index] = front;
	_priorities_set();
}

void
drawTileMap(TileMap map, int x, int y)
{
	GAME2D_READY("drawTileMap");
	_check(map);
	assert(!_drawn[map.index] && "drawTileMap: the same map twice in a frame");

	// The plane's dot at the screen's top left.
	const int scroll_x = __game2d.camera.x - x;
	const int scroll_y = __game2d.camera.y - y;

	assert((scroll_x >= SCROLL_MIN) && (scroll_x <= SCROLL_MAX) && (scroll_y >= SCROLL_MIN) &&
	    (scroll_y <= SCROLL_MAX) && "drawTileMap: the map's corner further than 32767 dots from the screen's");

	_scroll_x[map.index] = fix16_int32_from(scroll_x);
	_scroll_y[map.index] = fix16_int32_from(scroll_y);
	plane_scroll_set(&_layer, _screens[map.index], _scroll_x[map.index], _scroll_y[map.index]);
	_drawn[map.index] = true;
}

// The loading screen's pieces that are a map's (#914, loading.h): its screen, and its colours in the layer's region of
// colour RAM.
void
loadingMapScroll(struct loading_piece *piece, TileMap map, int x, int y, int fields)
{
	_check(map);
	assert((piece != NULL) && (fields >= 1) && "loadingMapScroll: no piece, or a step of no fields");
	assert((x >= SCROLL_MIN) && (x <= SCROLL_MAX) && (y >= SCROLL_MIN) && (y <= SCROLL_MAX) &&
	    "loadingMapScroll: more than 32767 dots a step");

	// The scroll is the plane's dot at the screen's top left, so a map that goes right scrolls to the left.
	*piece = (loading_piece_t)LOADING_SCROLL(_screens[map.index], (uint16_t)fields, fix16_int32_from(-x),
	    fix16_int32_from(-y));
}

void
loadingMapBlink(struct loading_piece *piece, TileMap map, int fields)
{
	_check(map);
	assert((piece != NULL) && (fields >= 1) && "loadingMapBlink: no piece, or a step of no fields");

	*piece = (loading_piece_t)LOADING_BLINK(_screens[map.index], (uint16_t)fields);
}

void
loadingMapColors(struct loading_piece *piece, TileMap map, int palette, int first, int count, int fields)
{
	_check(map);

	const plane_t * const plane = &_planes[map.index];
	const int size = (plane->colours == PLANE_BANKS_COLOURS_256) ? GAME_SPRITE_PALETTE_SIZE : PALETTE_SIZE;

	assert((piece != NULL) && (fields >= 1) && "loadingMapColors: no piece, or a step of no fields");
	assert((palette >= 0) && (palette < plane->palette_count) && (first >= 0) && (count >= 2) &&
	    ((first + count) <= size) && "loadingMapColors: colours outside the map's palettes");

	*piece = (loading_piece_t)LOADING_COLOURS(VDP2_CRAM_ADDR(_layer.nbg[map.index].cram_region +
	    ((uint32_t)palette * (uint32_t)size) + (uint32_t)first), (uint16_t)count, (uint16_t)fields);
}

int
getTile(TileMap map, int x, int y)
{
	_check(map);

	const plane_t * const plane = &_planes[map.index];

	if ((x < 0) || (y < 0) || (x >= map.width) || (y >= map.height)) {
		return GAME_NO_TILE;
	}

	// Each side a constant, so the division is a shift: by a side read at run time it is libgcc's loop, twice a call
	// (#929).
	const uint32_t column = plane->big ? ((uint32_t)x / PLANE_TILE_DOTS_BIG) : ((uint32_t)x / PLANE_CELL_DOTS);
	const uint32_t row = plane->big ? ((uint32_t)y / PLANE_TILE_DOTS_BIG) : ((uint32_t)y / PLANE_CELL_DOTS);

	return PLANE_CELL_TILE(plane->map[(row * plane->map_width) + column]);
}

void
setTileMapLineScroll(TileMap map, const int *offsets)
{
	GAME2D_READY("setTileMapLineScroll");
	_check(map);

	const uint32_t i = map.index;

	assert((i < LINE_MAPS) && "setTileMapLineScroll: only the first two maps loaded (NBG0, NBG1) have line scroll tables");
	if (offsets == NULL) {
		if (_line_on[i]) {
			_line_on[i] = false;
			plane_lines_set(&_layer, _screens[i], NULL);
		}
		return;
	}
	for (uint32_t line = 0; line < GAME_LINE_SCROLL_LINES; line++) {
		assert((offsets[line] >= LINE_OFFSET_MIN) && (offsets[line] <= LINE_OFFSET_MAX) &&
		    "setTileMapLineScroll: an offset past -1024..1023 (the table's 11 integer bits)");
		// A line moved right is the plane's scroll less the offset.
		_line_x[i][line] = fix16_int32_from(-offsets[line]);
	}
	if (!_planes[i].line_scroll) {
		// The table's room is planned with the maps' (scroll_plane.h): they are placed again, as a load does.
		_planes[i].line_scroll = true;
		_line_on[i] = true;
		_planes_set();
	} else if (!_line_on[i]) {
		// The VDP2 reads no table of the screen until the registers that turn it on are committed: written now.
		_line_on[i] = true;
		_lines_write(i, _line_x[i]);
	}
	__game2d.tables_write = _tables_write;
	__game2d.tables_keep = _tables_keep;
}

void
setTileMapMosaic(TileMap map, int size)
{
	GAME2D_READY("setTileMapMosaic");
	_check(map);
	assert((size >= 1) && (size <= MOSAIC_MAX) && "setTileMapMosaic: a size past 1..16 (MZCTL)");

	_mosaic[map.index] = (uint8_t)size;
	// The VDP2 has one size for all its screens (MZCTL, p. 118): the new one is the other maps' too (#859).
	for (uint32_t i = 0; (size > 1) && (i < _count); i++) {
		if (_mosaic[i] > 1) {
			_mosaic[i] = (uint8_t)size;
		}
	}
	_mosaic_set();
}

void
__game2d_tables_reserve(void)
{
	if (_tables_reserved) {
		return;
	}
	_tables_reserved = true;
	if (_count > 0) {
		_planes_set();
	}
}

void
setTileMapBlend(TileMap map, int share)
{
	GAME2D_READY("setTileMapBlend");
	_check(map);
	assert((share >= 0) && (share <= GAME_BLEND_NONE) && "setTileMapBlend: a share past 0..32");

	const vdp2_scrn_t screen = _screens[map.index];

	if (share == GAME_BLEND_NONE) {
		vdp2_scrn_cc_unset(screen);
		_blend[map.index] = 0;
		return;
	}
	// The ratio of the top image's screen (CCMD 0, CCRTMD 0, p. 240): the map's own when it is the top.
	vdp2_scrn_cc_mode_set(VDP2_SCRN_CC_RATIO_TOP);
	vdp2_scrn_cc_ratio_set(screen, (uint8_t)(BLEND_RATIO_TOP - share));
	vdp2_scrn_cc_set(screen);
	_blend[map.index] = (uint8_t)(share + 1);
}

void
setTileMapWindow(TileMap map, ScreenWindow window, WindowShow show)
{
	GAME2D_READY("setTileMapWindow");
	_check(map);
	assert(((window == SCREEN_WINDOW_0) || (window == SCREEN_WINDOW_1)) && "setTileMapWindow: SCREEN_WINDOW_0 or SCREEN_WINDOW_1");
	assert(((show == WINDOW_SHOWS_ALL) || (show == WINDOW_SHOWS_INSIDE) || (show == WINDOW_SHOWS_OUTSIDE)) &&
	    "setTileMapWindow: WINDOW_SHOWS_ALL, _INSIDE or _OUTSIDE");

	if (show == WINDOW_SHOWS_ALL) {
		window_screen_set(_window_screens[map.index], NULL);
		return;
	}
	// A transparent process window's area is where the screen is hidden (window.h): shown inside is hidden outside.
	const window_area_t area = (show == WINDOW_SHOWS_INSIDE) ? WINDOW_AREA_OUTSIDE : WINDOW_AREA_INSIDE;
	window_use_t use = { .logic = WINDOW_LOGIC_OR };

	if (window == SCREEN_WINDOW_0) {
		use.w0 = true;
		use.w0_area = area;
	} else {
		use.w1 = true;
		use.w1_area = area;
	}
	window_screen_set(_window_screens[map.index], &use);
}

void
__game2d_rotation_reserve(bool on)
{
	_rotation = on;
	if (_count > 0) {
		_planes_set();
	} else {
		_priorities_set();
	}
}
