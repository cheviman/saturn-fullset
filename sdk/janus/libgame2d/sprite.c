/**
 *    Name:         sprite.c
 *    Description:  libgame2d's sprites (#46): satasset's sprite sheets placed in VDP1 VRAM and drawn a frame at a
 *                  time, at their size or scaled.
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     01-12-2026 (#406: the palette on dbgio's colours)
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP1 User's Manual (ST-013-R3).
 */

#include <stddef.h>
#include <string.h>

#include <dbgio.h>
#include <vdp.h>

#include "../liblayer2d/sprite_vram.h"

#include "game2d-internal.h"

// satasset's bits a dot (sprite4, sprite8, sprite16), and the colour mode each is drawn in (6.3, p. 89): 16 colours
// through a lookup table of RGB words, 256 of a colour bank, and RGB dots.
#define BPP_LUT			4
#define BPP_BANK		8
#define BPP_RGB			16

// Where a character starts (6.5, p. 103: CMDSRCA's low 2 bits are 0), which draw_list_sprite_add asks for.
#define CHAR_ALIGN		0x20

// A 256-colour bank's number counts in 256 of the dot's codes (6.4, p. 99: the bank's low 8 bits are 0).
#define BANK_SHIFT		8

// The vertices hold -1024 to 1023 (6.7, p. 105).
#define VERTEX_MIN		(-1024)
#define VERTEX_MAX		1023

static bool _palette_used[GAME_SPRITE_PALETTES_MAX];

// The slot whose palette takes dbgio's colours (game2d-internal.h).
#define DBGIO_SLOT		((CRAM_DBGIO_FIRST - CRAM_SPRITES_FIRST) / GAME_SPRITE_PALETTE_SIZE)
static_assert((CRAM_DBGIO_FIRST - CRAM_SPRITES_FIRST + CRAM_DBGIO_COUNT) <=
    ((DBGIO_SLOT + 1) * GAME_SPRITE_PALETTE_SIZE), "dbgio's colours in one slot");

// A 256-colour palette's place among the sprites' colour RAM, written now: the CPU reaches colour RAM at any time,
// in words (ST-058-R2, 1.2, p. 3), and a palette not in use is on no screen.
static uint32_t
_palette_load(const uint16_t *palette)
{
	uint32_t slot = 0;

	while ((slot < GAME_SPRITE_PALETTES_MAX) && _palette_used[slot]) {
		slot++;
	}
	assert((slot < GAME_SPRITE_PALETTES_MAX) &&
	    "loadSprite: more than GAME_SPRITE_PALETTES_MAX sprites of 256 colours");
	// While dbgio's text is on the VDP2 (the meter's), its colours and the palette's last 16 would be one: each
	// would draw in the other's (#406). endFrame stops the other order, dbgio started after the palette.
	assert(((slot != DBGIO_SLOT) || !dbgio_vdp2_default_started()) &&
	    "loadSprite: a fourth palette of 256 colours, whose entries 2032 to 2047 are dbgio's colours (the meter's text)");
	_palette_used[slot] = true;
	if (slot == DBGIO_SLOT) {
		__game2d.dbgio_colors = true;
	}

	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(CRAM_SPRITES_FIRST +
	    (slot * GAME_SPRITE_PALETTE_SIZE));

	for (uint32_t i = 0; i < GAME_SPRITE_PALETTE_SIZE; i++) {
		cram[i] = palette[i];
	}
	return slot;
}

Sprite
loadSprite(const SpriteAsset *asset)
{
	GAME2D_READY("loadSprite");
	assert((asset != NULL) && (asset->data != NULL) && "loadSprite: no sheet");
	assert(((asset->bpp == BPP_LUT) || (asset->bpp == BPP_BANK) || (asset->bpp == BPP_RGB)) &&
	    "loadSprite: a sheet of 4, 8 or 16 bits a dot");
	assert(((asset->bpp == BPP_RGB) || (asset->palette != NULL)) && "loadSprite: a sheet with no palette");
	assert((asset->frames > 0) && "loadSprite: a sheet with no frames");

	Sprite sprite;
	//? satasset pads a frame to 8 bytes and the draw list wants it on 20H (#352), so each one goes to the next
	//? boundary. A sheet whose frames are whole boundaries is copied in one go.
	const uint32_t stride = (asset->frameSize + CHAR_ALIGN - 1) & ~(uint32_t)(CHAR_ALIGN - 1);
	const uint32_t size = asset->frames * stride;
	void * const chars = sprite_vram_alloc(SPRITE_VRAM_CHAR, size, NULL);

	assert((chars != NULL) && "loadSprite: no VDP1 VRAM for the sheet");
	sprite.chars = (uint32_t)(uintptr_t)chars;
	sprite.palette = 0;
	sprite.frameSize = stride;
	sprite.width = (short)asset->frameWidth;
	sprite.height = (short)asset->frameHeight;
	sprite.frames = (short)asset->frames;
	sprite.bpp = (short)asset->bpp;

	if (asset->bpp == BPP_LUT) {
		void * const lut = sprite_vram_alloc(SPRITE_VRAM_LUT, SPRITE_VRAM_LUT_SIZE, NULL);

		assert((lut != NULL) && "loadSprite: no VDP1 VRAM for the colours");
		sprite.palette = (uint32_t)(uintptr_t)lut;
		__game2d_load(sprite.palette, asset->palette, SPRITE_VRAM_LUT_SIZE);
	} else if (asset->bpp == BPP_BANK) {
		sprite.palette = _palette_load(asset->palette);
	}
	if (stride == asset->frameSize) {
		__game2d_load(sprite.chars, asset->data, size);
	} else {
		for (uint32_t i = 0; i < asset->frames; i++) {
			__game2d_load(sprite.chars + (i * stride),
			    (const uint8_t *)asset->data + (i * asset->frameSize), asset->frameSize);
		}
	}

	return sprite;
}

void
unloadSprite(Sprite sprite)
{
	GAME2D_READY("unloadSprite");

	const int chars = sprite_vram_free(SPRITE_VRAM_CHAR, (void *)(uintptr_t)sprite.chars);

	assert((chars == 0) && "unloadSprite: not a loaded sprite");
	(void)chars;

	if (sprite.bpp == BPP_LUT) {
		sprite_vram_free(SPRITE_VRAM_LUT, (void *)(uintptr_t)sprite.palette);
	} else if (sprite.bpp == BPP_BANK) {
		_palette_used[sprite.palette] = false;
		if (sprite.palette == DBGIO_SLOT) {
			__game2d.dbgio_colors = false;
		}
	}
}

// A frame's table but for its place.
static void
_sprite_set(draw_list_sprite_t *out, const Sprite *sprite, int frame, Flip flip)
{
	static const vdp1_cmdt_char_flip_t flips[] = {
		[FLIP_NONE] = VDP1_CMDT_CHAR_FLIP_NONE,
		[FLIP_HORIZONTAL] = VDP1_CMDT_CHAR_FLIP_H,
		[FLIP_VERTICAL] = VDP1_CMDT_CHAR_FLIP_V,
		[FLIP_BOTH] = VDP1_CMDT_CHAR_FLIP_HV
	};

	assert(((unsigned int)flip <= FLIP_BOTH) && "game2d: a flip that isn't one");

	memset(out, 0, sizeof(*out));
	out->char_base = sprite->chars + ((uint32_t)frame * sprite->frameSize);
	out->width = (uint16_t)sprite->width;
	out->height = (uint16_t)sprite->height;
	out->flip = flips[flip];
	// Dot 0 is the transparent code and the last code a colour, as satasset writes them, so the end codes are off
	// (docs/decisions.md, #129).
	out->draw_mode.end_code_disable = true;

	switch (sprite->bpp) {
	case BPP_LUT:
		out->draw_mode.color_mode = VDP1_CMDT_CM_CLUT_16;
		out->lut_base = sprite->palette;
		break;
	case BPP_BANK:
		out->draw_mode.color_mode = VDP1_CMDT_CM_CB_256;
		out->color_bank = sprite_format_colour(&__game2d.format, 0, 0,
		    (uint16_t)(sprite->palette << BANK_SHIFT), false);
		break;
	default:
		out->draw_mode.color_mode = VDP1_CMDT_CM_RGB_32768;
		break;
	}
}

static void
_check(const Sprite *sprite, int frame)
{
	assert((sprite->chars != 0) && "game2d: a sprite that isn't loaded (loadSprite)");
	assert((frame >= 0) && (frame < sprite->frames) && "game2d: a frame the sprite doesn't have");
	(void)sprite;
	(void)frame;
}

void
drawSprite(Sprite sprite, int x, int y)
{
	drawSpriteFrame(sprite, 0, x, y, FLIP_NONE);
}

void
drawSpriteFrame(Sprite sprite, int frame, int x, int y, Flip flip)
{
	GAME2D_READY("drawSprite");
	_check(&sprite, frame);

	x -= __game2d.camera.x;
	y -= __game2d.camera.y;
	if (!__game2d_visible(x, y, sprite.width, sprite.height)) {
		return;
	}

	draw_list_sprite_t out;

	_sprite_set(&out, &sprite, frame, flip);
	out.form = DRAW_LIST_FORM_NORMAL;
	out.points[0].x = (int16_t)x;
	out.points[0].y = (int16_t)y;
	draw_list_sprite_add(&out, GAME_DEPTH);
}

void
drawSpriteScaled(Sprite sprite, int frame, int x, int y, int width, int height, Flip flip)
{
	GAME2D_READY("drawSpriteScaled");
	_check(&sprite, frame);
	assert((width >= 0) && (height >= 0) && "drawSpriteScaled: a negative width or height");

	x -= __game2d.camera.x;
	y -= __game2d.camera.y;
	if ((width == 0) || (height == 0) || !__game2d_visible(x, y, width, height)) {
		return;
	}

	// Cut where the range ends, its scale would change.
	assert((x >= VERTEX_MIN) && (y >= VERTEX_MIN) && (x + width - 1 <= VERTEX_MAX) &&
	    (y + height - 1 <= VERTEX_MAX) && "drawSpriteScaled: a corner outside -1024..1023 of the screen");

	draw_list_sprite_t out;

	_sprite_set(&out, &sprite, frame, flip);
	// The corners are dots of the sprite (7.5, p. 120).
	out.form = DRAW_LIST_FORM_SCALED_CORNERS;
	out.points[0].x = (int16_t)x;
	out.points[0].y = (int16_t)y;
	out.points[1].x = (int16_t)(x + width - 1);
	out.points[1].y = (int16_t)(y + height - 1);
	draw_list_sprite_add(&out, GAME_DEPTH);
}
