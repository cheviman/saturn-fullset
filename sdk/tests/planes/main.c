/**
 *    Name:         main.c
 *    Description:  The scroll planes test's program (#122): draws scene PLANES_SCENE of scenes.h through the
 *                  2D layer's scroll planes (scroll_plane.h), scrolling each plane along its path and then holding
 *                  still. planes.py works out each scene's registers, VRAM, colour RAM and frame from scenes.h
 *                  alone and checks the ones this program leaves. PLANES_CONTROL_PALETTE draws scene
 *                  SCENE_CONTROL_SCENE with one map entry's palette changed; PLANES_CONTROL_ASSERT draws
 *                  scene 0 with NBG2's colours set to 2048, which the layer must refuse. #125's: PLANES_CONTROL_LINE
 *                  draws scene SCENE_CONTROL_LINE_SCENE with one line scroll entry one dot further;
 *                  PLANES_CONTROL_ZOOM_PAST scene 9 with NBG0's increment past its ZMCTL designation;
 *                  PLANES_CONTROL_SCREEN_OFF scene 9 with NBG2 on beside NBG0 reduced at 256 colours (Table 5.2).
 *                  #309: each scene sets its colour RAM mode, and in mode 2 its palettes are 32-bit colours;
 *                  PLANES_CONTROL_CRAM2_2048 draws scene SCENE_CONTROL_CRAM2_SCENE (mode 2) with NBG0 at 2048
 *                  colours, which the layer must refuse. #1143's scenes, on 640 and 704 dots, write their tiles (some)
 *                  and change boxes of NBG0's map after the path with plane_map_update; PLANES_CONTROL_UPDATE draws
 *                  scene SCENE_CONTROL_WIDE_SCENE with the write of box SCENE_CONTROL_WIDE_BOX skipped.
 *    Version:      0.2.0
 *    Created:      23-11-2026
 *    Modified:     28-12-2026 (0.2.0: #1143); 29-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <scroll_plane.h>
#include "scenes.h"

#define PLANES_CONTROL_NONE 0
#define PLANES_CONTROL_PALETTE 1
#define PLANES_CONTROL_ASSERT 2
#define PLANES_CONTROL_LINE 3
#define PLANES_CONTROL_ZOOM_PAST 4
#define PLANES_CONTROL_SCREEN_OFF 5
#define PLANES_CONTROL_CRAM2_2048 6
#define PLANES_CONTROL_UPDATE 7
// The scene the #125 assert controls draw.
#define PLANES_CONTROL_REDUCTION_SCENE 9
#ifndef PLANES_CONTROL
#define PLANES_CONTROL PLANES_CONTROL_NONE
#endif

#if PLANES_CONTROL == PLANES_CONTROL_PALETTE
#define PLANES_DRAWN SCENE_CONTROL_SCENE
#elif PLANES_CONTROL == PLANES_CONTROL_ASSERT
#define PLANES_DRAWN 0
#elif PLANES_CONTROL == PLANES_CONTROL_LINE
#define PLANES_DRAWN SCENE_CONTROL_LINE_SCENE
#elif (PLANES_CONTROL == PLANES_CONTROL_ZOOM_PAST) || (PLANES_CONTROL == PLANES_CONTROL_SCREEN_OFF)
#define PLANES_DRAWN PLANES_CONTROL_REDUCTION_SCENE
#elif PLANES_CONTROL == PLANES_CONTROL_CRAM2_2048
#define PLANES_DRAWN SCENE_CONTROL_CRAM2_SCENE
#elif PLANES_CONTROL == PLANES_CONTROL_UPDATE
#define PLANES_DRAWN SCENE_CONTROL_WIDE_SCENE
#else
#ifndef PLANES_SCENE
#error "PLANES_SCENE: the scene of scenes.h this disc draws"
#endif
#define PLANES_DRAWN PLANES_SCENE
#endif

// The VDP2 VRAM is four banks of 128 KB (A0, A1, B0, B1); VDP2_VRAM_ADDR takes the bank and the offset in it
// (ST-058-R2 Figure 3.1, p. 27).
#define VDP2_BANK_SIZE 0x20000
#define SCENE_VDP2_ADDR(offset) VDP2_VRAM_ADDR((offset) / VDP2_BANK_SIZE, (offset) % VDP2_BANK_SIZE)

// The scene's tables and defines, reached by token pasting: two levels so PLANES_DRAWN expands first.
#define _S(n, k, field) __CONCAT(__CONCAT(__CONCAT(SCENE_S, n), __CONCAT(_NBG, k)), __CONCAT(_, field))
#define _T(n, k, name)  __CONCAT(__CONCAT(__CONCAT(scene_s, n), __CONCAT(_nbg, k)), __CONCAT(_, name))
#define S(k, field) _S(PLANES_DRAWN, k, field)
#define T(k, name)  _T(PLANES_DRAWN, k, name)
// A scene's own define, with no screen in its name.
#define _SCENE(n, field) __CONCAT(__CONCAT(SCENE_S, n), __CONCAT(_, field))
#define SCENE(field) _SCENE(PLANES_DRAWN, field)

// The scene's cell maps, built in main from the scene's cell tables before plane_layer_set.
#if S(0, KIND) == 1
static plane_cell_t _map_0[S(0, MAP_WIDTH) * S(0, MAP_HEIGHT)];
#endif
#if S(1, KIND) == 1
static plane_cell_t _map_1[S(1, MAP_WIDTH) * S(1, MAP_HEIGHT)];
#endif
#if S(2, KIND) == 1
static plane_cell_t _map_2[S(2, MAP_WIDTH) * S(2, MAP_HEIGHT)];
#endif
#if S(3, KIND) == 1
static plane_cell_t _map_3[S(3, MAP_WIDTH) * S(3, MAP_HEIGHT)];
#endif

static plane_t _planes[4];

// #1143: the scene's boxes of NBG0's map, changed after the path (planes_rules.map_entry has the same change) and
// written with plane_map_update; the control skips one box's write, not its change.
#if S(0, KIND) == 1
#if S(0, UPDATE_COUNT) > 0
static void
_boxes_change(plane_layer_t *layer)
{
	for (uint32_t i = 0; i < S(0, UPDATE_COUNT); i++) {
		const uint16_t * const box = &T(0, updates)[i * 4];

		for (uint32_t y = box[1]; y < (uint32_t)(box[1] + box[3]); y++) {
			for (uint32_t x = box[0]; x < (uint32_t)(box[0] + box[2]); x++) {
				plane_cell_t * const cell = &_map_0[y * S(0, MAP_WIDTH) + x];

				*cell = PLANE_CELL(PLANE_CELL_TILE(*cell), (PLANE_CELL_PALETTE(*cell) + 1) % S(0, PALETTE_COUNT),
				    PLANE_CELL_FLAGS(*cell) ^ PLANE_FLIP_H);
			}
		}
#if PLANES_CONTROL == PLANES_CONTROL_UPDATE
		if (i == SCENE_CONTROL_WIDE_BOX) {
			continue;
		}
#endif
		plane_map_update(layer, VDP2_SCRN_NBG0, box[0], box[1], box[2], box[3]);
	}
}
#endif
#endif

// #125: NBG0's or NBG1's fixed increments, on a plane of the scene (the zoom control's past ZMCTL's designation).
static __unused void
_effects(plane_layer_t *layer, vdp2_scrn_t screen, fix16_t x, fix16_t y)
{
#if PLANES_CONTROL == PLANES_CONTROL_ZOOM_PAST
	if (screen == VDP2_SCRN_NBG0) {
		x = FIX16(2.5);
	}
#endif
	plane_zoom_set(layer, screen, x, y);
}

// #125: a line scroll table's horizontal values, copied so the line control can move one entry a dot.
static __unused const fix16_t *
_line_x(fix16_t *to, const int32_t *from, uint32_t count, uint32_t nbg)
{
	for (uint32_t i = 0; i < count; i++) {
		to[i] = from[i];
	}
#if PLANES_CONTROL == PLANES_CONTROL_LINE
	if (nbg == SCENE_CONTROL_LINE_NBG) {
		to[SCENE_CONTROL_LINE_ROW] += FIX16(1.0);
	}
#else
	(void)nbg;
#endif
	return to;
}
static uint8_t _plane_count;

// The scroll path: each plane's screens and fix16 raw path and scroll points, built from the scene's defines.
static struct {
	vdp2_scrn_t screen;
	int32_t path_x;
	int32_t path_y;
	int32_t scroll_x;
	int32_t scroll_y;
} _path[4];
static uint8_t _path_count;

// #125: the scene's interlace (0 none, 1 single-density, 2 double-density), Janus's names in the same order.
static const vdp2_tvmd_interlace_t _INTERLACE[] = {
	VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_INTERLACE_SINGLE, VDP2_TVMD_INTERLACE_DOUBLE
};
// #1143: the scene's TVMD HRESO (p. 16): 320 dots, 352, 640, 704.
static const vdp2_tvmd_horz_t _HORZ[] = {
	VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_HORZ_HIRESO_A, VDP2_TVMD_HORZ_HIRESO_B
};

void
user_init(void)
{
	vdp2_tvmd_display_res_set(_INTERLACE[SCENE(INTERLACE)], _HORZ[SCENE(HRESO)], VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(SCENE_VDP2_ADDR(SCENE_BACK_VRAM),
	    RGB1555(1, SCENE_BACK_R, SCENE_BACK_G, SCENE_BACK_B));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp2_cram_mode_set(SCENE(CRAM_MODE));

	// The maps: entry (x, y) is the scene's cell table at (x * STEP_X + y * STEP_Y) mod the table's length.
#if S(0, KIND) == 1
	{
		const uint32_t len = sizeof(T(0, cells)) / sizeof(T(0, cells)[0]);
		for (uint32_t y = 0; y < S(0, MAP_HEIGHT); y++) {
			for (uint32_t x = 0; x < S(0, MAP_WIDTH); x++) {
				_map_0[y * S(0, MAP_WIDTH) + x] =
				    T(0, cells)[(x * S(0, MAP_STEP_X) + y * S(0, MAP_STEP_Y)) % len];
			}
		}
	}
#endif
#if S(1, KIND) == 1
	{
		const uint32_t len = sizeof(T(1, cells)) / sizeof(T(1, cells)[0]);
		for (uint32_t y = 0; y < S(1, MAP_HEIGHT); y++) {
			for (uint32_t x = 0; x < S(1, MAP_WIDTH); x++) {
				_map_1[y * S(1, MAP_WIDTH) + x] =
				    T(1, cells)[(x * S(1, MAP_STEP_X) + y * S(1, MAP_STEP_Y)) % len];
			}
		}
	}
#endif
#if S(2, KIND) == 1
	{
		const uint32_t len = sizeof(T(2, cells)) / sizeof(T(2, cells)[0]);
		for (uint32_t y = 0; y < S(2, MAP_HEIGHT); y++) {
			for (uint32_t x = 0; x < S(2, MAP_WIDTH); x++) {
				_map_2[y * S(2, MAP_WIDTH) + x] =
				    T(2, cells)[(x * S(2, MAP_STEP_X) + y * S(2, MAP_STEP_Y)) % len];
			}
		}
	}
#endif
#if S(3, KIND) == 1
	{
		const uint32_t len = sizeof(T(3, cells)) / sizeof(T(3, cells)[0]);
		for (uint32_t y = 0; y < S(3, MAP_HEIGHT); y++) {
			for (uint32_t x = 0; x < S(3, MAP_WIDTH); x++) {
				_map_3[y * S(3, MAP_WIDTH) + x] =
				    T(3, cells)[(x * S(3, MAP_STEP_X) + y * S(3, MAP_STEP_Y)) % len];
			}
		}
	}
#endif

	// #1143: a tile a place of the map.
#if S(0, KIND) == 1
#if S(0, TILE_BY_PLACE)
	for (uint32_t i = 0; i < (S(0, MAP_WIDTH) * S(0, MAP_HEIGHT)); i++) {
		_map_0[i] = PLANE_CELL(i, PLANE_CELL_PALETTE(_map_0[i]), PLANE_CELL_FLAGS(_map_0[i]));
	}
#endif
#endif

	// The palette control: one map entry's palette, changed after the maps are built.
#if PLANES_CONTROL == PLANES_CONTROL_PALETTE
#if SCENE_CONTROL_NBG != 0
#error "PLANES_CONTROL_PALETTE: SCENE_CONTROL_NBG must be 0"
#endif
	{
		const uint32_t entry = SCENE_CONTROL_Y * S(0, MAP_WIDTH) + SCENE_CONTROL_X;
		const plane_cell_t cell = _map_0[entry];
		_map_0[entry] = PLANE_CELL(PLANE_CELL_TILE(cell), SCENE_CONTROL_PALETTE,
		    PLANE_CELL_FLAGS(cell));
	}
#endif

	// The planes, one per screen of the scene with KIND != 0.
#if S(0, KIND) != 0
	_planes[_plane_count].screen = VDP2_SCRN_NBG0;
	_planes[_plane_count].colours = (plane_banks_colours_t)S(0, COLOURS);
	_planes[_plane_count].bitmap = (S(0, KIND) == 2);
#if S(0, KIND) == 1
	// #1143: a tile set left to the program is written after plane_layer_set.
	_planes[_plane_count].tiles = (S(0, TILE_REPEAT) != 0) ? NULL : T(0, tiles);
	_planes[_plane_count].tile_count = S(0, TILE_COUNT);
	_planes[_plane_count].big = S(0, BIG);
	_planes[_plane_count].map = _map_0;
	_planes[_plane_count].map_width = S(0, MAP_WIDTH);
	_planes[_plane_count].map_height = S(0, MAP_HEIGHT);
#endif
#if S(0, KIND) == 2
	_planes[_plane_count].picture = T(0, picture);
	_planes[_plane_count].picture_width = S(0, PICTURE_WIDTH);
	_planes[_plane_count].picture_height = S(0, PICTURE_HEIGHT);
#endif
#if (S(0, PALETTE_COUNT) > 0) && (SCENE(CRAM_MODE) == 2)
	_planes[_plane_count].palettes32 = T(0, palettes);
#elif S(0, PALETTE_COUNT) > 0
	_planes[_plane_count].palettes = T(0, palettes);
#else
	_planes[_plane_count].palettes = NULL;
#endif
	_planes[_plane_count].palette_count = S(0, PALETTE_COUNT);
	_planes[_plane_count].priority = S(0, PRIORITY);
	_planes[_plane_count].opaque = S(0, OPAQUE);
	_planes[_plane_count].pn_bank = (S(0, PN_BANK) == 255) ? PLANE_BANKS_ANY : S(0, PN_BANK);
	_planes[_plane_count].cg_bank = (S(0, CG_BANK) == 255) ? PLANE_BANKS_ANY : S(0, CG_BANK);
	_planes[_plane_count].reduction = S(0, REDUCTION);
	_planes[_plane_count].line_scroll = S(0, LINES);
	_planes[_plane_count].column_scroll = S(0, COLUMNS);
	_path[_path_count].screen = VDP2_SCRN_NBG0;
	_path[_path_count].path_x = S(0, PATH_X);
	_path[_path_count].path_y = S(0, PATH_Y);
	_path[_path_count].scroll_x = S(0, SCROLL_X);
	_path[_path_count].scroll_y = S(0, SCROLL_Y);
	_plane_count++;
	_path_count++;
#endif
#if S(1, KIND) != 0
	_planes[_plane_count].screen = VDP2_SCRN_NBG1;
	_planes[_plane_count].colours = (plane_banks_colours_t)S(1, COLOURS);
	_planes[_plane_count].bitmap = (S(1, KIND) == 2);
#if S(1, KIND) == 1
	_planes[_plane_count].tiles = T(1, tiles);
	_planes[_plane_count].tile_count = S(1, TILE_COUNT);
	_planes[_plane_count].big = S(1, BIG);
	_planes[_plane_count].map = _map_1;
	_planes[_plane_count].map_width = S(1, MAP_WIDTH);
	_planes[_plane_count].map_height = S(1, MAP_HEIGHT);
#endif
#if S(1, KIND) == 2
	_planes[_plane_count].picture = T(1, picture);
	_planes[_plane_count].picture_width = S(1, PICTURE_WIDTH);
	_planes[_plane_count].picture_height = S(1, PICTURE_HEIGHT);
#endif
#if (S(1, PALETTE_COUNT) > 0) && (SCENE(CRAM_MODE) == 2)
	_planes[_plane_count].palettes32 = T(1, palettes);
#elif S(1, PALETTE_COUNT) > 0
	_planes[_plane_count].palettes = T(1, palettes);
#else
	_planes[_plane_count].palettes = NULL;
#endif
	_planes[_plane_count].palette_count = S(1, PALETTE_COUNT);
	_planes[_plane_count].priority = S(1, PRIORITY);
	_planes[_plane_count].opaque = S(1, OPAQUE);
	_planes[_plane_count].pn_bank = (S(1, PN_BANK) == 255) ? PLANE_BANKS_ANY : S(1, PN_BANK);
	_planes[_plane_count].cg_bank = (S(1, CG_BANK) == 255) ? PLANE_BANKS_ANY : S(1, CG_BANK);
	_planes[_plane_count].reduction = S(1, REDUCTION);
	_planes[_plane_count].line_scroll = S(1, LINES);
	_planes[_plane_count].column_scroll = S(1, COLUMNS);
	_path[_path_count].screen = VDP2_SCRN_NBG1;
	_path[_path_count].path_x = S(1, PATH_X);
	_path[_path_count].path_y = S(1, PATH_Y);
	_path[_path_count].scroll_x = S(1, SCROLL_X);
	_path[_path_count].scroll_y = S(1, SCROLL_Y);
	_plane_count++;
	_path_count++;
#endif
#if S(2, KIND) != 0
	_planes[_plane_count].screen = VDP2_SCRN_NBG2;
	_planes[_plane_count].colours = (plane_banks_colours_t)S(2, COLOURS);
	_planes[_plane_count].bitmap = (S(2, KIND) == 2);
#if S(2, KIND) == 1
	_planes[_plane_count].tiles = T(2, tiles);
	_planes[_plane_count].tile_count = S(2, TILE_COUNT);
	_planes[_plane_count].big = S(2, BIG);
	_planes[_plane_count].map = _map_2;
	_planes[_plane_count].map_width = S(2, MAP_WIDTH);
	_planes[_plane_count].map_height = S(2, MAP_HEIGHT);
#endif
#if S(2, KIND) == 2
	_planes[_plane_count].picture = T(2, picture);
	_planes[_plane_count].picture_width = S(2, PICTURE_WIDTH);
	_planes[_plane_count].picture_height = S(2, PICTURE_HEIGHT);
#endif
#if (S(2, PALETTE_COUNT) > 0) && (SCENE(CRAM_MODE) == 2)
	_planes[_plane_count].palettes32 = T(2, palettes);
#elif S(2, PALETTE_COUNT) > 0
	_planes[_plane_count].palettes = T(2, palettes);
#else
	_planes[_plane_count].palettes = NULL;
#endif
	_planes[_plane_count].palette_count = S(2, PALETTE_COUNT);
	_planes[_plane_count].priority = S(2, PRIORITY);
	_planes[_plane_count].opaque = S(2, OPAQUE);
	_planes[_plane_count].pn_bank = (S(2, PN_BANK) == 255) ? PLANE_BANKS_ANY : S(2, PN_BANK);
	_planes[_plane_count].cg_bank = (S(2, CG_BANK) == 255) ? PLANE_BANKS_ANY : S(2, CG_BANK);
	_path[_path_count].screen = VDP2_SCRN_NBG2;
	_path[_path_count].path_x = S(2, PATH_X);
	_path[_path_count].path_y = S(2, PATH_Y);
	_path[_path_count].scroll_x = S(2, SCROLL_X);
	_path[_path_count].scroll_y = S(2, SCROLL_Y);
	_plane_count++;
	_path_count++;
#endif
#if S(3, KIND) != 0
	_planes[_plane_count].screen = VDP2_SCRN_NBG3;
	_planes[_plane_count].colours = (plane_banks_colours_t)S(3, COLOURS);
	_planes[_plane_count].bitmap = (S(3, KIND) == 2);
#if S(3, KIND) == 1
	_planes[_plane_count].tiles = T(3, tiles);
	_planes[_plane_count].tile_count = S(3, TILE_COUNT);
	_planes[_plane_count].big = S(3, BIG);
	_planes[_plane_count].map = _map_3;
	_planes[_plane_count].map_width = S(3, MAP_WIDTH);
	_planes[_plane_count].map_height = S(3, MAP_HEIGHT);
#endif
#if S(3, KIND) == 2
	_planes[_plane_count].picture = T(3, picture);
	_planes[_plane_count].picture_width = S(3, PICTURE_WIDTH);
	_planes[_plane_count].picture_height = S(3, PICTURE_HEIGHT);
#endif
#if (S(3, PALETTE_COUNT) > 0) && (SCENE(CRAM_MODE) == 2)
	_planes[_plane_count].palettes32 = T(3, palettes);
#elif S(3, PALETTE_COUNT) > 0
	_planes[_plane_count].palettes = T(3, palettes);
#else
	_planes[_plane_count].palettes = NULL;
#endif
	_planes[_plane_count].palette_count = S(3, PALETTE_COUNT);
	_planes[_plane_count].priority = S(3, PRIORITY);
	_planes[_plane_count].opaque = S(3, OPAQUE);
	_planes[_plane_count].pn_bank = (S(3, PN_BANK) == 255) ? PLANE_BANKS_ANY : S(3, PN_BANK);
	_planes[_plane_count].cg_bank = (S(3, CG_BANK) == 255) ? PLANE_BANKS_ANY : S(3, CG_BANK);
	_path[_path_count].screen = VDP2_SCRN_NBG3;
	_path[_path_count].path_x = S(3, PATH_X);
	_path[_path_count].path_y = S(3, PATH_Y);
	_path[_path_count].scroll_x = S(3, SCROLL_X);
	_path[_path_count].scroll_y = S(3, SCROLL_Y);
	_plane_count++;
	_path_count++;
#endif

	// The assert control: NBG2's colours set to 2048, which the layer must refuse.
#if PLANES_CONTROL == PLANES_CONTROL_ASSERT
	for (uint8_t i = 0; i < _plane_count; i++) {
		if (_planes[i].screen == VDP2_SCRN_NBG2) {
			_planes[i].colours = PLANE_BANKS_COLOURS_2048;
		}
	}
#endif

	// #309's control: NBG0 at 2048 colours in colour RAM mode 2, which the layer must refuse (3.4, Table 4.1's note).
#if PLANES_CONTROL == PLANES_CONTROL_CRAM2_2048
	for (uint8_t i = 0; i < _plane_count; i++) {
		if (_planes[i].screen == VDP2_SCRN_NBG0) {
			_planes[i].colours = PLANE_BANKS_COLOURS_2048;
		}
	}
#endif

	plane_layer_t layer;
	const plane_layer_config_t config = {
		.cram_first = 0,
		.cram_count = 2048,
		.reserved = { 0, 0, 0, SCENE(RESERVED_B1) },
		.cpu_banks = SCENE(CPU_BANKS),
		.lines_bank = 3
	};
#if PLANES_CONTROL == PLANES_CONTROL_SCREEN_OFF
	// NBG2 on beside NBG0 reduced up to 1/2 at 256 colours: Table 5.2 takes it off, and the layer must refuse it.
	_planes[_plane_count] = _planes[_plane_count - 1];
	_planes[_plane_count].screen = VDP2_SCRN_NBG2;
	_planes[_plane_count].priority = 2;
	_plane_count++;
#endif
	plane_layer_set(&layer, _planes, _plane_count, &config);
#if S(0, KIND) == 1
#if S(0, TILE_REPEAT) != 0
	{
		// The table's tiles repeated over the tile set, as a program that makes its tiles writes them (#1143).
		const uint32_t words = sizeof(T(0, tiles)) / sizeof(T(0, tiles)[0]) / S(0, TILE_REPEAT);
		volatile uint32_t * const cg = (volatile uint32_t *)(uintptr_t)plane_vram_get(&layer, VDP2_SCRN_NBG0);

		for (uint32_t t = 0; t < S(0, TILE_COUNT); t++) {
			for (uint32_t w = 0; w < words; w++) {
				cg[t * words + w] = T(0, tiles)[(t % S(0, TILE_REPEAT)) * words + w];
			}
		}
	}
#endif
#endif

	// #125: the increments, the line scroll tables, the vertical cell scroll and the mosaic.
#if S(0, KIND) != 0
	_effects(&layer, VDP2_SCRN_NBG0, S(0, ZOOM_X), S(0, ZOOM_Y));
#endif
#if S(1, KIND) != 0
	_effects(&layer, VDP2_SCRN_NBG1, S(1, ZOOM_X), S(1, ZOOM_Y));
#endif
#if S(0, KIND) == 1 && S(0, LINES)
	{
		static fix16_t x[S(0, LINES_COUNT)];

		const plane_lines_t lines = {
			.interval = S(0, LINES_INTERVAL),
#if S(0, LINES_X)
			.x = _line_x(x, T(0, lines_x), S(0, LINES_COUNT), 0),
#endif
#if S(0, LINES_Y)
			.y = (const fix16_t *)T(0, lines_y),
#endif
#if S(0, LINES_ZOOM)
			.zoom = (const fix16_t *)T(0, lines_zoom),
#endif
		};
		(void)x;
		plane_lines_set(&layer, VDP2_SCRN_NBG0, &lines);
	}
#endif
#if S(1, KIND) == 1 && S(1, LINES)
	{
		static fix16_t x[S(1, LINES_COUNT)];

		const plane_lines_t lines = {
			.interval = S(1, LINES_INTERVAL),
#if S(1, LINES_X)
			.x = _line_x(x, T(1, lines_x), S(1, LINES_COUNT), 1),
#endif
#if S(1, LINES_Y)
			.y = (const fix16_t *)T(1, lines_y),
#endif
#if S(1, LINES_ZOOM)
			.zoom = (const fix16_t *)T(1, lines_zoom),
#endif
		};
		(void)x;
		plane_lines_set(&layer, VDP2_SCRN_NBG1, &lines);
	}
#endif
#if S(0, KIND) == 1 && S(0, COLUMNS)
	plane_columns_set(&layer, VDP2_SCRN_NBG0, (const fix16_t *)T(0, columns));
#endif
#if S(1, KIND) == 1 && S(1, COLUMNS)
	plane_columns_set(&layer, VDP2_SCRN_NBG1, (const fix16_t *)T(1, columns));
#endif
#if SCENE(MOSAIC_MASK) != 0
	plane_mosaic_set(&layer, SCENE(MOSAIC_MASK), SCENE(MOSAIC_H), SCENE(MOSAIC_V));
#endif

	// The path: leg 0 from (0, 0) to PATH, leg 1 from PATH to SCROLL, SCENE_PATH_STEPS frames a leg.
	for (int32_t f = 1; f <= SCENE_PATH_STEPS; f++) {
		vdp2_sync();
		vdp2_sync_wait();
		for (uint8_t i = 0; i < _path_count; i++) {
			const int64_t x = (int64_t)_path[i].path_x * f / SCENE_PATH_STEPS;
			const int64_t y = (int64_t)_path[i].path_y * f / SCENE_PATH_STEPS;
			plane_scroll_set(&layer, _path[i].screen, (fix16_t)(x & ~0xFFFFLL),
			    (fix16_t)(y & ~0xFFFFLL));
		}
	}
	for (int32_t f = 1; f <= SCENE_PATH_STEPS; f++) {
		vdp2_sync();
		vdp2_sync_wait();
		for (uint8_t i = 0; i < _path_count; i++) {
			const int64_t x = (f == SCENE_PATH_STEPS) ? _path[i].scroll_x :
			    _path[i].path_x + (int64_t)(_path[i].scroll_x - _path[i].path_x) * f /
			    SCENE_PATH_STEPS;
			const int64_t y = (f == SCENE_PATH_STEPS) ? _path[i].scroll_y :
			    _path[i].path_y + (int64_t)(_path[i].scroll_y - _path[i].path_y) * f /
			    SCENE_PATH_STEPS;
			// Whole dots on the way (NBG2 and NBG3 take no fraction), SCROLL exactly at the end.
			const int64_t whole = (f == SCENE_PATH_STEPS) ? ~0LL : ~0xFFFFLL;

			plane_scroll_set(&layer, _path[i].screen, (fix16_t)(x & whole), (fix16_t)(y & whole));
		}
	}

#if S(0, KIND) == 1
#if S(0, UPDATE_COUNT) > 0
	vdp2_sync();
	vdp2_sync_wait();
	_boxes_change(&layer);
#endif
#endif

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
