/**
 *    Name:         main.c
 *    Description:  The text run test's program (#929). Every frame, in DRAW_LIST_MODE_REFUSE, it draws scene.h's
 *                  strings in a window with text_vdp1_draw, and in a second window the same glyphs one at a time with
 *                  draw_list_sprite_add. text_run.py checks that both leave the tables the VDP1 manual says.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include <janus.h>
#include <draw_list.h>
#include <sprite_vram.h>
#include <text.h>

#include "scene.h"

// The results' words at SCENE_RESULT_VRAM, in scene.h's order.
#define RESULT_MAGIC		0
#define RESULT_GLYPHS		1
#define RESULT_LUT		2
#define RESULT_REFUSED_TEXT	3
#define RESULT_REFUSED_SPRITES	4
#define RESULT_FULL_TEXT	5	// its tables, and the calls refused after them
#define RESULT_FULL_SPRITES	7

#define TEXT_COUNT		(sizeof(scene_texts) / sizeof(scene_texts[0]) / SCENE_TEXT_FIELDS)
#define TEXT_LENGTH_MAX		16
#define LINE_FEED		10

// A lookup table's 16 colours (§6.4, p. 97).
#define PALETTE_SIZE		16
// Two dots of 4 bits a byte: 11H is a colour twice.
#define DOTS_PAIR		0x11
// The dots' colours go from 1, since 0 is the transparent code, to 14, since 15 can be the end code.
#define DOT_COLOURS		14
#define COLOUR_WHITE		0xFFFF

// Where a VDP1 address goes in a command table: over 8 (§6.5, p. 103).
#define VRAM_UNIT(address)	((uint16_t)(((address) - VDP1_VRAM(0)) >> 3))

static uint8_t _glyphs[SCENE_GLYPH_COUNT * SCENE_GLYPH_BYTES] __aligned(4);
static uint32_t _chars[SCENE_GLYPH_COUNT];
static uint16_t _char_glyphs[SCENE_GLYPH_COUNT];
static uint16_t _palette[PALETTE_SIZE] __aligned(4);
static text_vdp1_t _text;

static const text_font_t _font = {
	.glyphs = _glyphs,
	.chars = _chars,
	.char_glyphs = _char_glyphs,
	.glyph_count = SCENE_GLYPH_COUNT,
	.glyph_width = SCENE_GLYPH_WIDTH,
	.glyph_height = SCENE_GLYPH_HEIGHT,
	.glyph_size = SCENE_GLYPH_BYTES
};

static const draw_list_window_t _window = {
	.clip_ul = { .x = 0, .y = 0 },
	.clip_lr = { .x = SCENE_WIDTH - 1, .y = SCENE_HEIGHT - 1 },
	.local = { .x = 0, .y = 0 },
	.far = SCENE_FAR
};

static void
_font_make(void)
{
	for (uint32_t i = 0; i < SCENE_GLYPH_COUNT; i++) {
		_chars[i] = SCENE_FIRST_POINT + i;
		_char_glyphs[i] = (uint16_t)i;

		for (uint32_t d = 0; d < SCENE_GLYPH_BYTES; d++) {
			_glyphs[(i * SCENE_GLYPH_BYTES) + d] = (uint8_t)(((i % DOT_COLOURS) + 1) * DOTS_PAIR);
		}
	}
	for (uint32_t i = 0; i < PALETTE_SIZE; i++) {
		_palette[i] = COLOUR_WHITE;
	}
}

static void
_text_draw(uint32_t index)
{
	const int32_t * const row = &scene_texts[index * SCENE_TEXT_FIELDS];
	char string[TEXT_LENGTH_MAX + 1];

	assert(row[4] <= TEXT_LENGTH_MAX);
	for (int32_t i = 0; i < row[4]; i++) {
		string[i] = (char)scene_characters[row[3] + i];
	}
	string[row[4]] = '\0';
	text_vdp1_draw(&_text, string, (int16_t)row[0], (int16_t)row[1], (uint16_t)row[2]);
}

// The string's glyphs as whole sprites, each through every rule of draw_list_sprite_add.
static void
_sprites_draw(uint32_t index)
{
	const int32_t * const row = &scene_texts[index * SCENE_TEXT_FIELDS];
	int32_t x = row[0];
	int32_t y = row[1];

	for (int32_t i = 0; i < row[4]; i++) {
		const uint32_t point = scene_characters[row[3] + i];

		if (point == LINE_FEED) {
			x = row[0];
			y += SCENE_GLYPH_HEIGHT;
			continue;
		}
		if ((point >= SCENE_FIRST_POINT) && (point < (SCENE_FIRST_POINT + SCENE_GLYPH_COUNT))) {
			draw_list_sprite_t sprite = {
				.form = DRAW_LIST_FORM_NORMAL,
				.char_base = _text.glyph_base + ((point - SCENE_FIRST_POINT) * SCENE_GLYPH_BYTES),
				.width = SCENE_GLYPH_WIDTH,
				.height = SCENE_GLYPH_HEIGHT,
				.lut_base = _text.lut_base
			};

			sprite.points[0] = (int16_vec2_t){ .x = (int16_t)x, .y = (int16_t)y };
			sprite.draw_mode.color_mode = VDP1_CMDT_CM_CLUT_16;
			sprite.draw_mode.end_code_disable = 1;
			draw_list_sprite_add(&sprite, (uint16_t)row[2]);
		}
		x += SCENE_GLYPH_WIDTH;
	}
}

// The list with room for SCENE_ROOM tables, and then a string of more: its tables and the calls refused.
static void
_full(void (*draw)(uint32_t index), volatile uint16_t *result)
{
	const draw_list_sprite_t sprite = {
		.form = DRAW_LIST_FORM_NORMAL,
		.char_base = _text.glyph_base,
		.width = SCENE_GLYPH_WIDTH,
		.height = SCENE_GLYPH_HEIGHT,
		.lut_base = _text.lut_base,
		.draw_mode = { .color_mode = VDP1_CMDT_CM_CLUT_16 }
	};

	draw_list_begin(NULL);
	// One of the capacity is the end's.
	while (draw_list_count_get() < (draw_list_capacity_get() - 1 - SCENE_ROOM)) {
		draw_list_sprite_add(&sprite, 0);
	}
	draw(SCENE_ROOM_TEXT);
	result[0] = draw_list_count_get();
	result[1] = draw_list_refused_get();
}

static void
_frame(void)
{
	volatile uint16_t * const results = (volatile uint16_t *)VDP2_VRAM_ADDR(0, SCENE_RESULT_VRAM);

	_full(_text_draw, &results[RESULT_FULL_TEXT]);
	_full(_sprites_draw, &results[RESULT_FULL_SPRITES]);

	draw_list_begin(NULL);
	draw_list_window_open(&_window);
	for (uint32_t i = 0; i < TEXT_COUNT; i++) {
		_text_draw(i);
	}
	const uint16_t refused = draw_list_refused_get();

	draw_list_window_open(&_window);
	for (uint32_t i = 0; i < TEXT_COUNT; i++) {
		_sprites_draw(i);
	}
	results[RESULT_REFUSED_TEXT] = refused;
	results[RESULT_REFUSED_SPRITES] = (uint16_t)(draw_list_refused_get() - refused);
	results[RESULT_GLYPHS] = VRAM_UNIT(_text.glyph_base);
	results[RESULT_LUT] = VRAM_UNIT(_text.lut_base);
	results[RESULT_MAGIC] = SCENE_RESULT_MAGIC;

	draw_list_submit();
}

void
main(void)
{
	vdp1_vram_partitions_set(SCENE_CMDT_COUNT, VDP1_VRAM_DEFAULT_TEXTURE_SIZE,
	    VDP1_VRAM_DEFAULT_GOURAUD_COUNT, VDP1_VRAM_DEFAULT_CLUT_COUNT);
	sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);
	draw_list_init();
	draw_list_mode_set(DRAW_LIST_MODE_REFUSE);

	_font_make();
	const bool loaded = text_vdp1_load(&_text, &_font, _palette, 0);
	assert(loaded);
	(void)loaded;
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
		_frame();
		vdp1_sync();
		vdp1_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}
