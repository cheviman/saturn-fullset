/**
 *    Name:         sprite_format.h
 *    Description:  Sprites over planes (#126): the sprite type the VDP2 reads the VDP1's frame buffer by, picked
 *                  from what the program asks (priority levels, palette colours, colour calculation ratios,
 *                  shadow, 8-bit dots, RGB beside palette), the priority numbers of its priority registers, the
 *                  sprites' palettes placed in colour RAM with the sprite colour RAM offset, and each sprite's
 *                  colour word (CMDCOLR) with its priority, ratio and shadow bits where the type puts them. What
 *                  no type can carry stops with an assert that names it.
 *    Version:      0.1.1
 *    Created:      26-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2), chapter 9 (pp. 199-210) and chapter 14 (pp. 255-259);
 *    each names its page or figure. Three priority levels and 16-colour palettes, one sprite at the middle level:
 *
 *        static const sprite_format_request_t want = { .priorities = 3, .colours = 16 };
 *        static const uint8_t numbers[] = { 2, 4, 6 };
 *        sprite_format_t format;
 *        sprite_format_set(&format, &want, numbers, NULL, 0, 512);
 *        sprite.color_bank = sprite_format_colour(&format, 1, 0, 3 << 4, false);
 *
 *    The type (SPCTL SPTYPE, Figure 9.1, pp. 200-202): the first of 0 to 7 (16-bit dots) or 8 to F (8-bit dots)
 *    whose priority bits hold the priority levels, whose colour calculation bits hold the ratios, whose dot colour
 *    data holds the palette colours, and that has a shadow bit when one is asked; with RGB beside palette (SPCTL
 *    SPCLMD 1, p. 207) the type's top bit is read as 0 for a palette dot (Figure 9.2, p. 203), so it can't be one
 *    of the bits asked for, and 8-bit dots can't take RGB ("Do not designate a 1 when sprite data are 8-bit
 *    pixels", p. 207). Types C to F share their priority and ratio bits with the colour RAM address (SP, SC,
 *    Figure 9.1): the layer picks them only when nothing else fits.
 */

#ifndef _LAYER2D_SPRITE_FORMAT_H_
#define _LAYER2D_SPRITE_FORMAT_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

// Eight priority registers (S0PRIN to S7PRIN, PRISA to PRISD, p. 209) and eight colour calculation ratio
// registers (CCRSA to CCRSD, p. 210).
#define SPRITE_FORMAT_LEVELS	8

typedef struct sprite_format_request {
	// The priority levels the sprites need: 1 to 8.
	uint8_t priorities;
	// The colours of a sprite's palette dot: 16, 64, 128, 256, 512, 1024 or 2048 (the dot colour data's bits).
	uint16_t colours;
	// The colour calculation ratios the sprites need: 1 to 8 (vdp2_sprite_cc_ratio_set sets the ratios themselves, #69).
	uint8_t ratios;
	// A shadow or sprite window bit a dot (SD, types 2 to 7).
	bool shadow;
	// 8-bit dots: the VDP1's 8-bit frame buffer (types 8 to F).
	bool byte_dots;
	// RGB dots beside palette ones (SPCLMD 1).
	bool rgb;
} sprite_format_request_t;

typedef struct sprite_format {
	// SPCTL's sprite type, 0 to 15.
	uint8_t type;
	// Each field's bits and lowest bit in the frame buffer's word (Figure 9.1): priority, colour calculation ratio,
	// shadow and dot colour.
	uint8_t pr_bits;
	uint8_t pr_shift;
	uint8_t cc_bits;
	uint8_t cc_shift;
	bool sd;
	uint8_t sd_shift;
	uint8_t dc_bits;
	bool rgb;
	// The sprites' colour RAM region's first entry (CRAOFB SPCAOS, p. 217).
	uint16_t cram_region;
} sprite_format_t;

// Picks the type, writes SPCTL's type and colour mode (its colour calculation and window bits as they are), the
// priority numbers numbers[0 .. priorities - 1] into S0PRIN up (1 to 7; 0 hides the sprites of that level, p.
// 224), and the sprites' palettes palettes[0 .. palette_words - 1] into colour RAM from cram_region, a multiple of
// 256, which CRAOFB's SPCAOS points at. The registers reach the VDP2 at the next vdp2_sync. A request no type
// carries stops with an assert naming what it lacks. Janus's vdp1_env_set writes SPCTL's type too: this goes after
// it.
extern void sprite_format_set(sprite_format_t *format, const sprite_format_request_t *request,
    const uint8_t *numbers, const uint16_t *palettes, uint16_t palette_words, uint16_t cram_region);

// sprite_format_set with the type given instead of picked (a program, or a test, that wants a given type): it
// must hold what the request asks.
extern void sprite_format_force(sprite_format_t *format, const sprite_format_request_t *request, uint8_t type,
    const uint8_t *numbers, const uint16_t *palettes, uint16_t palette_words, uint16_t cram_region);

// A sprite's colour word: its colour bank (CMDCOLR, VDP1 manual) with the priority level, ratio and shadow bits put
// where the type has them, dot_colour the dot colour data's part (in a colour bank mode, the bank with its low bits
// 0, where the character's dots go). A level, ratio or colour past what the type holds stops with an assert.
extern uint16_t sprite_format_colour(const sprite_format_t *format, uint8_t priority, uint8_t ratio,
    uint16_t dot_colour, bool shadow);

// The normal shadow's dot colour data (Figure 14.3, p. 257): every bit of the type's dot colour data 1 but the
// lowest (types C to F: all eight bits, the shared ones too). A sprite dot of that code halves what is under it in the screens SDCTL names.
extern uint16_t sprite_format_normal_shadow(const sprite_format_t *format);

__END_DECLS

#endif /* !_LAYER2D_SPRITE_FORMAT_H_ */
