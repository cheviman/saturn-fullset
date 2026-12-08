/**
 *    Name:         main.c
 *    Description:  The turned sprite test's program (#573). It computes the corners sprite_turn_corners gives over
 *                  scene.h's grid and writes them to VDP1 VRAM, where sprite_turn.py reads them from the dump and
 *                  checks each against the exact rotation of sprite_turn.h's rounding; then it draws scene.h's
 *                  sprites, each turned through sprite_turn_add, and sprite_turn.py checks the frame's dots at
 *                  their corners. The controls (SPRITE_TURN_CONTROL) change what the program does and must fail:
 *                  APART computes every corner here instead, each product rounded to a dot on its own before
 *                  the two are added (the rule the header's rounding of the sum replaces); MOVED draws each
 *                  sprite one dot right of where its turn says, the grid as it is. SPRITE_TURN_OPTION turns the
 *                  grid and the sprites with one of sprite_turn_fine.h's choices (#577).
 *    Version:      0.2.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026 (0.2.0: the discs of the three choices, SPRITE_TURN_OPTION, #577)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdint.h>

#include <janus.h>
#include <draw_list.h>
#include <sprite_turn.h>
#include <sprite_vram.h>

#include <gamemath/fix16/fix16_trig.h>
#include <vdp1/corners.h>

#include "scene.h"

// The sprite screen over the back screen (PRISA, ST-058-R2 p. 209): any priority above 0 shows it.
#define SPRITE_PRIORITY			6
// The back screen's word, at the end of VRAM-B1.
#define BACK_VRAM			VDP2_VRAM_ADDR(3, 0x01FFFE)

#define SPRITE_TURN_CONTROL_NONE	0
#define SPRITE_TURN_CONTROL_APART	1
#define SPRITE_TURN_CONTROL_MOVED	2

#ifndef SPRITE_TURN_CONTROL
#define SPRITE_TURN_CONTROL		SPRITE_TURN_CONTROL_NONE
#endif

// The choice of sprite_turn_fine.h this disc turns with, grid and sprites (#577): none (the defaults), the products
// rounded down each, the far corner at the whole size, or a middle zoom point at half the scaled side.
#define SPRITE_TURN_OPTION_NONE		0
#define SPRITE_TURN_OPTION_FLOOR	1
#define SPRITE_TURN_OPTION_EXCLUSIVE	2
#define SPRITE_TURN_OPTION_HALF		3

#ifndef SPRITE_TURN_OPTION
#define SPRITE_TURN_OPTION		SPRITE_TURN_OPTION_NONE
#endif

#if SPRITE_TURN_OPTION == SPRITE_TURN_OPTION_FLOOR
#define TURN_ROUNDING			SPRITE_TURN_ROUND_FLOOR_EACH
#else
#define TURN_ROUNDING			SPRITE_TURN_ROUND_ONCE
#endif
#if SPRITE_TURN_OPTION == SPRITE_TURN_OPTION_EXCLUSIVE
#define TURN_EXTENT			SPRITE_TURN_EXTENT_EXCLUSIVE
#else
#define TURN_EXTENT			SPRITE_TURN_EXTENT_INCLUSIVE
#endif
#if SPRITE_TURN_OPTION == SPRITE_TURN_OPTION_HALF
#define TURN_CENTER			SPRITE_TURN_CENTER_HALF
#else
#define TURN_CENTER			SPRITE_TURN_CENTER_DOT
#endif

#define COUNT_OF(t)			(sizeof(t) / sizeof((t)[0]))

// The grid in VDP1 VRAM: the magic and the entry count, then each entry's corners, x and y a word each.
#define GRID_HEADER_LONGS		2
#define GRID_ENTRY_BYTES		(VDP1_CORNERS_COUNT * 2 * sizeof(uint16_t))

// The drawn character: one RGB1555 word a dot (colour mode 5, ST-013-R3 6.3, p. 92).
#define CHAR_DOTS			(SCENE_CHAR_W * SCENE_CHAR_H)
#define CHAR_BYTES			(CHAR_DOTS * sizeof(uint16_t))

#if SPRITE_TURN_CONTROL == SPRITE_TURN_CONTROL_APART
// The control's zoom point, as sprite_turn.c reads one (Figure 6.1, p. 73).
#define CONTROL_ZOOM_PLACE_MASK		0x3
#define CONTROL_ZOOM_ROW_SHIFT		2
#define CONTROL_ZOOM_NEAR		1
#define CONTROL_ZOOM_MIDDLE		2
#define CONTROL_PRODUCT_SHIFT		32
#define CONTROL_PRODUCT_HALF		(INT64_C(1) << (CONTROL_PRODUCT_SHIFT - 1))

static int32_t
_control_zoom_dot(uint32_t place, uint16_t size)
{
	if (place == CONTROL_ZOOM_NEAR) {
		return 0;
	}

	return (place == CONTROL_ZOOM_MIDDLE) ? (((int32_t)size - 1) / 2) : ((int32_t)size - 1);
}

// One product to the nearest dot, a half up, on its own.
static int32_t
_control_dot(int64_t product)
{
	return (int32_t)((product + CONTROL_PRODUCT_HALF) >> CONTROL_PRODUCT_SHIFT);
}

// sprite_turn_corners with each product rounded apart: what the test must tell from the header's rule.
static void __noinline
_control_corners(const sprite_turn_t *turn, uint16_t width, uint16_t height, int16_vec2_t *corners)
{
	fix16_t sine;
	fix16_t cosine;

	fix16_sincos(turn->angle, &sine, &cosine);

	const uint32_t code = (uint32_t)turn->zoom_point;
	const int32_t zx = _control_zoom_dot(code & CONTROL_ZOOM_PLACE_MASK, width);
	const int32_t zy = _control_zoom_dot((code >> CONTROL_ZOOM_ROW_SHIFT) & CONTROL_ZOOM_PLACE_MASK, height);
	const int32_t across[2] = { turn->scale_x * -zx, turn->scale_x * ((int32_t)width - 1 - zx) };
	const int32_t down[2] = { turn->scale_y * -zy, turn->scale_y * ((int32_t)height - 1 - zy) };
	// A, B, C, D: which of across and down each corner takes.
	static const uint8_t pick[VDP1_CORNERS_COUNT][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };

	for (uint32_t k = 0; k < VDP1_CORNERS_COUNT; k++) {
		const int64_t ox = across[pick[k][0]];
		const int64_t oy = down[pick[k][1]];

		corners[k].x = (int16_t)(turn->position.x + _control_dot(ox * cosine) + _control_dot(-(oy * sine)));
		corners[k].y = (int16_t)(turn->position.y + _control_dot(ox * sine) + _control_dot(oy * cosine));
	}
}
#endif

static void
_corners(const sprite_turn_t *turn, uint16_t width, uint16_t height, int16_vec2_t *corners)
{
#if SPRITE_TURN_CONTROL == SPRITE_TURN_CONTROL_APART
	_control_corners(turn, width, height, corners);
#else
	sprite_turn_corners(turn, width, height, corners);
#endif
}

// Every corner of scene.h's grid, in its order, to VDP1 VRAM.
static void
_grid_write(void)
{
	const uint32_t count = (COUNT_OF(scene_grid_sizes) / 2) * (COUNT_OF(scene_grid_scales) / 2) *
	    COUNT_OF(scene_grid_zooms) * SCENE_GRID_ANGLES;
	volatile uint32_t * const header = sprite_vram_alloc(SPRITE_VRAM_CHAR,
	    (GRID_HEADER_LONGS * sizeof(uint32_t)) + (count * GRID_ENTRY_BYTES), NULL);

	assert((header != NULL) && "sprite_turn test: no room for the grid in VDP1 VRAM");

	header[0] = SCENE_GRID_MAGIC;
	header[1] = count;

	volatile uint16_t *out = (volatile uint16_t *)&header[GRID_HEADER_LONGS];

	for (uint32_t s = 0; s < COUNT_OF(scene_grid_sizes); s += 2) {
		for (uint32_t c = 0; c < COUNT_OF(scene_grid_scales); c += 2) {
			for (uint32_t z = 0; z < COUNT_OF(scene_grid_zooms); z++) {
				for (uint32_t a = 0; a < SCENE_GRID_ANGLES; a++) {
					const sprite_turn_t turn = {
						.position = { .x = SCENE_GRID_X, .y = SCENE_GRID_Y },
						.zoom_point = (vdp1_cmdt_zoom_point_t)scene_grid_zooms[z],
						.scale_x = scene_grid_scales[c],
						.scale_y = scene_grid_scales[c + 1],
						.angle = (angle_t)(a * SCENE_GRID_ANGLE_STEP),
						.rounding = TURN_ROUNDING,
						.extent = TURN_EXTENT,
						.center = TURN_CENTER
					};
					int16_vec2_t corners[VDP1_CORNERS_COUNT];

					_corners(&turn, (uint16_t)scene_grid_sizes[s], (uint16_t)scene_grid_sizes[s + 1],
					    corners);
					for (uint32_t k = 0; k < VDP1_CORNERS_COUNT; k++) {
						*out++ = (uint16_t)corners[k].x;
						*out++ = (uint16_t)corners[k].y;
					}
				}
			}
		}
	}
}

static void
_sprite_add(const draw_list_sprite_t *sprite, const sprite_turn_t *turn, uint16_t depth)
{
#if SPRITE_TURN_CONTROL == SPRITE_TURN_CONTROL_NONE
	sprite_turn_add(sprite, turn, depth);
#else
	draw_list_sprite_t turned = *sprite;
	sprite_turn_t moved = *turn;

#if SPRITE_TURN_CONTROL == SPRITE_TURN_CONTROL_MOVED
	moved.position.x++;
#endif
	turned.form = DRAW_LIST_FORM_DISTORTED;
	_corners(&moved, sprite->width, sprite->height, turned.points);
	draw_list_sprite_add(&turned, depth);
#endif
}

void
main(void)
{
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	(void)sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);
	draw_list_init();

	volatile uint16_t * const character = sprite_vram_alloc(SPRITE_VRAM_CHAR, CHAR_BYTES, NULL);

	assert((character != NULL) && "sprite_turn test: no room for the character in VDP1 VRAM");
	for (uint32_t i = 0; i < CHAR_DOTS; i++) {
		character[i] = SCENE_SPRITE_COLOR;
	}

	_grid_write();

	// Colour mode 5, every dot drawn: no end code, no transparent dot (CMDPMOD, ST-013-R3 6.3, pp. 86-88).
	const draw_list_sprite_t sprite = {
		.char_base = (vdp1_vram_t)character,
		.width = SCENE_CHAR_W,
		.height = SCENE_CHAR_H,
		.flip = VDP1_CMDT_CHAR_FLIP_NONE,
		.draw_mode = {
			.color_mode = VDP1_CMDT_CM_RGB_32768,
			.cc_mode = VDP1_CMDT_CC_REPLACE,
			.end_code_disable = 1,
			.trans_pixel_disable = 1
		}
	};

	while (true) {
		draw_list_begin(NULL);
		for (uint32_t i = 0; i < COUNT_OF(scene_sprites); i += SCENE_SPRITE_FIELDS) {
			const int32_t * const f = &scene_sprites[i];
			const sprite_turn_t turn = {
				.position = { .x = (int16_t)f[0], .y = (int16_t)f[1] },
				.zoom_point = (vdp1_cmdt_zoom_point_t)f[2],
				.scale_x = f[3],
				.scale_y = f[4],
				.angle = (angle_t)f[5],
				.rounding = TURN_ROUNDING,
				.extent = TURN_EXTENT,
				.center = TURN_CENTER
			};

			_sprite_add(&sprite, &turn, (uint16_t)(1 + (i / SCENE_SPRITE_FIELDS)));
		}
		draw_list_submit();
		vdp1_sync();
		vdp1_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, (rgb1555_t){ .raw = SCENE_BACK_COLOR });
	vdp2_tvmd_display_set();
}
