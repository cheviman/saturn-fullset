/**
 *    Name:         pixel.h
 *    Description:  The word a picture's pixel becomes, shared by satasset's picture formats (satasset.c) and
 *                  the textures of its models (model.c, #140), so a pixel is the same word in both.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_PIXEL_H
#define SATASSET_PIXEL_H

#include <stdint.h>

// Alpha from here up is opaque; below it the pixel is the transparent code.
#define ALPHA_OPAQUE 128
// With the VDP's RGB colour mode a word with bit 15 clear is transparent; an opaque pixel sets it.
#define RGB1555_TRANS 0x0000
#define RGB1555_ALPHA 0x8000
// Janus's rgb1555 layout from bit 14 down: blue, green, red, five bits each.
#define RGB1555_BLUE_SHIFT 10
#define RGB1555_GREEN_SHIFT 5
#define RGB1555_RED_SHIFT 0
#define RGB1555_BLUE_MASK 0x7C00
#define RGB1555_GREEN_MASK 0x03E0
#define RGB1555_RED_MASK 0x001F
// 8 bits a channel in, 5 out.
#define CHANNEL_DROP 3
// stb_image hands back RGBA: four bytes a pixel.
#define RGBA_CHANNELS 4

// The one word a pixel becomes: the transparent code, or the opaque RGB1555 the VDP draws. rgb555 writes it
// as the pixel, the palette formats use it to tell colours apart and a model's texture is cut from it.
static inline uint16_t
rgb1555_word(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
	if (a < ALPHA_OPAQUE) {
		return RGB1555_TRANS;
	}
	return (uint16_t)(RGB1555_ALPHA |
		(((b >> CHANNEL_DROP) << RGB1555_BLUE_SHIFT) & RGB1555_BLUE_MASK) |
		(((g >> CHANNEL_DROP) << RGB1555_GREEN_SHIFT) & RGB1555_GREEN_MASK) |
		(((r >> CHANNEL_DROP) << RGB1555_RED_SHIFT) & RGB1555_RED_MASK));
}

#endif
