/**
 *    Name:         main.c
 *    Description:  The high-speed shrink test's program (#706): scene.h's characters at each of their widths through
 *                  liblayer2d's draw_list, scaled and distorted, with HSS off and on. The control disc leaves the bit off
 *                  everywhere (DRAW_LIST_HSS_CONTROL). draw_list_hss.py checks its frame.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include <janus.h>
#include <draw_list.h>

#include "scene.h"

#ifndef DRAW_LIST_HSS_CONTROL
#define DRAW_LIST_HSS_CONTROL	0
#endif

// The sprite screen over the back screen (PRISA, ST-058-R2 p. 209): any priority above 0 shows it.
#define SPRITE_PRIORITY		6

// A character's bytes in VRAM: 2 a dot in colour mode 5, on 20H (ST-013-R3 §6.5, p. 103), which every width of 8 or more
// by 8 lines is.
#define CHAR_BYTES(width)	((uint32_t)(width) * SCENE_CHAR_HEIGHT * sizeof(uint16_t))

static const uint8_t _char_widths[SCENE_CHAR_COUNT] = SCENE_CHAR_WIDTHS;
static const uint8_t _drawn_widths[SCENE_CHAR_COUNT][SCENE_WIDTHS_MAX] = SCENE_DRAWN_WIDTHS;
static vdp1_vram_t _chars[SCENE_CHAR_COUNT];

static void
_chars_write(void)
{
	vdp1_vram_partitions_t partitions;

	vdp1_vram_partitions_get(&partitions);

	vdp1_vram_t base = (vdp1_vram_t)partitions.texture_base;

	for (uint32_t i = 0; i < SCENE_CHAR_COUNT; i++) {
		volatile uint16_t * const dots = (volatile uint16_t *)base;
		const uint32_t width = _char_widths[i];

		for (uint32_t d = 0; d < (width * SCENE_CHAR_HEIGHT); d++) {
			const uint32_t column = d % width;

			dots[d] = RGB1555(1, column, 31 - column, SCENE_BLUE_FIRST + (i * SCENE_BLUE_STEP)).raw;
		}

		_chars[i] = base;
		base += CHAR_BYTES(width);
	}
}

static void
_line_add(uint32_t i, draw_list_form_t form, bool hss, vdp1_cmdt_char_flip_t flip, int16_t y)
{
	int16_t x = SCENE_X;

	for (uint32_t k = 0; (k < SCENE_WIDTHS_MAX) && (_drawn_widths[i][k] != 0); k++) {
		const int16_t right = (int16_t)(x + _drawn_widths[i][k] - 1);
		const int16_t lower = (int16_t)(y + SCENE_CHAR_HEIGHT - 1);
		draw_list_sprite_t sprite = {
			.form = form,
			.char_base = _chars[i],
			.width = _char_widths[i],
			.height = SCENE_CHAR_HEIGHT,
			.flip = flip,
			.draw_mode = {
				.color_mode = VDP1_CMDT_CM_RGB_32768,
				.trans_pixel_disable = true,
				.end_code_disable = true,
				.hss_enable = hss && !DRAW_LIST_HSS_CONTROL
			}
		};

		sprite.points[0] = (int16_vec2_t){ .x = x, .y = y };

		if (form == DRAW_LIST_FORM_SCALED_CORNERS) {
			sprite.points[1] = (int16_vec2_t){ .x = right, .y = lower };
		} else {
			sprite.points[1] = (int16_vec2_t){ .x = right, .y = y };
			sprite.points[2] = (int16_vec2_t){ .x = right, .y = lower };
			sprite.points[3] = (int16_vec2_t){ .x = x, .y = lower };
		}

		(void)draw_list_sprite_add(&sprite, 0);
		x = (int16_t)(right + 1 + SCENE_GAP);
	}
}

void
main(void)
{
	static const draw_list_form_t forms[] = { DRAW_LIST_FORM_SCALED_CORNERS, DRAW_LIST_FORM_DISTORTED };
	static const vdp1_cmdt_char_flip_t flips[] = { VDP1_CMDT_CHAR_FLIP_NONE, VDP1_CMDT_CHAR_FLIP_H };

	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	draw_list_init();
	_chars_write();

	while (true) {
		int16_t y = SCENE_Y;

		draw_list_begin(NULL);

		for (uint32_t i = 0; i < SCENE_CHAR_COUNT; i++) {
			for (uint32_t form = 0; form < 2; form++) {
				for (uint32_t hss = 0; hss < 2; hss++) {
					for (uint32_t flip = 0; flip < 2; flip++) {
						_line_add(i, forms[form], hss != 0, flips[flip], y);
						y += SCENE_LINE;
					}
				}
			}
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
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
