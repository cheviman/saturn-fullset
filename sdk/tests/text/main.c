/**
 *    Name:         main.c
 *    Description:  The text test's program (#38): the game's strings, from en.po or es.po (TEXT_LANGUAGE), drawn
 *                  in font.png's glyphs as VDP1 sprites at whole pixels, each glyph its own width (liblayer2d's
 *                  text.c), a line built at run time among them; and one string written into NBG0's map, a whole
 *                  cell a glyph. text.py checks the frame against the picture it draws from the same sheet,
 *                  characters file and PO files.
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>

#include <janus.h>
#include <sprite_vram.h>
#include <draw_list.h>
#include <scroll_plane.h>
#include <text.h>
#include "font.h"
#include "game_text.h"
#include "scene.h"

// The language this disc draws: its index among the PO files the build converted (CMakeLists.txt), or the
// console's, as the BIOS keeps it in SMEM (TEXT_LANGUAGE_CONSOLE: smpc_smem_language_get and game_text_console).
#define TEXT_LANGUAGE_CONSOLE 0xFF
#ifndef TEXT_LANGUAGE
#define TEXT_LANGUAGE GAME_TEXT_LANG_EN
#endif

// The line built at run time: no build checked it, so its 'ã' (not in font.txt) draws the font's '?'.
// text.py draws the same text: change one, change the other.
#define RUNTIME_FORMAT "Ação: %d"
#define RUNTIME_NUMBER 1200
#define RUNTIME_SIZE 32

// The back screen's colour table: the last word of VRAM, which PLANE_LAYER_CONFIG_DEFAULT keeps for it.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x01FFFE)

// A glyph's cells one under the other: 8 rows a cell (scroll_plane.h, PLANE_CELL_DOTS).
#define GLYPH_CELLS (FONT_GLYPH_HEIGHT / PLANE_CELL_DOTS)

static const text_font_t _font = TEXT_FONT(font, FONT, font_widths);
static plane_cell_t _map[SCENE_PLANE_MAP_WIDTH * SCENE_PLANE_MAP_HEIGHT];
static plane_layer_t _layer;
static text_vdp1_t _text;
static char _runtime[RUNTIME_SIZE];
static uint8_t _language = TEXT_LANGUAGE;

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, SCENE_BACK_R, SCENE_BACK_G, SCENE_BACK_B));
	vdp2_tvmd_display_set();
}

// NBG0: every cell the space's upper cell, which has no dot, then the string written over it.
static void
_plane_set(void)
{
	const int32_t space = text_glyph_find(&_font, ' ');
	assert(space != TEXT_NO_GLYPH);
	for (uint32_t i = 0; i < SCENE_PLANE_MAP_WIDTH * SCENE_PLANE_MAP_HEIGHT; i++) {
		_map[i] = PLANE_CELL((uint32_t)space * GLYPH_CELLS, 0, 0);
	}
	text_vdp2_write(&_font, _map, SCENE_PLANE_MAP_WIDTH, SCENE_PLANE_MAP_HEIGHT, SCENE_PLANE_COLUMN,
	    SCENE_PLANE_ROW, 0, game_text[_language][SCENE_PLANE_STRING]);

	const plane_t planes[] = {
		{
			.screen = VDP2_SCRN_NBG0,
			.colours = PLANE_BANKS_COLOURS_16,
			.tiles = font,
			.tile_count = FONT_GLYPHS * GLYPH_CELLS,
			.map = _map,
			.map_width = SCENE_PLANE_MAP_WIDTH,
			.map_height = SCENE_PLANE_MAP_HEIGHT,
			.palettes = font_palette,
			.palette_count = 1,
			.priority = SCENE_PLANE_PRIORITY,
			.pn_bank = PLANE_BANKS_ANY,
			.cg_bank = PLANE_BANKS_ANY
		}
	};
	plane_layer_set(&_layer, planes, 1, &PLANE_LAYER_CONFIG_DEFAULT);
}

static void
_sprites_set(void)
{
	// The glyphs' dots are lookup table words with their MSB set (satasset's palette), so the sprite layer
	// shows them as RGB (SPCTL SPCLMD 1, as layer2d's test sets it).
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	// A sprite pixel with PR 0 takes its priority from sprite register 0 (PRISA S0PRIN): above NBG0.
	vdp2_sprite_priority_set(0, SCENE_SPRITE_PRIORITY);

	sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);
	draw_list_init();
	const bool loaded = text_vdp1_load(&_text, &_font, font_palette, SCENE_SPACING);
	assert(loaded);
	(void)loaded;
}

static void
_frame_draw(void)
{
	draw_list_begin(NULL);
	for (uint32_t i = 0; i < SCENE_LINES; i++) {
		text_vdp1_draw(&_text, game_text[_language][scene_line_string[i]], scene_line_x[i],
		    scene_line_y[i], 0);
	}
	text_vdp1_draw(&_text, _runtime, SCENE_RUNTIME_X, SCENE_RUNTIME_Y, 0);
	draw_list_submit();
}

// The console's language: Janus's INTBACK, once input_init() has run, reads SMEM at a VBLANK-IN, and
// input_update() takes in what it read.
static void
_console_language_set(void)
{
	input_init();
	while (smpc_smem_get() == NULL) {
		vdp2_sync();
		vdp2_sync_wait();
		input_update();
	}
	_language = game_text_console[smpc_smem_language_get()];
}

void
main(void)
{
	snprintf(_runtime, sizeof(_runtime), RUNTIME_FORMAT, RUNTIME_NUMBER);
	if (_language == TEXT_LANGUAGE_CONSOLE) {
		_console_language_set();
	}
	_plane_set();
	_sprites_set();

	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
		_frame_draw();
		vdp1_sync();
		vdp1_sync_wait();
	}
}
