/**
 *    Name:         rotation_map.c
 *    Description:  libgame2d's rotation screen (#720): one map on RBG0, turned and scaled (drawRotationMap) or laid
 *                  as a floor in perspective (drawRotationFloor), beside the tile maps. liblayer2d's rotation layer
 *                  does the work (rotation_plane.h); this file gives it its banks, its colour RAM and its priority.
 *    Version:      0.1.2
 *    Created:      12-12-2026
 *    Modified:     22-12-2026 (0.1.2: the display stays off from a load to its frame, #920);
 *                  21-12-2026 (0.1.1: the map's point taken inside the map, #862);
 *                  12-12-2026
 *    Author:       Sebastian Toyos
 *
 *    RBG0 takes VRAM-A0 (its pattern names) and A1 (its tiles) whole: a bank the rotation screen reads is its own
 *    in every cycle, and its cycle pattern is ignored (RAMCTL RDBS, p. 149; p. 31), so the tile maps are placed
 *    again in VRAM-B0 and B1 (tile_map.c). Its parameter and coefficient tables are at VRAM-B1's end, under
 *    libgame2d's tables and dbgio's (tables_at_end), read in the blanks and not in the cycle patterns (Table 3.5,
 *    p. 40; //? rotation_plane.h says what isn't known of that). Its palettes take the last 256 entries of the maps'
 *    colour RAM (CRAM_ROTATION_FIRST).
 */

#include <assert.h>
#include <stdlib.h>

#include <gamemath/angle.h>
#include <gamemath/fix16.h>
#include <vdp.h>

#include "../liblayer2d/rotation_plane.h"

#include "game2d-internal.h"

// The map seen from the screen's centre: the view point P and the centre C there (rotation_plane.h's formula).
#define VIEW_X			(GAME_WIDTH / 2)
#define VIEW_Y			(GAME_HEIGHT / 2)
// kx and ky keep under 128 plane dots a screen dot (Figure 6.2, p. 154): the smallest scale is one past 256 / 128.
#define SCALE_MIN		((GAME_SCALE_ONE / ROTATION_SCALE_MAX) + 1)
#define ROTATION_SCALE_MAX	128
// The eye's height over the floor keeps a coefficient to 7 integer bits (rotation_floor_t): 1 to 127 plane dots.
#define FLOOR_HEIGHT_MAX	127
// BGON R0ON (p. 49): RBG0 on, its transparent code transparent (R0TPON 0).
#define BGON_R0ON		0x0010U

// What a frame asked of RBG0: a view or a floor. The tables go into VRAM in the blank where the frame's registers
// are committed (the tile maps' line tables' way, #717), so the screen turns with the sprites; _shown is
// FRAME_SYNC_FIELD's, the frame before's.
typedef struct rotation_want {
	bool on;
	bool floor;
	rotation_view_t view;
	rotation_floor_t ground;
} rotation_want_t;

static rotation_plane_t _plane;
static rotation_layer_t _layer;
static plane_cell_t *_cells;
static bool _loaded;
static uint32_t _unloads;
static rotation_want_t _want;
static rotation_want_t _shown;

static void
_check(RotationMap map)
{
	assert(_loaded && (map.unloads == _unloads) && "game2d: a rotation map that isn't loaded (loadRotationMap)");
	(void)map;
}

// A coordinate of the map's point, inside the map (#862). The map repeats over the whole plane (ROTATION_OVER_REPEAT),
// so the picture is the same, and the table's shift, which holds -8192 to 8191 dots (Figure 6.2, p. 154), is never
// passed. A side is 512, 1024 or 2048 dots (rotation_image_t: one, two or four pages), so the remainder is a mask, a
// negative coordinate's too.
static int
_inside(int at, int side)
{
	return at & (side - 1);
}

// RBG0's BGON bit in Janus's shadow, the other screens' kept.
static void
_r0_display(bool on)
{
	const vdp2_scrn_disp_t shown = vdp2_scrn_display_get();
	const uint16_t display = (uint16_t)shown;

	vdp2_scrn_display_set((vdp2_scrn_disp_t)(on ? (display | BGON_R0ON) : (display & ~BGON_R0ON)));
}

static void
_write(bool shown)
{
	const rotation_want_t * const want = shown ? &_shown : &_want;

	if (!want->on) {
		return;
	}
	// The registers these set (KTCTL, KTAOF) go with the next commit: a frame that turns from a view to a floor or
	// back shows its table with the frame before's coefficient setting.
	if (want->floor) {
		rotation_floor_set(&_layer, ROTATION_PARAM_A, &want->ground);
	} else {
		rotation_view_set(&_layer, ROTATION_PARAM_A, &want->view);
	}
}

static void
_keep(void)
{
	_shown = _want;
}

void
__game2d_rotation_frame_end(void)
{
	if (!_loaded) {
		return;
	}
	// RBG0 is shown in the frames that drew it, as a tile map is; its bit goes with the frame's registers.
	_r0_display(_want.on);
}

void
__game2d_rotation_frame_next(void)
{
	_want.on = false;
}

// Places RBG0 with its banks and colour RAM, the display off while the VRAM is written and until the frame is shown,
// as tile_map.c does.
static void
_layer_set(void)
{
	rotation_layer_config_t config = ROTATION_LAYER_CONFIG_DEFAULT;

	config.cram_first = CRAM_ROTATION_FIRST;
	config.cram_count = CRAM_ROTATION_COUNT;
	config.rbg0_pn_bank = VDP2_VRAM_BANK_A0;
	config.rbg0_cg_bank = VDP2_VRAM_BANK_A1;
	config.table_bank = GAME_TABLES_BANK;
	config.tables_at_end = true;
	// dbgio's, the back screen's and libgame2d's own tables stay under it.
	config.reserved[GAME_TABLES_BANK] += GAME_TABLES_BYTES;

	__game2d_display_hold();
	rotation_layer_set(&_layer, &_plane, 1, &config);
	// rotation_layer_set turned RBG0 on; its table is zero until a frame draws it.
	_r0_display(false);
	__game2d_regs_fresh();
	vdp2_sync();
	vdp2_sync_wait();
}

RotationMap
loadRotationMap(const TileMapAsset *asset)
{
	GAME2D_READY("loadRotationMap");
	assert((asset != NULL) && (asset->tiles != NULL) && (asset->map != NULL) && (asset->palettes != NULL) &&
	    "loadRotationMap: no map");
	assert(!_loaded && "loadRotationMap: a second rotation map (unloadRotationMap first)");
	assert(((asset->bpp == BPP_16) || (asset->bpp == BPP_256)) && "loadRotationMap: tiles of 4 or 8 bits a dot");
	assert(((asset->tileSide == PLANE_CELL_DOTS) || (asset->tileSide == PLANE_TILE_DOTS_BIG)) &&
	    "loadRotationMap: tiles of 8x8 or 16x16 dots");

	const uint32_t entries = (uint32_t)asset->mapWidth * asset->mapHeight;
	plane_cell_t * const cells = malloc(entries * sizeof(plane_cell_t));

	assert((cells != NULL) && "loadRotationMap: no work RAM for the map");
	__game2d_map_cells(asset, cells);
	_cells = cells;
	_plane = (rotation_plane_t){
		.screen = ROTATION_SCREEN_RBG0,
		.colours = (asset->bpp == BPP_16) ? PLANE_BANKS_COLOURS_16 : PLANE_BANKS_COLOURS_256,
		.tiles = asset->tiles,
		.tile_count = asset->tileCount,
		.big = (asset->tileSide == PLANE_TILE_DOTS_BIG),
		.image = {
			[ROTATION_PARAM_A] = {
				.map = cells,
				.map_width = asset->mapWidth,
				.map_height = asset->mapHeight,
				.over = ROTATION_OVER_REPEAT
			}
		},
		.palettes = asset->palettes,
		.palette_count = asset->paletteCount,
		.priority = PRIORITY_MAP_FIRST,
		.mode = ROTATION_MODE_A
	};
	_loaded = true;
	_want.on = false;
	_shown.on = false;
	__game2d.rotation_write = _write;
	__game2d.rotation_keep = _keep;
	// The tile maps leave VRAM-A, and take the numbers over RBG0's (tile_map.c), before RBG0 takes it.
	__game2d_rotation_reserve(true);
	_layer_set();

	return (RotationMap){
		.width = asset->mapWidth * asset->tileSide,
		.height = asset->mapHeight * asset->tileSide,
		.unloads = _unloads
	};
}

void
unloadRotationMap(void)
{
	GAME2D_READY("unloadRotationMap");
	if (!_loaded) {
		return;
	}
	// RBG0 off the screen before its map goes (BGON R0ON, p. 49).
	_r0_display(false);
	__game2d.rotation_write = NULL;
	__game2d.rotation_keep = NULL;
	__game2d_display_hold();
	free(_cells);
	_cells = NULL;
	_loaded = false;
	_unloads++;
	__game2d_rotation_reserve(false);
}

void
drawRotationMap(RotationMap map, int x, int y, int angle, int scale)
{
	GAME2D_READY("drawRotationMap");
	_check(map);
	assert((scale >= SCALE_MIN) && "drawRotationMap: a scale under 3 (kx past 128 plane dots a screen dot)");

	const fix16_t k = fix16_div(fix16_int32_from(GAME_SCALE_ONE), fix16_int32_from(scale));
	// The picture turns the other way from the screen (rotation_plane.h), and the screen's y is down: angle_z
	// -angle turns the picture clockwise on the screen by angle, as drawSpriteRotated does.
	_want.on = true;
	_want.floor = false;
	_want.view = (rotation_view_t){
		.angle_z = (angle_t)(-angle),
		.scale_x = k,
		.scale_y = k,
		.centre_x = VIEW_X,
		.centre_y = VIEW_Y,
		.view_x = VIEW_X,
		.view_y = VIEW_Y,
		// The plane point under the screen's centre is C + M (rotation_plane.h).
		.shift_x = fix16_int32_from(_inside(x - __game2d.camera.x, map.width) - VIEW_X),
		.shift_y = fix16_int32_from(_inside(y - __game2d.camera.y, map.height) - VIEW_Y)
	};
}

void
drawRotationFloor(RotationMap map, int x, int y, int heading, int height, int horizon)
{
	GAME2D_READY("drawRotationFloor");
	_check(map);
	assert((height >= 1) && (height <= FLOOR_HEIGHT_MAX) && "drawRotationFloor: a height past 1..127");
	assert((horizon >= 0) && (horizon < GAME_HEIGHT - 1) && "drawRotationFloor: a horizon past the screen's lines");

	_want.on = true;
	_want.floor = true;
	_want.ground = (rotation_floor_t){
		.yaw = (angle_t)heading,
		.height = fix16_int32_from(height),
		.horizon = (int16_t)horizon,
		.focal = GAME_FLOOR_FOCAL,
		.centre_x = VIEW_X,
		.x = fix16_int32_from(_inside(x, map.width)),
		.y = fix16_int32_from(_inside(y, map.height))
	};
}
