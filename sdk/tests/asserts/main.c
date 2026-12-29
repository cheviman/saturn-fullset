/**
 *    Name:         main.c
 *    Description:  The asserts test's program (#1149): a scroll plane, a draw_list shape and a line of text, so that it
 *                  holds the asserts of liblayer2d's three and of what they call. asserts.py reads the words left in
 *                  each of its builds (ASSERTS WORDS, QUIET and NONE). With ASSERTS_STOP its shape asks for a colour
 *                  calculation that is prohibited, so that draw_list's assert stops it at the first frame.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>

#include <janus.h>

#include <draw_list.h>
#include <scroll_plane.h>
#include <sprite_vram.h>
#include <text.h>

#include "font.h"

// The back screen's colour table: the last word of VRAM.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x01FFFE)
#define SPRITE_PRIORITY 6
#define PLANE_PRIORITY 3
#define MAP_SIDE 4
#define TEXT_X 16
#define TEXT_Y 16
// Colour calculation 5 is prohibited (ST-013-R3 §6.3, p. 93).
#define CC_PROHIBITED 5

static const uint8_t _tiles[32 * 2] = { [32 ... 63] = 0x11 };
static const uint16_t _palette[16] = { 0x8000, 0xFFFF };
static const plane_cell_t _map[MAP_SIDE * MAP_SIDE] = { 1, 0, 1, 0 };
static const plane_t _plane = {
	.screen = VDP2_SCRN_NBG0,
	.colours = PLANE_BANKS_COLOURS_16,
	.tiles = _tiles,
	.tile_count = 2,
	.map = _map,
	.map_width = MAP_SIDE,
	.map_height = MAP_SIDE,
	.palettes = _palette,
	.palette_count = 1,
	.priority = PLANE_PRIORITY
};
static plane_layer_t _layer;

static const text_font_t _font = TEXT_FONT(font, FONT, NULL);
static text_vdp1_t _text;

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 8));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	plane_layer_set(&_layer, &_plane, 1, &PLANE_LAYER_CONFIG_DEFAULT);

	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);
	draw_list_init();
	const bool loaded = text_vdp1_load(&_text, &_font, font_palette, 0);
	assert(loaded);
	(void)loaded;

	draw_list_shape_t shape = {
		.kind = DRAW_LIST_SHAPE_LINE,
		.points = { INT16_VEC2_INITIALIZER(-32, 32), INT16_VEC2_INITIALIZER(32, 32) },
		.color = 0xFFFF
	};
#ifdef ASSERTS_STOP
	shape.draw_mode.cc_mode = CC_PROHIBITED;
#endif

	for (fix16_t scroll = 0;; scroll += FIX16(1.0)) {
		draw_list_begin(NULL);
		draw_list_shape_add(&shape, 1);
		text_vdp1_draw(&_text, "ASSERTS", TEXT_X, TEXT_Y, 0);
		draw_list_submit();
		plane_scroll_set(&_layer, VDP2_SCRN_NBG0, scroll, scroll);
		vdp1_sync();
		vdp2_sync();
		vdp1_sync_wait();
		vdp2_sync_wait();
	}
}
