/**
 *    Name:         main.c
 *    Description:  The display modes test's program (#128): sets scene MODES_SCENE's display mode and draws its two
 *                  planes through the scroll planes and its sprites, polygon and line through the draw list, with the
 *                  sprite type sprite_format.h picks for the frame buffer, and holds it. modes.py works out each
 *                  frame from scenes.h alone. The controls: MODES_CONTROL_RGB draws the RGB sprite in a 640-dot mode
 *                  (an 8-bit frame buffer), MODES_CONTROL_EXCLUSIVE draws the list on the exclusive monitor,
 *                  MODES_CONTROL_PAL256 sets 256 lines on an NTSC console: the layer must refuse each.
 *    Version:      0.1.1
 *    Created:      26-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <draw_list.h>
#include <scroll_plane.h>
#include <sprite_format.h>
#include <sprite_vram.h>
#include "scenes.h"

#define MODES_CONTROL_NONE 0
#define MODES_CONTROL_RGB 1
#define MODES_CONTROL_EXCLUSIVE 2
#define MODES_CONTROL_PAL256 3
#ifndef MODES_CONTROL
#define MODES_CONTROL MODES_CONTROL_NONE
#endif

#if MODES_CONTROL == MODES_CONTROL_RGB
#define MODES_DRAWN SCENE_CONTROL_RGB
#elif MODES_CONTROL == MODES_CONTROL_EXCLUSIVE
#define MODES_DRAWN SCENE_CONTROL_EXCLUSIVE
#elif MODES_CONTROL == MODES_CONTROL_PAL256
// The first 256-line scene (a PAL one), run on an NTSC console.
#define MODES_DRAWN SCENE_CONTROL_PAL256
#else
#ifndef MODES_SCENE
#error "MODES_SCENE: the scene of scenes.h this disc draws"
#endif
#define MODES_DRAWN MODES_SCENE
#endif

#define VDP2_BANK_SIZE 0x20000
#define SCENE_VDP2_ADDR(offset) VDP2_VRAM_ADDR((offset) / VDP2_BANK_SIZE, (offset) % VDP2_BANK_SIZE)
// A 16 x 16 character of 16 colours (4 bits a dot) and one of RGB words (VDP1 manual, colour modes 0 and 5).
#define CHAR_BYTES (SCENE_CHAR_W * SCENE_CHAR_H / 2)
#define RGB_CHAR_BYTES (SCENE_CHAR_W * SCENE_CHAR_H * 2)
#define CHAR_BLOCK 32
#define MAP_SIDE 8
// scenes.h's item kinds.
#define ITEM_SPRITE 0
#define ITEM_POLYGON 1
#define ITEM_LINE 2
#define ITEM_RGB_SPRITE 3

#define _F(n, field) __CONCAT(__CONCAT(SCENE_S, n), __CONCAT(_, field))
#define F(field) _F(MODES_DRAWN, field)
#define _T(n, name) __CONCAT(__CONCAT(scene_s, n), __CONCAT(_, name))
#define T(name) _T(MODES_DRAWN, name)

// TVMD's LSMD as Janus names it: 0 none, 2 single-density, 3 double-density.
static const vdp2_tvmd_interlace_t _INTERLACE[4] = {
	VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_INTERLACE_SINGLE, VDP2_TVMD_INTERLACE_DOUBLE
};

static plane_cell_t _maps[2][MAP_SIDE * MAP_SIDE];

void
user_init(void)
{
	vdp2_tvmd_display_res_set(_INTERLACE[F(LSMD)], (vdp2_tvmd_horz_t)F(HRESO),
#if MODES_CONTROL == MODES_CONTROL_PAL256
	    VDP2_TVMD_VERT_256);
#else
	    (vdp2_tvmd_vert_t)F(VRESO));
#endif
	vdp2_scrn_back_color_set(SCENE_VDP2_ADDR(SCENE_BACK_VRAM), RGB1555(1, SCENE_BACK_R, SCENE_BACK_G, SCENE_BACK_B));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp2_cram_mode_set((vdp2_cram_mode_t)F(CRAM_MODE));

	// The planes: map entry (x, y) is the cell table's (x + y * STEP_Y) mod its length.
	const uint32_t steps[2] = { F(NBG0_MAP_STEP_Y), F(NBG1_MAP_STEP_Y) };
	const uint32_t len = sizeof(scene_cells) / 4;
	plane_t planes[2];

	for (uint32_t k = 0; k < 2; k++) {
		for (uint32_t y = 0; y < MAP_SIDE; y++) {
			for (uint32_t x = 0; x < MAP_SIDE; x++) {
				_maps[k][y * MAP_SIDE + x] = scene_cells[(x + y * steps[k]) % len];
			}
		}
	}
	planes[0] = (plane_t){ .screen = VDP2_SCRN_NBG0, .colours = PLANE_BANKS_COLOURS_16, .tiles = scene_tiles,
	    .tile_count = F(NBG0_TILE_COUNT), .map = _maps[0], .map_width = MAP_SIDE, .map_height = MAP_SIDE,
	    .palettes = scene_nbg0_palette, .palette_count = 1, .priority = F(NBG0_PRIORITY), .pn_bank = PLANE_BANKS_ANY,
	    .cg_bank = PLANE_BANKS_ANY };
	planes[1] = (plane_t){ .screen = VDP2_SCRN_NBG1, .colours = PLANE_BANKS_COLOURS_16, .tiles = scene_tiles,
	    .tile_count = F(NBG1_TILE_COUNT), .map = _maps[1], .map_width = MAP_SIDE, .map_height = MAP_SIDE,
	    .palettes = scene_nbg1_palette, .palette_count = 1, .priority = F(NBG1_PRIORITY), .pn_bank = PLANE_BANKS_ANY,
	    .cg_bank = PLANE_BANKS_ANY };
	plane_layer_t layer;

	plane_layer_set(&layer, planes, 2, &PLANE_LAYER_CONFIG_DEFAULT);
	vdp2_sync();
	vdp2_sync_wait();

#if F(SPRITES) || (MODES_CONTROL == MODES_CONTROL_EXCLUSIVE)
	// The VDP1: the frame buffer the display's width takes (VDP1 Table 4.2), then the sprite type.
	vdp1_env_t env;
	uint16_t width, height;

	vdp2_tvmd_display_res_get(&width, &height);
	vdp1_env_default_init(&env);
	env.bpp = F(BYTE) ? VDP1_ENV_BPP_8 : VDP1_ENV_BPP_16;
	env.color_mode = F(BYTE) ? VDP1_ENV_COLOR_MODE_PALETTE : VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	env.erase_points[0] = (int16_vec2_t){ .x = 0, .y = 0 };
	env.erase_points[1] = (int16_vec2_t){ .x = (int16_t)(width - 1), .y = (int16_t)(height - 1) };
	vdp1_env_set(&env);

	const uint8_t numbers[2] = { SCENE_NUMBER0, SCENE_NUMBER1 };
	const sprite_format_request_t request = {
		.priorities = 2, .colours = 16, .ratios = 1, .byte_dots = (F(BYTE) != 0), .rgb = (F(BYTE) == 0)
	};
	sprite_format_t format;

	sprite_format_set(&format, &request, numbers, scene_sprite_palette, 256, SCENE_SPRITE_CRAM);

	sprite_vram_init(CHAR_BLOCK);
	draw_list_init();
	void * const sprite_char = sprite_vram_alloc(SPRITE_VRAM_CHAR, CHAR_BYTES, NULL);
	void * const rgb_char = sprite_vram_alloc(SPRITE_VRAM_CHAR, RGB_CHAR_BYTES, NULL);

	(void)sprite_vram_load(sprite_char, scene_char, CHAR_BYTES);
	(void)sprite_vram_load(rgb_char, scene_rgb_char, RGB_CHAR_BYTES);
	// The type, the priority numbers and SPCAOS reach the VDP2 with a sync.
	vdp2_sync();
	vdp2_sync_wait();

	const int32_t * const it = T(items);
	uint32_t count = sizeof(T(items)) / sizeof(T(items)[0]) / SCENE_ITEM_FIELDS;

	while (true) {
		draw_list_begin(NULL);
		for (uint32_t i = 0; i < count; i++) {
			const int32_t * const f = &it[i * SCENE_ITEM_FIELDS];
			const int16_t x0 = (int16_t)f[1], y0 = (int16_t)f[2], x1 = (int16_t)f[3], y1 = (int16_t)f[4];
			const uint16_t colour = sprite_format_colour(&format, (uint8_t)f[5], 0, (uint16_t)f[6], false);

			if ((f[0] == ITEM_SPRITE) || (f[0] == ITEM_RGB_SPRITE)) {
				const bool rgb = (f[0] == ITEM_RGB_SPRITE);
				draw_list_sprite_t sprite = {
					.form = DRAW_LIST_FORM_NORMAL,
					.char_base = (vdp1_vram_t)(rgb ? rgb_char : sprite_char),
					.width = SCENE_CHAR_W,
					.height = SCENE_CHAR_H,
					.draw_mode = { .color_mode = rgb ? VDP1_CMDT_CM_RGB_32768 : VDP1_CMDT_CM_CB_16,
					    .cc_mode = VDP1_CMDT_CC_REPLACE },
					.color_bank = rgb ? 0 : colour
				};

				sprite.points[0] = (int16_vec2_t){ .x = x0, .y = y0 };
				draw_list_sprite_add(&sprite, (uint16_t)(i + 1));
				continue;
			}
			draw_list_shape_t shape = {
				.kind = (f[0] == ITEM_LINE) ? DRAW_LIST_SHAPE_LINE : DRAW_LIST_SHAPE_POLYGON,
				.color = colour,
				.draw_mode = { .cc_mode = VDP1_CMDT_CC_REPLACE }
			};

			shape.points[0] = (int16_vec2_t){ .x = x0, .y = y0 };
			shape.points[1] = (int16_vec2_t){ .x = x1, .y = (f[0] == ITEM_LINE) ? y1 : y0 };
			shape.points[2] = (int16_vec2_t){ .x = x1, .y = y1 };
			shape.points[3] = (int16_vec2_t){ .x = x0, .y = y1 };
			draw_list_shape_add(&shape, (uint16_t)(i + 1));
		}
#if MODES_CONTROL == MODES_CONTROL_RGB
		{
			// The RGB sprite in an 8-bit frame buffer: the layer must refuse it.
			draw_list_sprite_t sprite = {
				.form = DRAW_LIST_FORM_NORMAL, .char_base = (vdp1_vram_t)rgb_char, .width = SCENE_CHAR_W,
				.height = SCENE_CHAR_H,
				.draw_mode = { .color_mode = VDP1_CMDT_CM_RGB_32768, .cc_mode = VDP1_CMDT_CC_REPLACE }
			};

			sprite.points[0] = (int16_vec2_t){ .x = 100, .y = 100 };
			draw_list_sprite_add(&sprite, 1);
		}
#endif
		draw_list_submit();
		vdp1_sync();
		vdp1_sync_wait();
	}
#else
	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
#endif
}
