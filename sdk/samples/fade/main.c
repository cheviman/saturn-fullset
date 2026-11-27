/**
 *    Name:         main.c
 *    Description:  The fade sample (#69): eight VDP1 quads over an NBG, each blended with it by the VDP2's colour
 *                  calculation at its own ratio, from mostly the NBG to the quad, as Sonic R fades its far track
 *                  in against the sky: each quad's colour word carries the colour calculation bits that pick one
 *                  of the eight sprite ratio registers, and the VDP2 blends the sprite, the top image, with the
 *                  NBG under it. Only the SDK's functions, no register written by hand. The control disc
 *                  (FADE_CONTROL) leaves the sprite's colour calculation off, so its quads come out opaque.
 *    Version:      0.1.0
 *    Created:      27-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <draw_list.h>
#include <scroll_plane.h>
#include <sprite_format.h>
#include "fade.h"

#ifndef FADE_CONTROL
#define FADE_CONTROL 0
#endif

// The back screen's colour: the last word of VDP2 VRAM bank B1, where the samples keep it.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x01FFFE)
// One 8 x 8 tile of 16 colours (4 bits a dot, 32 bytes), every dot colour 1 of the plane's palette.
#define TILE_WORDS 8
#define TILE_ALL_ONE 0x11111111UL
#define NBG_DOT 1
// A map of the whole display in 8 x 8 cells, all that tile.
#define MAP_W (FADE_WIDTH / 8)
#define MAP_H (FADE_HEIGHT / 8)
// A palette of 16 colours, and the sprites' in colour RAM from entry 256, on a 256-entry boundary (CRAOFB SPCAOS,
// ST-058-R2 p. 217); the quads' dot colour is its entry 1.
#define PALETTE_WORDS 16
#define SPRITE_CRAM 256
#define QUAD_DOT 1

static uint32_t _tile[TILE_WORDS];
static plane_cell_t _map[MAP_W * MAP_H];
static uint16_t _nbg_palette[PALETTE_WORDS];
static uint16_t _sprite_palette[PALETTE_WORDS];

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, FADE_BACK_R, FADE_BACK_G, FADE_BACK_B));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	// NBG0: the whole display one colour, under the quads.
	for (uint32_t i = 0; i < TILE_WORDS; i++) {
		_tile[i] = TILE_ALL_ONE;
	}
	for (uint32_t i = 0; i < (MAP_W * MAP_H); i++) {
		_map[i] = PLANE_CELL(0, 0, 0);
	}
	_nbg_palette[NBG_DOT] = RGB1555(1, FADE_NBG_R, FADE_NBG_G, FADE_NBG_B).raw;

	const plane_t plane = {
		.screen = VDP2_SCRN_NBG0,
		.colours = PLANE_BANKS_COLOURS_16,
		.tiles = _tile,
		.tile_count = 1,
		.map = _map,
		.map_width = MAP_W,
		.map_height = MAP_H,
		.palettes = _nbg_palette,
		.palette_count = 1,
		.priority = FADE_NBG_PRIORITY,
		.pn_bank = PLANE_BANKS_ANY,
		.cg_bank = PLANE_BANKS_ANY
	};
	plane_layer_t layer;

	plane_layer_set(&layer, &plane, 1, &PLANE_LAYER_CONFIG_DEFAULT);

	// The VDP1: a 16-bit frame buffer of palette dots.
	vdp1_env_t env;
	uint16_t width, height;

	vdp2_tvmd_display_res_get(&width, &height);
	vdp1_env_default_init(&env);
	env.bpp = VDP1_ENV_BPP_16;
	env.color_mode = VDP1_ENV_COLOR_MODE_PALETTE;
	env.erase_points[0] = (int16_vec2_t){ .x = 0, .y = 0 };
	env.erase_points[1] = (int16_vec2_t){ .x = (int16_t)(width - 1), .y = (int16_t)(height - 1) };
	vdp1_env_set(&env);

	// A sprite type whose dots carry three colour calculation bits, one of eight ratio registers (Figure 9.1,
	// pp. 200-202), and the quads' palette.
	const uint8_t numbers[1] = { FADE_SPRITE_PRIORITY };
	const sprite_format_request_t request = { .priorities = 1, .colours = PALETTE_WORDS, .ratios = FADE_STEPS };
	sprite_format_t format;

	_sprite_palette[QUAD_DOT] = RGB1555(1, FADE_QUAD_R, FADE_QUAD_G, FADE_QUAD_B).raw;
	sprite_format_set(&format, &request, numbers, _sprite_palette, PALETTE_WORDS, SPRITE_CRAM);

	// The colour calculation: ratio register k holds quad k's step; every sprite dot is taken (its priority
	// number is not over the condition number), blended by the top image's ratio, the quad's.
	for (uint8_t k = 0; k < FADE_STEPS; k++) {
		vdp2_sprite_cc_ratio_set(k, (uint8_t)(FADE_RATIO_FIRST - (FADE_RATIO_STEP * k)));
	}
	vdp2_sprite_cc_condition_set(VDP2_SPRITE_CC_PRIORITY_LE, FADE_SPRITE_PRIORITY);
	vdp2_scrn_cc_mode_set(VDP2_SCRN_CC_RATIO_TOP);
#if !FADE_CONTROL
	vdp2_scrn_cc_set(VDP2_SCRN_SPRITE);
#endif

	vdp2_sync();
	vdp2_sync_wait();

	draw_list_init();

	while (true) {
		draw_list_begin(NULL);
		for (uint8_t k = 0; k < FADE_STEPS; k++) {
			const int16_t x = (int16_t)(FADE_QUAD_LEFT + (k * (FADE_QUAD_W + FADE_QUAD_GAP)));
			const int16_t right = (int16_t)(x + FADE_QUAD_W - 1);
			const int16_t bottom = (int16_t)(FADE_QUAD_TOP + FADE_QUAD_H - 1);
			// A polygon's CMDCOLR is the dot it draws (Table 6.3, VDP1 manual): the quad's palette entry with
			// ratio register k's bits where the type has them.
			draw_list_shape_t shape = {
				.kind = DRAW_LIST_SHAPE_POLYGON,
				.color = sprite_format_colour(&format, 0, k, QUAD_DOT, false),
				.draw_mode = { .cc_mode = VDP1_CMDT_CC_REPLACE }
			};

			shape.points[0] = (int16_vec2_t){ .x = x, .y = FADE_QUAD_TOP };
			shape.points[1] = (int16_vec2_t){ .x = right, .y = FADE_QUAD_TOP };
			shape.points[2] = (int16_vec2_t){ .x = right, .y = bottom };
			shape.points[3] = (int16_vec2_t){ .x = x, .y = bottom };
			draw_list_shape_add(&shape, (uint16_t)(k + 1));
		}
		draw_list_submit();
		vdp1_sync();
		vdp1_sync_wait();
	}
}
