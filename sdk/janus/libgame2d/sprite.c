/**
 *    Name:         sprite.c
 *    Description:  libgame2d's sprites (#46): satasset's sprite sheets placed in VDP1 VRAM and drawn a frame at a
 *                  time, at their size, scaled, or turned and scaled.
 *    Version:      0.4.1
 *    Created:      30-11-2026
 *    Modified:     21-12-2026 (0.4.1: a sprite's fields set once, its colour bank without its format, and a turned
 *                  one's corners worked out once, #929);
 *                  12-12-2026 (#721: drawSpriteBlend; #719: drawSpriteRotated; 02-12: #352 the sheet copied in one go)
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP1 User's Manual (ST-013-R3).
 */

#include <stddef.h>
#include <string.h>

#include <dbgio.h>
#include <vdp.h>
#include <vdp1/corners.h>

#include "../liblayer2d/sprite_turn.h"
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

// GAME_SCALE_ONE is 256 and fix16_t's one 65536, 16 fraction bits (gamemath/fix16.h): a scale times this is its
// fix16_t.
#define SCALE_FIX16_SHIFT	8
#define FIX16_ONE_RAW		0x10000
static_assert((GAME_SCALE_ONE << SCALE_FIX16_SHIFT) == FIX16_ONE_RAW, "GAME_SCALE_ONE in fix16_t");
static_assert(GAME_TURN == (UINT16_MAX + 1), "GAME_TURN is angle_t's turn");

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
	assert((sprite_format_colour(&__game2d.format, 0, 0, (uint16_t)(slot << BANK_SHIFT), false) ==
	    (slot << BANK_SHIFT)) && "loadSprite: a palette whose word isn't its dot colour");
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
	// satasset pads every frame to CHAR_ALIGN (#352), so the sheet is copied as it is and each frame starts where
	// the draw list takes it. A sheet whose frames aren't (one made by hand) stops on the draw list's assert when a
	// frame off the boundary is drawn.
	const uint32_t size = asset->frames * asset->frameSize;
	void * const chars = sprite_vram_alloc(SPRITE_VRAM_CHAR, size, NULL);

	assert((chars != NULL) && "loadSprite: no VDP1 VRAM for the sheet");
	sprite.chars = (uint32_t)(uintptr_t)chars;
	sprite.palette = 0;
	sprite.frameSize = asset->frameSize;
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
	__game2d_load(sprite.chars, asset->data, size);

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
// drawSpriteBlend's (#721): the shares this frame gave a ratio register, register r + 1 holding _shares[r] (register
// 0, the sprites' level's ratio, is never in the colour calculation), and the frame they are for.
static uint8_t _shares[GAME_BLEND_RATIOS - 1];
static uint8_t _shares_count;
static uint32_t _shares_frame;
static bool _blend_on;
// A share is the VDP2's ratio n read the other way: top : second = (31 - n) : (n + 1) (ST-058-R2 pp. 243-244).
#define BLEND_RATIO_TOP		31

// CMDPMOD of a sheet's table (6.3, p. 82): the end codes off (ECD, bit 7) and its colour mode (bits 5 to 3).
#define SPRITE_MODE(color_mode)	((uint16_t)(0x0080 | ((color_mode) << 3)))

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

	// Every field the caller's form reads is set once, here or by the caller, and the others aren't (#929): a zoom
	// point, a Gouraud table and the points a form leaves out are read by no table this makes.
	out->char_base = sprite->chars + ((uint32_t)frame * sprite->frameSize);
	out->width = (uint16_t)sprite->width;
	out->height = (uint16_t)sprite->height;
	out->flip = flips[flip];
	// Dot 0 is the transparent code and the last code a colour, as satasset writes them, so the end codes are off
	// (docs/decisions.md, #129).
	switch (sprite->bpp) {
	case BPP_LUT:
		out->draw_mode.raw = SPRITE_MODE(VDP1_CMDT_CM_CLUT_16);
		out->color_bank = 0;
		out->lut_base = sprite->palette;
		break;
	case BPP_BANK:
		out->draw_mode.raw = SPRITE_MODE(VDP1_CMDT_CM_CB_256);
		// Priority level 0, ratio register 0 and no shadow, whose bits are 0: the dot colour is the word
		// (sprite_format_colour, which loadSprite asked once).
		out->color_bank = (uint16_t)(sprite->palette << BANK_SHIFT);
		break;
	default:
		out->draw_mode.raw = SPRITE_MODE(VDP1_CMDT_CM_RGB_32768);
		out->color_bank = 0;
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

void
drawSpriteRotated(Sprite sprite, int frame, int x, int y, int angle, int scale, Flip flip)
{
	GAME2D_READY("drawSpriteRotated");
	_check(&sprite, frame);
	assert((scale > 0) && "drawSpriteRotated: a scale of 0 or less");

	x -= __game2d.camera.x;
	y -= __game2d.camera.y;

	draw_list_sprite_t out;
	const sprite_turn_t turn = {
		.position = { .x = (int16_t)x, .y = (int16_t)y },
		.zoom_point = VDP1_CMDT_ZOOM_POINT_CENTER,
		.scale_x = (fix16_t)(scale << SCALE_FIX16_SHIFT),
		.scale_y = (fix16_t)(scale << SCALE_FIX16_SHIFT),
		// Modulo a turn: angle_t is the turn's 16 bits.
		.angle = (angle_t)(unsigned int)angle,
		.rule = 0
	};
	int16_vec2_t corners[VDP1_CORNERS_COUNT];

	sprite_turn_corners(&turn, (uint16_t)sprite.width, (uint16_t)sprite.height, corners);

	// The turned box's bounds: nothing is added when none of it is on the screen, as the other calls.
	int left = corners[0].x;
	int right = corners[0].x;
	int top = corners[0].y;
	int bottom = corners[0].y;

	for (uint32_t i = 1; i < VDP1_CORNERS_COUNT; i++) {
		left = (corners[i].x < left) ? corners[i].x : left;
		right = (corners[i].x > right) ? corners[i].x : right;
		top = (corners[i].y < top) ? corners[i].y : top;
		bottom = (corners[i].y > bottom) ? corners[i].y : bottom;
	}
	if (!__game2d_visible(left, top, right - left + 1, bottom - top + 1)) {
		return;
	}

	// The table sprite_turn_add makes, with the corners there are: it would turn them again (#929).
	_sprite_set(&out, &sprite, frame, flip);
	out.form = DRAW_LIST_FORM_DISTORTED;
	memcpy(out.points, corners, sizeof(out.points));
	draw_list_sprite_add(&out, GAME_DEPTH);
}

// The ratio register of a share this frame: the one it has, or the next, its ratio in Janus's VDP2 register shadow.
static uint8_t
_share_register(int share)
{
	if (_shares_frame != __game2d.frame) {
		_shares_frame = __game2d.frame;
		_shares_count = 0;
	}
	for (uint8_t r = 0; r < _shares_count; r++) {
		if (_shares[r] == share) {
			return (uint8_t)(r + 1);
		}
	}
	assert((_shares_count < (GAME_BLEND_RATIOS - 1)) && "drawSpriteBlend: more than 7 shares in a frame (CCRSA to CCRSD)");
	_shares[_shares_count] = (uint8_t)share;
	_shares_count++;
	vdp2_sprite_cc_ratio_set(_shares_count, (uint8_t)(BLEND_RATIO_TOP - share));
	return _shares_count;
}

void
drawSpriteBlend(Sprite sprite, int frame, int x, int y, int share, Flip flip)
{
	GAME2D_READY("drawSpriteBlend");
	_check(&sprite, frame);
	assert((sprite.bpp == BPP_BANK) &&
	    "drawSpriteBlend: a sheet of 256 colours (sprite8): RGB dots carry no priority or ratio bits (ST-058-R2 Figure 9.2)");
	assert((share >= 0) && (share < GAME_BLEND_NONE) && "drawSpriteBlend: a share past 0..31");

	x -= __game2d.camera.x;
	y -= __game2d.camera.y;
	if (!__game2d_visible(x, y, sprite.width, sprite.height)) {
		return;
	}
	if (!_blend_on) {
		// The sprites' colour calculation, by the top image's ratio (CCCTL SPCCEN, CCRTMD 0, p. 240): the condition
		// (__game2d_blend_priority_set) keeps it to drawSpriteBlend's level.
		vdp2_scrn_cc_mode_set(VDP2_SCRN_CC_RATIO_TOP);
		vdp2_scrn_cc_set(VDP2_SCRN_SPRITE);
		_blend_on = true;
	}

	draw_list_sprite_t out;

	_sprite_set(&out, &sprite, frame, flip);
	out.color_bank = sprite_format_colour(&__game2d.format, SPRITE_LEVEL_BLEND, _share_register(share),
	    (uint16_t)(sprite.palette << BANK_SHIFT), false);
	out.form = DRAW_LIST_FORM_NORMAL;
	out.points[0].x = (int16_t)x;
	out.points[0].y = (int16_t)y;
	draw_list_sprite_add(&out, GAME_DEPTH);
}
