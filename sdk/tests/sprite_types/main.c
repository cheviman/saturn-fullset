/**
 *    Name:         main.c
 *    Description:  The sprites-over-planes test's program (#126): draws scene SPRITE_TYPES_SCENE of scenes.h, two
 *                  planes through the layer's scroll planes and its sprites through the draw list, with the sprite
 *                  type, priority numbers and palette of sprite_format.h, and holds it. sprite_types.py works out the
 *                  registers, command tables and frame from scenes.h alone. SPRITE_TYPES_CONTROL_LEVEL draws scene
 *                  SCENE_CONTROL_SCENE with sprite SCENE_CONTROL_SPRITE one level higher; SPRITE_TYPES_CONTROL_NONE_FITS
 *                  asks a type for 8 levels, 8 ratios and 1024 colours, which none holds (type 7 has 9 colour bits).
 *                  The MSB shadow's scenes (#307) draw sprite shadows (the colour word's SD bit) and transparent
 *                  shadows (the word 8000H) with the screens SDCTL names, through sprite_format.h.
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

#define SPRITE_TYPES_CONTROL_NONE 0
#define SPRITE_TYPES_CONTROL_LEVEL 1
#define SPRITE_TYPES_CONTROL_NONE_FITS 2
#ifndef SPRITE_TYPES_CONTROL
#define SPRITE_TYPES_CONTROL SPRITE_TYPES_CONTROL_NONE
#endif

#if SPRITE_TYPES_CONTROL == SPRITE_TYPES_CONTROL_NONE
#ifndef SPRITE_TYPES_SCENE
#error "SPRITE_TYPES_SCENE: the scene of scenes.h this disc draws"
#endif
#define SPRITE_TYPES_DRAWN SPRITE_TYPES_SCENE
#else
#define SPRITE_TYPES_DRAWN SCENE_CONTROL_SCENE
#endif

// The VDP2 VRAM's four banks (ST-058-R2 Figure 3.1, p. 27).
#define VDP2_BANK_SIZE 0x20000
#define SCENE_VDP2_ADDR(offset) VDP2_VRAM_ADDR((offset) / VDP2_BANK_SIZE, (offset) % VDP2_BANK_SIZE)
// A 16 x 16 character of 16 colours: 4 bits a dot (VDP1 manual), the normal shadow's character all code 14 (its
// low nibble, ...1110, Figure 14.3, p. 257).
#define CHAR_BYTES (SCENE_CHAR_W * SCENE_CHAR_H / 2)
#define SHADOW_DOT 0xE
// sprite_vram's block: 32 bytes (the layer2d test's).
#define CHAR_BLOCK 32
// One plane's map side, and a sprite's record in scene_s<n>_sprites: x, y, level, ratio, bank, shadow, rgb.
#define MAP_SIDE 8
#define SPRITE_FIELDS 7

#define _F(n, field) __CONCAT(__CONCAT(SCENE_S, n), __CONCAT(_, field))
#define F(field) _F(SPRITE_TYPES_DRAWN, field)
#define _T(n, name) __CONCAT(__CONCAT(scene_s, n), __CONCAT(_, name))
#define T(name) _T(SPRITE_TYPES_DRAWN, name)

static plane_cell_t _maps[2][MAP_SIDE * MAP_SIDE];
static uint32_t _shadow_char[CHAR_BYTES / 4];
// The transparent shadow's character: every dot code 0, drawn with the transparent pixel disabled (SPD), so each dot
// is the colour bank alone, 8000H.
static uint32_t _zero_char[CHAR_BYTES / 4];

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, F(HIRES) ? VDP2_TVMD_HORZ_HIRESO_A : VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(SCENE_VDP2_ADDR(SCENE_BACK_VRAM), RGB1555(1, SCENE_BACK_R, SCENE_BACK_G, SCENE_BACK_B));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp2_cram_mode_set((vdp2_cram_mode_t)F(CRAM_MODE));

	// The planes: map entry (x, y) is the cell table's (x + y * STEP_Y) mod its length.
	const uint32_t * const cells[2] = { T(nbg0_cells), T(nbg1_cells) };
	const uint32_t steps[2] = { F(NBG0_MAP_STEP_Y), F(NBG1_MAP_STEP_Y) };
	const uint32_t lens[2] = { sizeof(T(nbg0_cells)) / 4, sizeof(T(nbg1_cells)) / 4 };
	plane_t planes[2];

	for (uint32_t k = 0; k < 2; k++) {
		for (uint32_t y = 0; y < MAP_SIDE; y++) {
			for (uint32_t x = 0; x < MAP_SIDE; x++) {
				_maps[k][y * MAP_SIDE + x] = cells[k][(x + y * steps[k]) % lens[k]];
			}
		}
	}
	planes[0] = (plane_t){ .screen = VDP2_SCRN_NBG0, .colours = PLANE_BANKS_COLOURS_16, .tiles = T(nbg0_tiles),
	    .tile_count = F(NBG0_TILE_COUNT), .map = _maps[0], .map_width = MAP_SIDE, .map_height = MAP_SIDE,
	    .palettes = T(nbg0_palettes), .palette_count = 1, .priority = F(NBG0_PRIORITY), .pn_bank = PLANE_BANKS_ANY,
	    .cg_bank = PLANE_BANKS_ANY };
	planes[1] = (plane_t){ .screen = VDP2_SCRN_NBG1, .colours = PLANE_BANKS_COLOURS_16, .tiles = T(nbg1_tiles),
	    .tile_count = F(NBG1_TILE_COUNT), .map = _maps[1], .map_width = MAP_SIDE, .map_height = MAP_SIDE,
	    .palettes = T(nbg1_palettes), .palette_count = 1, .priority = F(NBG1_PRIORITY), .pn_bank = PLANE_BANKS_ANY,
	    .cg_bank = PLANE_BANKS_ANY };
	plane_layer_t layer;

	plane_layer_set(&layer, planes, 2, &PLANE_LAYER_CONFIG_DEFAULT);

	// The VDP1: an 8-bit frame buffer for types 8 to F, RGB beside palette when asked; then the type.
	vdp1_env_t env;
	uint16_t width, height;

	vdp2_tvmd_display_res_get(&width, &height);
	vdp1_env_default_init(&env);
	env.bpp = F(HIRES) ? VDP1_ENV_BPP_8 : VDP1_ENV_BPP_16;
	env.color_mode = F(RGB) ? VDP1_ENV_COLOR_MODE_RGB_PALETTE : VDP1_ENV_COLOR_MODE_PALETTE;
	env.erase_points[0] = (int16_vec2_t){ .x = 0, .y = 0 };
	env.erase_points[1] = (int16_vec2_t){ .x = (int16_t)(width - 1), .y = (int16_t)(height - 1) };
	vdp1_env_set(&env);

	const uint8_t numbers[4] = { F(NUMBER0), F(NUMBER1), F(NUMBER2), F(NUMBER3) };
	sprite_format_request_t request = {
		.priorities = F(LEVELS), .colours = 16, .ratios = F(RATIOS), .shadow = (F(MSB) != 0),
		.byte_dots = (F(HIRES) != 0), .rgb = (F(RGB) != 0)
	};
	sprite_format_t format;

#if SPRITE_TYPES_CONTROL == SPRITE_TYPES_CONTROL_NONE_FITS
	request = (sprite_format_request_t){ .priorities = 8, .colours = 1024, .ratios = 8 };
	sprite_format_set(&format, &request, numbers, scene_sprite_palette, 256, SCENE_SPRITE_CRAM);
#else
	sprite_format_force(&format, &request, F(TYPE), numbers, scene_sprite_palette, 256, SCENE_SPRITE_CRAM);
#endif
	// The screens the shadows darken, and the transparent shadow on or off.
	sprite_format_shadow_set((uint16_t)(((F(SHADOWS) & SCENE_SHADOW_NBG0) ? VDP2_SCRN_NBG0 : 0) |
	    ((F(SHADOWS) & SCENE_SHADOW_NBG1) ? VDP2_SCRN_NBG1 : 0) | ((F(SHADOWS) & SCENE_SHADOW_BACK) ? VDP2_SCRN_BACK : 0)),
	    F(TRANSPARENT) != 0);

	// The characters.
	sprite_vram_init(CHAR_BLOCK);
	draw_list_init();
	for (uint32_t i = 0; i < (CHAR_BYTES / 4); i++) {
		_shadow_char[i] = 0x11111111UL * SHADOW_DOT;
	}
	void * const sprite_char = sprite_vram_alloc(SPRITE_VRAM_CHAR, CHAR_BYTES, NULL);
	void * const shadow_char = sprite_vram_alloc(SPRITE_VRAM_CHAR, CHAR_BYTES, NULL);
	void * const zero_char = sprite_vram_alloc(SPRITE_VRAM_CHAR, CHAR_BYTES, NULL);

	(void)sprite_vram_load(sprite_char, scene_char, CHAR_BYTES);
	(void)sprite_vram_load(shadow_char, _shadow_char, CHAR_BYTES);
	(void)sprite_vram_load(zero_char, _zero_char, CHAR_BYTES);
	vdp2_sync();
	vdp2_sync_wait();

	const int32_t * const sp = T(sprites);
	const uint16_t shadow = sprite_format_normal_shadow(&format);

	while (true) {
		draw_list_begin(NULL);
		for (uint32_t i = 0; i < F(SPRITES); i++) {
			const int32_t * const f = &sp[i * SPRITE_FIELDS];
			uint8_t level = (uint8_t)f[2];

#if SPRITE_TYPES_CONTROL == SPRITE_TYPES_CONTROL_LEVEL
			if (i == SCENE_CONTROL_SPRITE) {
				level++;
			}
#endif
			const int16_vec2_t at = { .x = (int16_t)f[0], .y = (int16_t)f[1] };

			if (f[6] != 0) {
				// An RGB sprite: a 16 x 16 polygon of that colour, MSB set (Table 6.3, VDP1 manual).
				draw_list_shape_t shape = { .kind = DRAW_LIST_SHAPE_POLYGON, .color = (uint16_t)f[6],
				    .draw_mode = { .cc_mode = VDP1_CMDT_CC_REPLACE } };

				shape.points[0] = at;
				shape.points[1] = (int16_vec2_t){ .x = (int16_t)(at.x + SCENE_CHAR_W - 1), .y = at.y };
				shape.points[2] = (int16_vec2_t){ .x = (int16_t)(at.x + SCENE_CHAR_W - 1),
				    .y = (int16_t)(at.y + SCENE_CHAR_H - 1) };
				shape.points[3] = (int16_vec2_t){ .x = at.x, .y = (int16_t)(at.y + SCENE_CHAR_H - 1) };
				draw_list_shape_add(&shape, (uint16_t)(i + 1));
				continue;
			}
			const int32_t kind = f[5];

			if (kind == SCENE_KIND_TRANSPARENT_SHADOW) {
				// The transparent shadow: every dot the word 8000H, its code 0 drawn (SPD).
				draw_list_sprite_t sprite = {
					.form = DRAW_LIST_FORM_NORMAL,
					.char_base = (vdp1_vram_t)zero_char,
					.width = SCENE_CHAR_W,
					.height = SCENE_CHAR_H,
					.color_bank = sprite_format_transparent_shadow(&format),
					.draw_mode = { .color_mode = VDP1_CMDT_CM_CB_16, .cc_mode = VDP1_CMDT_CC_REPLACE,
					    .trans_pixel_disable = true }
				};

				sprite.points[0] = at;
				draw_list_sprite_add(&sprite, (uint16_t)(i + 1));
				continue;
			}
			draw_list_sprite_t sprite = {
				.form = DRAW_LIST_FORM_NORMAL,
				.char_base = (vdp1_vram_t)((kind == SCENE_KIND_NORMAL_SHADOW) ? shadow_char : sprite_char),
				.width = SCENE_CHAR_W,
				.height = SCENE_CHAR_H,
				.draw_mode = { .color_mode = VDP1_CMDT_CM_CB_16, .cc_mode = VDP1_CMDT_CC_REPLACE }
			};

			sprite.points[0] = at;
			// The normal shadow: its dot colour data is the type's shadow code, the character's dots its low nibble;
			// on types C to F the code is the whole byte, the shared bits in it.
			// A sprite shadow: the colour word's SD bit, where the type has one (scene 22's type 0 has none: its words'
			// MSB is the priority level's).
			sprite.color_bank = (kind == SCENE_KIND_NORMAL_SHADOW) ? (uint16_t)((format.type >= 0xC) ? (shadow & ~0xFU) :
			    sprite_format_colour(&format, level, 0, (uint16_t)(shadow & ~0xFU), false)) :
			    sprite_format_colour(&format, level, (uint8_t)f[3], (uint16_t)f[4],
			    (kind == SCENE_KIND_SPRITE_SHADOW) && format.sd);
			draw_list_sprite_add(&sprite, (uint16_t)(i + 1));
		}
		draw_list_submit();
		vdp1_sync();
		vdp1_sync_wait();
	}
}
