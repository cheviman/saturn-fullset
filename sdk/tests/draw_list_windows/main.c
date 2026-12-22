/**
 *    Name:         main.c
 *    Description:  The draw_list windows test's program (#572). Every frame, in DRAW_LIST_MODE_REFUSE: opens
 *                  scene.h's first window over the preamble's, adds its sprites (one past its far limit), tries a
 *                  sprite, a line and a window that must be refused, opens the second window, adds its sprites, and fills
 *                  the list until it refuses; then leaves the calls' results in VDP1 VRAM. draw_list_windows.py
 *                  reads the tables, the results and the frame.
 *    Version:      0.1.1
 *    Created:      08-12-2026
 *    Modified:     21-12-2026 (0.1.1: a refused shape, #929);
 *                  08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include <janus.h>
#include <draw_list.h>

#include "scene.h"

// The sprite screen over the back screen (PRISA, ST-058-R2 p. 209): any priority above 0 shows it.
#define SPRITE_PRIORITY		6

// The results' words at SCENE_RESULT_VRAM, in scene.h's order.
#define RESULT_MAGIC		0
#define RESULT_MASK		1
#define RESULT_FILL		2
#define RESULT_REFUSED		3
#define RESULT_COUNT		4
#define RESULT_CAPACITY		5

#define WINDOW_COUNT		(sizeof(scene_windows) / sizeof(scene_windows[0]) / SCENE_WINDOW_FIELDS)
#define SPRITE_COUNT		(sizeof(scene_sprites) / sizeof(scene_sprites[0]) / SCENE_SPRITE_FIELDS)

static draw_list_window_t _windows[WINDOW_COUNT];

static void
_windows_set(void)
{
	for (uint32_t i = 0; i < WINDOW_COUNT; i++) {
		const int32_t * const row = &scene_windows[i * SCENE_WINDOW_FIELDS];

		_windows[i].clip_ul = (int16_vec2_t){ .x = (int16_t)row[0], .y = (int16_t)row[1] };
		_windows[i].clip_lr = (int16_vec2_t){ .x = (int16_t)row[2], .y = (int16_t)row[3] };
		_windows[i].local = (int16_vec2_t){ .x = (int16_t)row[4], .y = (int16_t)row[5] };
		_windows[i].far = (uint16_t)row[6];
	}
}

// Every dot of character i the colour's word, written by the CPU before the first list is drawn.
static void
_chars_write(void)
{
	for (uint32_t i = 0; i < SCENE_COLOR_COUNT; i++) {
		volatile uint16_t * const dots =
		    (volatile uint16_t *)VDP1_VRAM(SCENE_TEXTURE_VRAM + (i * SCENE_CHAR_BYTES));

		for (uint32_t d = 0; d < (SCENE_CHAR_WIDTH * SCENE_CHAR_HEIGHT); d++) {
			dots[d] = scene_colors[i];
		}
	}
}

static draw_list_sprite_t
_sprite_make(int16_t x, int16_t y, uint32_t color)
{
	draw_list_sprite_t sprite = {
		.form = DRAW_LIST_FORM_NORMAL,
		.char_base = VDP1_VRAM(SCENE_TEXTURE_VRAM + (color * SCENE_CHAR_BYTES)),
		.width = SCENE_CHAR_WIDTH,
		.height = SCENE_CHAR_HEIGHT,
		.draw_mode = { .raw = SCENE_PMOD }
	};

	sprite.points[0] = (int16_vec2_t){ .x = x, .y = y };

	return sprite;
}

// Window w's sprites in scene order; each call's return goes to the next bit of *mask from *bit.
static void
_window_sprites_add(uint32_t w, uint16_t *mask, uint32_t *bit)
{
	for (uint32_t i = 0; i < SPRITE_COUNT; i++) {
		const int32_t * const row = &scene_sprites[i * SCENE_SPRITE_FIELDS];

		if ((uint32_t)row[0] != w) {
			continue;
		}

		const draw_list_sprite_t sprite = _sprite_make((int16_t)row[1], (int16_t)row[2], (uint32_t)row[3]);

		if (draw_list_sprite_add(&sprite, (uint16_t)row[4])) {
			*mask |= (uint16_t)(1U << *bit);
		}

		(*bit)++;
	}
}

static void
_frame(void)
{
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);
	uint16_t mask = 0;
	uint32_t bit = 0;

	draw_list_begin(NULL);

	// Window 0 over the preamble's user clip and local coordinates (no table added yet).
	if (draw_list_window_open(&_windows[0])) {
		mask |= (uint16_t)(1U << bit);
	}
	bit++;

	_window_sprites_add(0, &mask, &bit);

	// Refused: a vertex past 1023, a sprite's and a line's, and a clip past the system clip.
	{
		const draw_list_sprite_t bad = _sprite_make(SCENE_BAD_X, 0, 0);

		if (draw_list_sprite_add(&bad, SCENE_BAD_DEPTH)) {
			mask |= (uint16_t)(1U << bit);
		}
		bit++;

		draw_list_shape_t bad_line = { .kind = DRAW_LIST_SHAPE_LINE };

		bad_line.points[1].x = SCENE_BAD_X;

		if (draw_list_shape_add(&bad_line, SCENE_BAD_DEPTH)) {
			mask |= (uint16_t)(1U << bit);
		}
		bit++;

		draw_list_window_t bad_window = _windows[1];

		bad_window.clip_lr.x = SCENE_BAD_CLIP_X;

		if (draw_list_window_open(&bad_window)) {
			mask |= (uint16_t)(1U << bit);
		}
		bit++;
	}

	if (draw_list_window_open(&_windows[1])) {
		mask |= (uint16_t)(1U << bit);
	}
	bit++;

	_window_sprites_add(1, &mask, &bit);

	// The fill, until the list is full.
	const draw_list_sprite_t fill = _sprite_make(SCENE_FILL_X, SCENE_FILL_Y, SCENE_FILL_COLOR);
	uint16_t filled = 0;

	while ((filled < SCENE_FILL_MAX) && draw_list_sprite_add(&fill, SCENE_FILL_DEPTH)) {
		filled++;
	}

	results[RESULT_MAGIC] = SCENE_RESULT_MAGIC;
	results[RESULT_MASK] = mask;
	results[RESULT_FILL] = filled;
	results[RESULT_REFUSED] = draw_list_refused_get();
	results[RESULT_COUNT] = draw_list_count_get();
	results[RESULT_CAPACITY] = draw_list_capacity_get();

	draw_list_submit();
}

void
main(void)
{
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	// SCENE_CMDT_COUNT tables, so the texture region starts at SCENE_TEXTURE_VRAM, and Janus's default sizes
	// after it.
	vdp1_vram_partitions_set(SCENE_CMDT_COUNT, VDP1_VRAM_DEFAULT_TEXTURE_SIZE,
	    VDP1_VRAM_DEFAULT_GOURAUD_COUNT, VDP1_VRAM_DEFAULT_CLUT_COUNT);
	draw_list_init();
	draw_list_mode_set(DRAW_LIST_MODE_REFUSE);

	_windows_set();
	_chars_write();

	while (true) {
		_frame();
		vdp1_sync();
		vdp1_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), (rgb1555_t){ .raw = SCENE_BACK_COLOR });
	vdp2_tvmd_display_set();
}
