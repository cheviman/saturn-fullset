/**
 *    Name:         game2d_draw.c
 *    Description:  libgame2d's drawing on the PC (#27): each call checks its arguments as the Saturn's does
 *                  (libgame2d's shapes.c, text.c and sprite.c) and writes its line of the trace; nothing is drawn
 *    Version:      0.1.1
 *    Created:      21-12-2026
 *    Modified:     21-12-2026 (0.1.1: drawTriangle and drawQuad, #872)
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>

#include "host-internal.h"

// The command table's vertices hold -1024 to 1023 (ST-013-R3 6.7, p. 105).
#define VERTEX_MIN		(-1024)
#define VERTEX_MAX		1023
// satasset's bits a dot of a sheet (sprite4, sprite8, sprite16).
#define BPP_LUT			4
#define BPP_BANK		8
#define BPP_RGB			16
// The built-in font's glyphs, and its one advance.
#define BUILTIN_GLYPH_SIDE	8

// The colours drawText took in this frame, and the shares drawSpriteBlend did: the Saturn has GAME_TEXT_COLORS_MAX
// lookup tables for the first, and a ratio register for each of the second but one.
static Color _colors[GAME_TEXT_COLORS_MAX];
static uint32_t _colors_count;
static uint32_t _colors_frame;
static int _shares[GAME_BLEND_RATIOS - 1];
static uint32_t _shares_count;
static uint32_t _shares_frame;

// Stops on a colour the VDP1 wouldn't take as one, as the Saturn's (game2d-internal.h).
static void
_color_check(Color color)
{
	assert(((color & COLOR_OPAQUE) != 0) && "game2d: a colour without COLOR_OPAQUE (COLOR_RGB sets it)");
	(void)color;
}

// The box of width x height dots at (x, y), in screen dots, has a dot on the screen. The Saturn leaves out what hasn't
// before it checks its corners; the trace has its line all the same.
static bool
_visible(int x, int y, int width, int height)
{
	return (x < GAME_WIDTH) && (y < GAME_HEIGHT) && (x + width > 0) && (y + height > 0);
}

static int
_min(int a, int b)
{
	return (a < b) ? a : b;
}

static int
_max(int a, int b)
{
	return (a > b) ? a : b;
}

void
clearBackground(Color color)
{
	GAME2D_READY("clearBackground");
	_color_check(color);
	host_trace("clearBackground %04x", color);
}

void
clearBackgroundGradient(Color top, Color bottom)
{
	GAME2D_READY("clearBackgroundGradient");
	_color_check(top);
	_color_check(bottom);
	host_trace("clearBackgroundGradient %04x %04x", top, bottom);
}

void
beginCamera(Camera camera)
{
	assert(!__game2d.camera_on && "beginCamera: a camera is on already (endCamera first)");

	__game2d.camera = camera;
	__game2d.camera_on = true;
	host_trace("beginCamera %d %d", camera.x, camera.y);
}

void
endCamera(void)
{
	assert(__game2d.camera_on && "endCamera: beginCamera first");

	__game2d.camera.x = 0;
	__game2d.camera.y = 0;
	__game2d.camera_on = false;
	host_trace("endCamera");
}

void
drawRectangle(int x, int y, int width, int height, Color color)
{
	GAME2D_READY("drawRectangle");
	_color_check(color);
	assert((width >= 0) && (height >= 0) && "drawRectangle: a negative width or height");

	host_trace("drawRectangle %d %d %d %d %04x", x - __game2d.camera.x, y - __game2d.camera.y, width, height, color);
}

void
drawLine(int x0, int y0, int x1, int y1, Color color)
{
	GAME2D_READY("drawLine");
	_color_check(color);

	x0 -= __game2d.camera.x;
	y0 -= __game2d.camera.y;
	x1 -= __game2d.camera.x;
	y1 -= __game2d.camera.y;

	const int left = _min(x0, x1);
	const int top = _min(y0, y1);
	const int right = _max(x0, x1);
	const int bottom = _max(y0, y1);

	assert((!_visible(left, top, right - left + 1, bottom - top + 1) ||
	    ((left >= VERTEX_MIN) && (right <= VERTEX_MAX) && (top >= VERTEX_MIN) && (bottom <= VERTEX_MAX))) &&
	    "drawLine: an end outside -1024..1023 of the screen");
	host_trace("drawLine %d %d %d %d %04x", x0, y0, x1, y1, color);
}

// drawTriangle's and drawQuad's corners, as shapes.c's _polygon_add checks them.
static void
_polygon_check(const int *corners, int count)
{
	int left = corners[0] - __game2d.camera.x;
	int top = corners[1] - __game2d.camera.y;
	int right = left;
	int bottom = top;

	for (int i = 1; i < count; i++) {
		const int x = corners[2 * i] - __game2d.camera.x;
		const int y = corners[(2 * i) + 1] - __game2d.camera.y;

		left = _min(left, x);
		top = _min(top, y);
		right = _max(right, x);
		bottom = _max(bottom, y);
	}

	assert((!_visible(left, top, right - left + 1, bottom - top + 1) ||
	    ((left >= VERTEX_MIN) && (right <= VERTEX_MAX) && (top >= VERTEX_MIN) && (bottom <= VERTEX_MAX))) &&
	    "drawTriangle, drawQuad: a corner outside -1024..1023 of the screen");
}

void
drawTriangle(int x0, int y0, int x1, int y1, int x2, int y2, Color color)
{
	GAME2D_READY("drawTriangle");
	_color_check(color);

	const int corners[] = { x0, y0, x1, y1, x2, y2 };

	_polygon_check(corners, 3);
	host_trace("drawTriangle %d %d %d %d %d %d %04x", x0 - __game2d.camera.x, y0 - __game2d.camera.y,
	    x1 - __game2d.camera.x, y1 - __game2d.camera.y, x2 - __game2d.camera.x, y2 - __game2d.camera.y, color);
}

void
drawQuad(int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3, Color color)
{
	GAME2D_READY("drawQuad");
	_color_check(color);

	const int corners[] = { x0, y0, x1, y1, x2, y2, x3, y3 };

	_polygon_check(corners, 4);
	host_trace("drawQuad %d %d %d %d %d %d %d %d %04x", x0 - __game2d.camera.x, y0 - __game2d.camera.y,
	    x1 - __game2d.camera.x, y1 - __game2d.camera.y, x2 - __game2d.camera.x, y2 - __game2d.camera.y,
	    x3 - __game2d.camera.x, y3 - __game2d.camera.y, color);
}

void
drawCircle(int x, int y, int radius, Color color)
{
	GAME2D_READY("drawCircle");
	_color_check(color);
	assert((radius >= 0) && (radius <= GAME_RADIUS_MAX) && "drawCircle: a radius outside 0..GAME_RADIUS_MAX");

	host_trace("drawCircle %d %d %d %04x", x - __game2d.camera.x, y - __game2d.camera.y, radius, color);
}

void
drawText(const char *text, int x, int y, Color color)
{
	uint32_t i = 0;

	GAME2D_READY("drawText");
	assert((text != NULL) && "drawText: no text");
	_color_check(color);

	if (_colors_frame != __game2d.frame) {
		_colors_frame = __game2d.frame;
		_colors_count = 0;
	}
	while ((i < _colors_count) && (_colors[i] != color)) {
		i++;
	}
	if (i == _colors_count) {
		assert((_colors_count < GAME_TEXT_COLORS_MAX) && "drawText: more than GAME_TEXT_COLORS_MAX colours in a frame");
		_colors[_colors_count] = color;
		_colors_count++;
	}
	host_trace("drawText \"%s\" %d %d %04x", text, x - __game2d.camera.x, y - __game2d.camera.y, color);
}

int
measureText(const char *text)
{
	int width = 0;
	int line = 0;

	GAME2D_READY("measureText");
	assert((text != NULL) && "measureText: no text");

	// The widest line, a glyph a character: one the font lacks draws its '?', as wide. A character past ASCII is one
	// for its bytes, so UTF-8's continuation bytes (80H to BFH) add nothing.
	//? The Saturn's decoder (liblayer2d's text.c) gives a byte of a malformed sequence a glyph of its own; here a lone
	//? continuation byte has none.
	for (; *text != '\0'; text++) {
		const unsigned char byte = (unsigned char)*text;

		if (byte == '\n') {
			line = 0;
		} else if ((byte & 0xC0) != 0x80) {
			line += BUILTIN_GLYPH_SIDE;
			width = _max(width, line);
		}
	}
	return width;
}

Font
loadFont(const struct text_font *font, const uint16_t *palette, int spacing)
{
	GAME2D_READY("loadFont");
	assert((font != NULL) && (palette != NULL) && "loadFont: no font or palette");
	assert((spacing >= 0) && (spacing <= UINT8_MAX) && "loadFont: a spacing outside 0..255");

	const Font loaded = { .font = font, .glyphs = host_load(), .colors = 0, .spacing = (uint8_t)spacing };

	(void)palette;
	host_trace("loadFont %u spacing %d", (unsigned int)loaded.glyphs, spacing);
	return loaded;
}

// The host draws no glyph, so it doesn't count the different ones a frame draws against characters.
Font
loadFontCache(const struct text_font *font, const uint16_t *palette, int spacing, int characters)
{
	GAME2D_READY("loadFontCache");
	assert((font != NULL) && (palette != NULL) && "loadFontCache: no font or palette");
	assert((spacing >= 0) && (spacing <= UINT8_MAX) && "loadFontCache: a spacing outside 0..255");
	assert((characters > 0) && (characters <= UINT16_MAX) && "loadFontCache: characters outside 1..65535");

	const Font loaded = { .font = font, .glyphs = host_load(), .colors = 0, .spacing = (uint8_t)spacing };

	(void)palette;
	host_trace("loadFontCache %u spacing %d characters %d", (unsigned int)loaded.glyphs, spacing, characters);
	return loaded;
}

void
unloadFont(Font font)
{
	assert((font.glyphs != 0) && "unloadFont: not a loaded font");
	host_trace("unloadFont %u", (unsigned int)font.glyphs);
}

bool
drawTextFont(Font font, const char *text, int x, int y)
{
	GAME2D_READY("drawTextFont");
	assert((font.font != NULL) && (text != NULL) && "drawTextFont: no font or text");

	host_trace("drawTextFont %u \"%s\" %d %d", (unsigned int)font.glyphs, text, x - __game2d.camera.x,
	    y - __game2d.camera.y);
	return true;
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

	//? The Saturn stops when VDP1 VRAM or the 256-colour palettes run out; neither is counted here.
	const Sprite sprite = {
		.chars = host_load(),
		.palette = 0,
		.frameSize = asset->frameSize,
		.width = (short)asset->frameWidth,
		.height = (short)asset->frameHeight,
		.frames = (short)asset->frames,
		.bpp = (short)asset->bpp
	};

	host_trace("loadSprite %u: %d frames of %d x %d at %d bits", (unsigned int)sprite.chars, sprite.frames, sprite.width,
	    sprite.height, sprite.bpp);
	return sprite;
}

void
unloadSprite(Sprite sprite)
{
	GAME2D_READY("unloadSprite");
	assert((sprite.chars != 0) && "unloadSprite: not a loaded sprite");
	host_trace("unloadSprite %u", (unsigned int)sprite.chars);
}

static void
_sprite_check(const Sprite *sprite, int frame)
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
	_sprite_check(&sprite, frame);

	host_trace("drawSpriteFrame %u %d %d %d %d", (unsigned int)sprite.chars, frame, x - __game2d.camera.x,
	    y - __game2d.camera.y, (int)flip);
}

void
drawSpriteScaled(Sprite sprite, int frame, int x, int y, int width, int height, Flip flip)
{
	GAME2D_READY("drawSpriteScaled");
	_sprite_check(&sprite, frame);
	assert((width >= 0) && (height >= 0) && "drawSpriteScaled: a negative width or height");

	x -= __game2d.camera.x;
	y -= __game2d.camera.y;
	assert(((width == 0) || (height == 0) || !_visible(x, y, width, height) || ((x >= VERTEX_MIN) && (y >= VERTEX_MIN) &&
	    (x + width - 1 <= VERTEX_MAX) && (y + height - 1 <= VERTEX_MAX))) &&
	    "drawSpriteScaled: a corner outside -1024..1023 of the screen");
	host_trace("drawSpriteScaled %u %d %d %d %d %d %d", (unsigned int)sprite.chars, frame, x, y, width, height,
	    (int)flip);
}

void
drawSpriteRotated(Sprite sprite, int frame, int x, int y, int angle, int scale, Flip flip)
{
	GAME2D_READY("drawSpriteRotated");
	_sprite_check(&sprite, frame);
	assert((scale > 0) && "drawSpriteRotated: a scale of 0 or less");

	host_trace("drawSpriteRotated %u %d %d %d %d %d %d", (unsigned int)sprite.chars, frame, x - __game2d.camera.x,
	    y - __game2d.camera.y, angle, scale, (int)flip);
}

void
drawSpriteBlend(Sprite sprite, int frame, int x, int y, int share, Flip flip)
{
	uint32_t i = 0;

	GAME2D_READY("drawSpriteBlend");
	_sprite_check(&sprite, frame);
	assert((sprite.bpp == BPP_BANK) &&
	    "drawSpriteBlend: a sheet of 256 colours (sprite8): RGB dots carry no priority or ratio bits (ST-058-R2 Figure 9.2)");
	assert((share >= 0) && (share < GAME_BLEND_NONE) && "drawSpriteBlend: a share past 0..31");

	x -= __game2d.camera.x;
	y -= __game2d.camera.y;
	if (_visible(x, y, sprite.width, sprite.height)) {
		if (_shares_frame != __game2d.frame) {
			_shares_frame = __game2d.frame;
			_shares_count = 0;
		}
		while ((i < _shares_count) && (_shares[i] != share)) {
			i++;
		}
		if (i == _shares_count) {
			assert((_shares_count < (GAME_BLEND_RATIOS - 1)) &&
			    "drawSpriteBlend: more than 7 shares in a frame (CCRSA to CCRSD)");
			_shares[_shares_count] = share;
			_shares_count++;
		}
	}
	host_trace("drawSpriteBlend %u %d %d %d %d %d", (unsigned int)sprite.chars, frame, x, y, share, (int)flip);
}
