/**
 *    Name:         sprite_format.h
 *    Description:  Sprites over planes (#126): the sprite type the VDP2 reads the VDP1's frame buffer by, picked
 *                  from what the program asks (priority levels, palette colours, colour calculation ratios,
 *                  shadow, 8-bit dots, RGB beside palette), the priority numbers of its priority registers, the
 *                  sprites' palettes placed in colour RAM with the sprite colour RAM offset, and each sprite's
 *                  colour word (CMDCOLR) with its priority, ratio and shadow bits where the type puts them, and the
 *                  shadows of chapter 14 (#307): the normal shadow, the MSB's sprite shadow and transparent shadow,
 *                  and the screens SDCTL lets them darken. What no type can carry stops with an assert that names it.
 *    Version:      0.1.4
 *    Created:      26-11-2026
 *    Modified:     18-12-2026 (0.1.4: an example for every function, #44);
 *                  13-12-2026 (0.1.3: a doc comment for every public name, #44);
 *                  29-11-2026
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
 *    of the bits asked for, and 8-bit dots can't take RGB (p. 207 forbids selecting that when sprite data are
 *    8-bit pixels). Types C to F share their priority and ratio bits with the colour RAM address (SP, SC,
 *    Figure 9.1): the layer picks them only when nothing else fits.
 */

/**
 * @file
 * @brief Sprites over planes (#126): the sprite type the VDP2 reads the VDP1's frame buffer by, picked from what the
 * program asks (priority levels, palette colours, colour calculation ratios, shadow, 8-bit dots, RGB beside palette),
 * the priority numbers of its priority registers, the sprites' palettes placed in colour RAM with the sprite colour RAM
 * offset, and each sprite's colour word (CMDCOLR) with its priority, ratio and shadow bits where the type puts them,
 * and the shadows of chapter 14 (#307): the normal shadow, the MSB's sprite shadow and transparent shadow, and the
 * screens SDCTL lets them darken. What no type can carry stops with an assert that names it.
 */

#ifndef _LAYER2D_SPRITE_FORMAT_H_
#define _LAYER2D_SPRITE_FORMAT_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/// Eight priority registers (S0PRIN to S7PRIN, PRISA to PRISD, p. 209) and eight colour calculation ratio
/// registers (CCRSA to CCRSD, p. 210).
#define SPRITE_FORMAT_LEVELS	8

/**
 * What the program asks a sprite format to carry: priority levels, palette colours, colour calculation ratios, shadow,
 * 8-bit dots and RGB beside palette.
 */
typedef struct sprite_format_request {
	/// The priority levels the sprites need: 1 to 8.
	uint8_t priorities;
	/// The colours of a sprite's palette dot: 16, 64, 128, 256, 512, 1024 or 2048 (the dot colour data's bits).
	uint16_t colours;
	/// The colour calculation ratios the sprites need: 1 to 8 (vdp2_sprite_cc_ratio_set sets the ratios themselves,
	/// #69).
	uint8_t ratios;
	/// A shadow or sprite window bit a dot (SD, types 2 to 7): the MSB shadow's bit (Figure 14.5, p. 259), with
	/// palette dots alone (rgb false: with RGB beside palette the MSB is the format's, Figure 9.2, p. 203).
	bool shadow;
	/// 8-bit dots: the VDP1's 8-bit frame buffer (types 8 to F).
	bool byte_dots;
	/// RGB dots beside palette ones (SPCLMD 1).
	bool rgb;
} sprite_format_request_t;

/**
 * The sprite type the VDP2 reads the VDP1's frame buffer by, with the field positions the type puts in a colour word
 * and the sprites' colour RAM region.
 */
typedef struct sprite_format {
	/// SPCTL's sprite type, 0 to 15.
	uint8_t type;
	/// Each field's bits and lowest bit in the frame buffer's word (Figure 9.1): priority, colour calculation
	/// ratio, shadow and dot colour.
	uint8_t pr_bits;
	/** The lowest bit of the priority field in the frame buffer's word (Figure 9.1). */
	uint8_t pr_shift;
	/** How many bits the colour calculation ratio field takes in the frame buffer's word (Figure 9.1). */
	uint8_t cc_bits;
	/** The lowest bit of the colour calculation ratio field in the frame buffer's word (Figure 9.1). */
	uint8_t cc_shift;
	/** Whether the type has a shadow or sprite window bit (SD) on types 2 to 7. */
	bool sd;
	/** The lowest bit of the shadow or sprite window bit in the frame buffer's word, when sd is true. */
	uint8_t sd_shift;
	/** How many bits the dot colour data field takes in the frame buffer's word (Figure 9.1). */
	uint8_t dc_bits;
	/** Whether the type uses RGB dots beside palette ones (SPCLMD 1). */
	bool rgb;
	/// The sprites' colour RAM region's first entry (CRAOFB SPCAOS, p. 217).
	uint16_t cram_region;
} sprite_format_t;

/// Picks the type, writes SPCTL's type and colour mode (its colour calculation and window bits as they are), the
/// priority numbers numbers[0 .. priorities - 1] into S0PRIN up (1 to 7; 0 hides the sprites of that level, p.
/// 224), and the sprites' palettes palettes[0 .. palette_words - 1] into colour RAM from cram_region, a multiple of
/// 256, which CRAOFB's SPCAOS points at. The registers reach the VDP2 at the next vdp2_sync. A request no type
/// carries stops with an assert naming what it lacks. Janus's vdp1_env_set writes SPCTL's type too: this goes after
/// it.
///
/// @param format Where the picked type and its layout are written.
/// @param request What the sprites need: priority levels, ratios, colour depth, byte dots, RGB.
/// @param numbers The priority numbers for levels 0 to priorities - 1, each 1 to 7; 0 hides that level.
/// @param palettes The palette words to write into colour RAM, NULL when the program writes its own.
/// @param palette_words How many palette words from palettes to write.
/// @param cram_region The colour RAM region's first entry, a multiple of 256.
///
/// ### Example
/// @code{.c}
/// sprite_format_request_t want = { .priorities = 3, .colours = 16 };
/// uint8_t numbers[] = { 2, 4, 6 };
/// uint16_t palettes[] = { 0x000F, 0x03E0, 0x001F };
/// sprite_format_t format;
/// sprite_format_set(&format, &want, numbers, palettes, 3, 512);
/// @endcode
extern void sprite_format_set(sprite_format_t *format, const sprite_format_request_t *request,
    const uint8_t *numbers, const uint16_t *palettes, uint16_t palette_words, uint16_t cram_region);

/// sprite_format_set with the type given instead of picked (a program, or a test, that wants a given type): it
/// must hold what the request asks.
///
/// @param format Where the type and its layout are written.
/// @param request What the sprites need; the type must hold all of it.
/// @param type The sprite type to write into SPCTL, 0 to F.
/// @param numbers The priority numbers for levels 0 to priorities - 1, each 1 to 7.
/// @param palettes The palette words to write into colour RAM, NULL when the program writes its own.
/// @param palette_words How many palette words from palettes to write.
/// @param cram_region The colour RAM region's first entry, a multiple of 256.
///
/// ### Example
/// @code{.c}
/// sprite_format_request_t want = { .priorities = 3, .colours = 16 };
/// uint8_t numbers[] = { 2, 4, 6 };
/// sprite_format_t format;
/// sprite_format_force(&format, &want, 2, numbers, NULL, 0, 512);
/// @endcode
extern void sprite_format_force(sprite_format_t *format, const sprite_format_request_t *request, uint8_t type,
    const uint8_t *numbers, const uint16_t *palettes, uint16_t palette_words, uint16_t cram_region);

/// A sprite's colour word: its colour bank (CMDCOLR, VDP1 manual) with the priority level, ratio and shadow bits put
/// where the type has them (shadow true: the SD bit, the MSB of types 2 to 7, which makes each dot of the sprite a
/// SPRITE SHADOW, drawn and darkened itself whatever SDCTL holds: a shadow sprite is always rendered by the shadow
/// function for itself, p. 259; a dot whose colour is the normal shadow's code stays a normal shadow, Figure 14.5),
/// dot_colour the dot colour data's part (in a colour bank mode, the bank with its low bits 0, where the character's
/// dots go). A level, ratio or colour past what the type holds stops with an assert.
///
/// @param format The sprite format holding the type's bit layout.
/// @param priority The priority level, below 2^pr_bits.
/// @param ratio The colour ratio, below 2^cc_bits.
/// @param dot_colour The dot colour data, below 2^dc_own (the type's own bits, shared bits excluded on types C to F).
/// @param shadow true to set the shadow bit.
/// @return The sprite's colour word with priority, ratio, shadow and dot colour in their places.
///
/// ### Example
/// @code{.c}
/// extern const sprite_format_t format; // from sprite_format_set
/// uint16_t colour = sprite_format_colour(&format, 1, 0, 3 << 4, false);
/// @endcode
extern uint16_t sprite_format_colour(const sprite_format_t *format, uint8_t priority, uint8_t ratio,
    uint16_t dot_colour, bool shadow);

/// The normal shadow's dot colour data (Figure 14.3, p. 257): every bit of the type's dot colour data 1 but the lowest
/// (types C to F: all eight bits, the shared ones too). A sprite dot of that code halves what is under it in the
/// screens SDCTL names.
///
/// @param format The sprite format whose dot colour data width is used.
/// @return The normal shadow's dot colour code: every bit of dc_bits but the lowest set to 1.
///
/// ### Example
/// @code{.c}
/// extern const sprite_format_t format; // from sprite_format_set
/// uint16_t shadow = sprite_format_normal_shadow(&format);
/// @endcode
extern uint16_t sprite_format_normal_shadow(const sprite_format_t *format);

/// The transparent shadow's word (Figure 14.5, p. 259): the MSB 1 and the other 15 bits 0, 8000H, on types 2 to 7 with
/// palette dots alone (the request's shadow). A dot of that word is not drawn; with sprite_format_shadow_set's
/// transparent true it halves what is under it in the screens SDCTL names, as the normal shadow. Its priority bits are
/// 0: its priority is level 0's number (S0PRIN). The VDP1 writes it as a sprite of colour bank 8000H whose dots are all
/// code 0, drawn with the transparent pixel disabled (SPD, VDP1 manual), or as a polygon of that colour.
/// //? Whether the transparent shadow, like the normal shadow, darkens only what its priority is over is p. 258's
/// //? Figure 14.4, a picture our copy lost; the native takes the normal shadow's rule (#292).
///
/// @param format The sprite format, which must have the shadow bit at the word's MSB (types 2 to 7, no RGB).
/// @return 0x8000, the transparent shadow's colour word.
///
/// ### Example
/// @code{.c}
/// extern const sprite_format_t format; // from sprite_format_set with shadow, no RGB
/// uint16_t word = sprite_format_transparent_shadow(&format);
/// @endcode
extern uint16_t sprite_format_transparent_shadow(const sprite_format_t *format);

/// SDCTL (1800E2H, p. 259): the screens the normal shadow and the transparent shadow darken, any of VDP2_SCRN_NBG0 to
/// VDP2_SCRN_NBG3, VDP2_SCRN_RBG0 and VDP2_SCRN_BACK OR'd (their xxSDEN bits; NBG0's is also RBG1's, NBG1's EXBG's),
/// and TPSDSL (bit 8), transparent: the transparent shadow on. The sprite shadow needs neither. The register reaches
/// the VDP2 at the next vdp2_sync; it is 0 after a reset (p. 259), so a program that shadows nothing leaves it.
///
/// @param screens The screens the shadows darken: any of VDP2_SCRN_NBG0 to VDP2_SCRN_NBG3, VDP2_SCRN_RBG0 and
/// 	        VDP2_SCRN_BACK OR'd.
/// @param transparent true to enable the transparent shadow (TPSDSL).
///
/// ### Example
/// @code{.c}
/// // NBG0 and NBG1 under the shadows, the transparent shadow on
/// sprite_format_shadow_set(VDP2_SCRN_NBG0 | VDP2_SCRN_NBG1, true);
/// @endcode
extern void sprite_format_shadow_set(uint16_t screens, bool transparent);

__END_DECLS

#endif /* !_LAYER2D_SPRITE_FORMAT_H_ */
