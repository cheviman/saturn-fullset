/**
 *    Name:         game2d_maps.c
 *    Description:  libgame2d's tile maps, windows and rotation map on the PC (#27): each call checks its arguments
 *                  as the Saturn's does (libgame2d's tile_map.c, screen_window.c and rotation_map.c) and writes its
 *                  line of the trace; getTile reads the map, and nothing is drawn
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>
#include <stdio.h>

#include "host-internal.h"

// satasset's bits a dot of a tile map's tiles, and the tiles' sides.
#define BPP_16			4
#define BPP_256			8
#define SIDE_SMALL		8
#define SIDE_BIG		16
// A map entry's tile number (liblayer2d's PLANE_CELL_TILE).
#define CELL_TILE(cell)		((int)((cell) & 0xFFFF))
// The limits of the Saturn's tile_map.c: the maps with a line scroll table (NBG0 and NBG1), a line's offset, the
// mosaic's blocks.
#define LINE_MAPS		2
#define LINE_OFFSET_MIN		(-1024)
#define LINE_OFFSET_MAX		1023
#define MOSAIC_MAX		16
// The limits of rotation_map.c: the smallest scale, and the eye's height over the floor.
#define ROTATION_SCALE_MAX	128
#define SCALE_MIN		((GAME_SCALE_ONE / ROTATION_SCALE_MAX) + 1)
#define FLOOR_HEIGHT_MAX	127
// A trace line of a value or two a line of the screen: " -1024" or " 351:352".
#define LINES_TEXT_SIZE		(64 + (GAME_HEIGHT * 24))

static const TileMapAsset *_assets[GAME_TILE_MAPS_MAX];
static int _count;
static uint32_t _unloads;
static int _mosaic[GAME_TILE_MAPS_MAX];
// The frame that last drew each map, plus one: 0 none.
static uint32_t _drawn[GAME_TILE_MAPS_MAX];

static bool _rotation_loaded;
static uint32_t _rotation_unloads;

static char _text[LINES_TEXT_SIZE];

static void
_asset_check(const TileMapAsset *asset)
{
	assert((asset != NULL) && (asset->tiles != NULL) && (asset->map != NULL) && (asset->palettes != NULL) &&
	    "loadTileMap, loadRotationMap: no map");
	assert(((asset->bpp == BPP_16) || (asset->bpp == BPP_256)) &&
	    "loadTileMap, loadRotationMap: tiles of 4 or 8 bits a dot");
	assert(((asset->tileSide == SIDE_SMALL) || (asset->tileSide == SIDE_BIG)) &&
	    "loadTileMap, loadRotationMap: tiles of 8x8 or 16x16 dots");
	(void)asset;
}

static void
_check(TileMap map)
{
	assert((map.width != 0) && (map.index < _count) && "game2d: a tile map that isn't loaded (loadTileMap)");
	assert((map.unloads == _unloads) && "game2d: a tile map from before unloadTileMaps");
	(void)map;
}

static void
_window_check(ScreenWindow window)
{
	assert(((window == SCREEN_WINDOW_0) || (window == SCREEN_WINDOW_1)) && "window: SCREEN_WINDOW_0 or SCREEN_WINDOW_1");
	(void)window;
}

TileMap
loadTileMap(const TileMapAsset *asset)
{
	GAME2D_READY("loadTileMap");
	_asset_check(asset);
	assert((_count < GAME_TILE_MAPS_MAX) && "loadTileMap: more than GAME_TILE_MAPS_MAX maps");

	//? The Saturn stops too when the maps' tiles don't fit VDP2 VRAM; they aren't counted here.
	const TileMap map = {
		.index = _count,
		.width = asset->mapWidth * asset->tileSide,
		.height = asset->mapHeight * asset->tileSide,
		.unloads = _unloads
	};

	_assets[_count] = asset;
	_mosaic[_count] = 1;
	_drawn[_count] = 0;
	_count++;
	host_trace("loadTileMap %d: %d x %d", map.index, map.width, map.height);
	return map;
}

void
unloadTileMaps(void)
{
	GAME2D_READY("unloadTileMaps");

	_count = 0;
	_unloads++;
	host_trace("unloadTileMaps");
}

void
setTileMapFront(TileMap map, bool front)
{
	GAME2D_READY("setTileMapFront");
	_check(map);
	host_trace("setTileMapFront %d %d", map.index, (int)front);
}

void
setTileMapLineScroll(TileMap map, const int *offsets)
{
	int length;

	GAME2D_READY("setTileMapLineScroll");
	_check(map);
	assert((map.index < LINE_MAPS) &&
	    "setTileMapLineScroll: only the first two maps loaded (NBG0, NBG1) have line scroll tables");

	if (offsets == NULL) {
		host_trace("setTileMapLineScroll %d off", map.index);
		return;
	}
	length = snprintf(_text, sizeof(_text), "setTileMapLineScroll %d", map.index);
	for (int i = 0; i < GAME_LINE_SCROLL_LINES; i++) {
		assert((offsets[i] >= LINE_OFFSET_MIN) && (offsets[i] <= LINE_OFFSET_MAX) &&
		    "setTileMapLineScroll: an offset past -1024..1023 (the table's 11 integer bits)");
		length += snprintf(&_text[length], sizeof(_text) - (size_t)length, " %d", offsets[i]);
	}
	host_trace("%s", _text);
}

void
setTileMapMosaic(TileMap map, int size)
{
	GAME2D_READY("setTileMapMosaic");
	_check(map);
	assert((size >= 1) && (size <= MOSAIC_MAX) && "setTileMapMosaic: a size past 1..16 (MZCTL)");
	for (int i = 0; i < _count; i++) {
		assert(((i == map.index) || (size == 1) || (_mosaic[i] <= 1) || (_mosaic[i] == size)) &&
		    "setTileMapMosaic: another map has a mosaic of another size, and the VDP2 has one for all (MZCTL)");
	}

	_mosaic[map.index] = size;
	host_trace("setTileMapMosaic %d %d", map.index, size);
}

void
setTileMapBlend(TileMap map, int share)
{
	GAME2D_READY("setTileMapBlend");
	_check(map);
	assert((share >= 0) && (share <= GAME_BLEND_NONE) && "setTileMapBlend: a share past 0..32");
	host_trace("setTileMapBlend %d %d", map.index, share);
}

void
drawTileMap(TileMap map, int x, int y)
{
	GAME2D_READY("drawTileMap");
	_check(map);
	assert((_drawn[map.index] != __game2d.frame + 1) && "drawTileMap: the same map twice in a frame");

	x -= __game2d.camera.x;
	y -= __game2d.camera.y;
	assert((-x >= INT16_MIN) && (-x <= INT16_MAX) && (-y >= INT16_MIN) && (-y <= INT16_MAX) &&
	    "drawTileMap: the map's corner further than 32767 dots from the screen's");
	_drawn[map.index] = __game2d.frame + 1;
	host_trace("drawTileMap %d %d %d", map.index, x, y);
}

int
getTile(TileMap map, int x, int y)
{
	_check(map);
	if ((x < 0) || (y < 0) || (x >= map.width) || (y >= map.height)) {
		return GAME_NO_TILE;
	}

	const TileMapAsset * const asset = _assets[map.index];

	return CELL_TILE(asset->map[((y / asset->tileSide) * asset->mapWidth) + (x / asset->tileSide)]);
}

void
setWindow(ScreenWindow window, int x, int y, int width, int height)
{
	GAME2D_READY("setWindow");
	_window_check(window);
	assert((width >= 1) && (height >= 1) && (x >= 0) && (y >= 0) && (x + width <= GAME_WIDTH) &&
	    (y + height <= GAME_HEIGHT) && "setWindow: a rectangle on the screen, a dot or more each way");
	host_trace("setWindow %d %d %d %d %d", (int)window, x, y, width, height);
}

void
setWindowLines(ScreenWindow window, int y, int count, const WindowSpan *spans)
{
	int length;

	GAME2D_READY("setWindowLines");
	_window_check(window);
	assert((spans != NULL) && (count >= 1) && (y >= 0) && (y + count <= GAME_HEIGHT) &&
	    "setWindowLines: lines y to y + count - 1 on the screen, one or more");

	length = snprintf(_text, sizeof(_text), "setWindowLines %d %d %d", (int)window, y, count);
	for (int i = 0; i < count; i++) {
		assert((spans[i].width >= 1) && (spans[i].x >= 0) && (spans[i].x + spans[i].width <= GAME_WIDTH) &&
		    "setWindowLines: a span on the screen, a dot or more");
		length += snprintf(&_text[length], sizeof(_text) - (size_t)length, " %d:%d", spans[i].x, spans[i].width);
	}
	host_trace("%s", _text);
}

void
setTileMapWindow(TileMap map, ScreenWindow window, WindowShow show)
{
	GAME2D_READY("setTileMapWindow");
	_check(map);
	_window_check(window);
	assert(((show == WINDOW_SHOWS_ALL) || (show == WINDOW_SHOWS_INSIDE) || (show == WINDOW_SHOWS_OUTSIDE)) &&
	    "setTileMapWindow: WINDOW_SHOWS_ALL, _INSIDE or _OUTSIDE");
	host_trace("setTileMapWindow %d %d %d", map.index, (int)window, (int)show);
}

static void
_rotation_check(RotationMap map)
{
	assert(_rotation_loaded && (map.unloads == _rotation_unloads) &&
	    "game2d: a rotation map that isn't loaded (loadRotationMap)");
	(void)map;
}

RotationMap
loadRotationMap(const TileMapAsset *asset)
{
	GAME2D_READY("loadRotationMap");
	_asset_check(asset);
	assert(!_rotation_loaded && "loadRotationMap: a second rotation map (unloadRotationMap first)");

	const RotationMap map = {
		.width = asset->mapWidth * asset->tileSide,
		.height = asset->mapHeight * asset->tileSide,
		.unloads = _rotation_unloads
	};

	_rotation_loaded = true;
	host_trace("loadRotationMap: %d x %d", map.width, map.height);
	return map;
}

void
unloadRotationMap(void)
{
	GAME2D_READY("unloadRotationMap");
	if (!_rotation_loaded) {
		return;
	}
	_rotation_loaded = false;
	_rotation_unloads++;
	host_trace("unloadRotationMap");
}

void
drawRotationMap(RotationMap map, int x, int y, int angle, int scale)
{
	GAME2D_READY("drawRotationMap");
	_rotation_check(map);
	assert((scale >= SCALE_MIN) && "drawRotationMap: a scale under 3 (kx past 128 plane dots a screen dot)");
	host_trace("drawRotationMap %d %d %d %d", x - __game2d.camera.x, y - __game2d.camera.y, angle, scale);
}

void
drawRotationFloor(RotationMap map, int x, int y, int heading, int height, int horizon)
{
	GAME2D_READY("drawRotationFloor");
	_rotation_check(map);
	assert((height >= 1) && (height <= FLOOR_HEIGHT_MAX) && "drawRotationFloor: a height past 1..127");
	assert((horizon >= 0) && (horizon < GAME_HEIGHT - 1) && "drawRotationFloor: a horizon past the screen's lines");
	host_trace("drawRotationFloor %d %d %d %d %d", x, y, heading, height, horizon);
}
