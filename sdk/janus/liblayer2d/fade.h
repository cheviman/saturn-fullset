/**
 *    Name:         fade.h
 *    Description:  Fades (#127): the VDP2's colour offset over the screens chosen, from one offset to another in
 *                  N steps, one step a call. A fade to black takes every channel down by FADE_TO_BLACK, to white
 *                  up by FADE_TO_WHITE. The offset is added after the colour calculation, to the top image only
 *                  (CLOFEN's note, VDP2 User's Manual ST-058-R2 p. 251), and each channel of the result is kept in
 *                  0..FFH. A fade by mix (#1161) takes the picture to a colour as a whole instead: the line colour
 *                  screen as the second image of each screen that fades, mixed by the screen's colour calculation
 *                  ratio.
 *    Version:      0.3.0
 *    Created:      23-11-2026
 *    Modified:     29-12-2026 (0.3.0: three places for the back screen of a fade by mix, #1186);
 *                  29-12-2026 (0.2.0: the fade by mix, #1161);
 *                  18-12-2026 (0.1.2: an example for every function, #44);
 *                  13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  23-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2); each names its page. A fade to black in 16
 *    frames:
 *
 *        fade_t fade;
 *        fade_start(&fade, VDP2_SCRN_NBG0 | VDP2_SCRN_SPRITE | VDP2_SCRN_BACK, VDP2_SCRN_COFF_A,
 *            &FADE_RGB_NONE, &FADE_RGB_BLACK, 16);
 *        while (fade_step(&fade)) {
 *            vdp2_sync();
 *            vdp2_sync_wait();
 *        }
 *
 *    Which of the two:
 *
 *    - By offset (fade_start): it adds the same amount to the three channels, so each channel gets to its end by
 *      itself and a colour changes hue on the way (a blue that goes to white passes through cyan). It costs a few
 *      registers, takes any screen as it is, with half transparency or not, and goes to any offset.
 *    - By mix (fade_mix_start): colour * (1 - t) + target * t, so the picture goes to the target as a whole, t in
 *      32nds. It takes the screens' colour calculation and the line colour screen, so it can't be used with anything
 *      else that uses either (see fade_mix_t). A frame with something half transparent fades by offset.
 *
 *    A fade to black by mix in 16 frames, the plane and the sprite with the back screen:
 *
 *        static fade_mix_t mix = {
 *            .color = RGB888_INITIALIZER(0, 0, 0, 0),
 *            .line_cram = 1023,
 *            .line_vram = VDP2_VRAM_ADDR(3, 0x1FFFE),
 *            .back_vram = { VDP2_VRAM_ADDR(3, 0x1FFF8), VDP2_VRAM_ADDR(3, 0x1FFFA), VDP2_VRAM_ADDR(3, 0x1FFFC) },
 *            .back_color = RGB1555_INITIALIZER(1, 4, 8, 12),
 *            .back_offset = VDP2_SCRN_COFF_A,
 *            .groups = { { .screens = VDP2_SCRN_NBG0 | VDP2_SCRN_SPRITE | VDP2_SCRN_BACK,
 *                .sprite_ratios = FADE_MIX_SPRITE_ALL, .from = 0, .to = FADE_MIX_WHOLE } }
 *        };
 *        fade_t fade;
 *        fade_mix_start(&fade, &mix, 16);
 *        while (fade_step(&fade)) {
 *            vdp2_sync();
 *            vdp2_sync_wait();
 *        }
 */

/**
 * @file
 * @brief Fades (#127): the VDP2's colour offset over the screens chosen, from one offset to another in N steps, one
 * step a call. A fade to black takes every channel down by FADE_TO_BLACK, to white up by FADE_TO_WHITE. The offset is
 * added after the colour calculation, to the top image only (CLOFEN's note, VDP2 User's Manual ST-058-R2 p. 251), and
 * each channel of the result is kept in 0..FFH. A fade by mix (#1161) takes the picture to a colour as a whole with the
 * line colour screen and the colour calculation ratios (pp. 231, 234, 243); see fade_mix_t.
 */

#ifndef _LAYER2D_FADE_H_
#define _LAYER2D_FADE_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <gamemath/color/rgb1555.h>
#include <gamemath/color/rgb888.h>

#include <vdp2/scrn.h>

__BEGIN_DECLS

/// A colour offset channel is 9 bits, two's complement (COAR to COBB, p. 253): -256 to +255.
#define FADE_OFFSET_MIN (-256)
/**
 * The largest positive value of a colour offset channel, in 9-bit two's complement (-256 to +255); the offset is added
 * after the colour calculation, to the top image only (CLOFEN's note, VDP2 User's Manual ST-058-R2 p. 251), and each
 * channel of the result is kept in 0..FFH.
 */
#define FADE_OFFSET_MAX 255

/// The offset that takes any 8-bit channel to 0, and the one that takes it to FFH: a colour RAM channel is at
/// most FFH (mode 2, 8 bits a channel; modes 0 and 1 add three 0 bits below their 5, p. 43).
#define FADE_TO_BLACK (-255)
/**
 * The offset that takes any 8-bit colour RAM channel to FFH; a colour RAM channel is at most FFH (mode 2, 8 bits a
 * channel; modes 0 and 1 add three 0 bits below their 5, p. 43).
 */
#define FADE_TO_WHITE 255

/// A fade by mix's whole amount: a colour calculation ratio n is n + 1 of 32 parts of the second image (ST-058-R2
/// pp. 243-244), so an amount of 32 is the target colour alone and 0 none of it.
#define FADE_MIX_WHOLE 32
/// The VRAM words the back screen of a fade by mix takes in turn (#1186). The VDP2 reads the word as it makes the
/// picture, and a step's is written before the registers that name it are sent: with draw_list_frames_set() in the
/// automatic interval, where they go a V blank later (draw_list.h), two earlier steps' pictures are still to be seen
/// when a step is written.
#define FADE_MIX_BACK_PLACES 3
/// The groups of a fade by mix: two sets of screens, each with its own amount, to the one target colour.
#define FADE_MIX_GROUPS 2
/// fade_mix_group_t's sprite_ratios when every sprite fades: the eight sprite ratio registers (CCRSA to CCRSD,
/// p. 210).
#define FADE_MIX_SPRITE_ALL 0xFF

/// Screens of a fade by mix that fade by the same amount.
typedef struct fade_mix_group {
	/// The screens, as vdp2_scrn_t bits: NBG0 to NBG3, RBG0, the sprite and the back screen. 0 leaves the group
	/// out (only the second may be). Both groups may name the sprite, with different sprite_ratios.
	uint16_t screens;
	/// With the sprite in screens, which of its eight ratio registers take this group's amount, bit n for register
	/// n (the register a sprite dot's colour calculation bits pick, p. 206). Every register the frame's sprites use
	/// if they all fade: FADE_MIX_SPRITE_ALL. 0 without the sprite.
	uint8_t sprite_ratios;
	/// The amount at step 0 of fade_mix_start, 0 to FADE_MIX_WHOLE.
	uint8_t from;
	/// The amount at the last step, 0 to FADE_MIX_WHOLE.
	uint8_t to;
} fade_mix_group_t;

/**
 * A fade by mix (#1161): what the program gives, filled before fade_mix_begin or fade_mix_start and kept while the fade
 * lasts. Each channel of a screen that fades is (colour * (32 - amount) + target * amount) / 32: the line colour
 * screen is put in as the second image under it (LNCLEN, ST-058-R2 p. 231), so nothing else of the picture shows
 * through, and its colour calculation ratio is amount - 1 (pp. 243-244). At an amount of 0 the screen is taken out of
 * both, as a ratio of 0 still lets one part of 32 through.
 *
 * The back screen isn't mixed (it has no colour calculation enable bit, p. 311): the same arithmetic is done on its
 * colour, the word takes the high 5 bits of each channel and colour offset back_offset adds the low 3, on the back
 * screen alone. Its word goes to back_vram, FADE_MIX_BACK_PLACES places used in turn, because VRAM is read as the
 * picture is made: a step's word is written at once, over one that no picture still to be seen reads, and so changes
 * with the registers, in the same field. Three, and not two, for draw_list_frames_set() in the automatic interval (see
 * FADE_MIX_BACK_PLACES); there the put comes after draw_list_show(), with the step's vdp2_sync. So put the amounts once
 * a vdp2_sync at most; call vdp2_sync between fade_mix_end (or fade_stop) and the next begin or start, whose words
 * would otherwise change under the fade still on the screen; and keep the program's own back screen out of those
 * places.
 *
 * What it takes, and what it can't be used with:
 * - The colour calculation of the screens that fade, at ratio mode by the top image (CCRTMD 0, CCMD 0, p. 240). A
 *   dot has one mix, so a screen that is half transparent, or a sprite with a colour calculation of its own, can't
 *   fade this way: fade_mix_begin asserts, naming the screen. Fade that frame by offset. A screen outside the fade
 *   that is half transparent over one inside it shows that one unfaded.
 * - The line colour screen, all of it (LNCLEN): a program that inserts it anywhere can't. It also can't be used with
 *   the gradation calculation (p. 231) nor the extended colour calculation.
 * - The sprite: its condition is set to mix every dot (SPCCCS "priority <= 7", p. 205) and put back by fade_mix_end.
 *   A sprite whose register is in no group, or whose group's amount is 0 while the other's isn't, takes ratio 0: it
 *   loses one part of 32 to the target, as the line colour screen goes under the sprite as a whole (p. 231). An RGB
 *   sprite dot's register isn't measured here. //? p. 206 says which; not checked against a frame.
 * - A colour offset on the screens that fade is added after the mix (p. 251): leave it off for the two to agree at
 *   the ends. No other screen may select back_offset.
 * - The back screen in one colour: a back screen a colour a line is replaced.
 * - Normal resolution. //? the manual restricts colour calculation in hi-res (p. 236); not measured there.
 *
 * To white in colour RAM modes 0 and 1 the end is F8H a channel (5 bits, three 0 bits below, p. 43), where the offset
 * reaches FFH; in mode 2 the target's 8 bits are used.
 */
typedef struct fade_mix {
	/// The colour the picture goes to (the cc bit isn't used). In modes 0 and 1 its high 5 bits a channel count.
	rgb888_t color;
	/// The colour RAM index, in the current mode's entries, that the library writes color into, for the line colour
	/// screen: an entry nothing else uses. Written by fade_mix_begin, at once.
	uint16_t line_cram;
	/// The VRAM word that says line_cram to the line colour screen (LCTA), written by fade_mix_begin.
	vdp2_vram_t line_vram;
	/// The VRAM words the back screen's colour takes in turn, all different, when a group names the back screen.
	vdp2_vram_t back_vram[FADE_MIX_BACK_PLACES];
	/// The back screen's colour before the fade; the program may change it between two puts.
	rgb1555_t back_color;
	/// The colour offset the back screen takes, A or B, when a group names it. Its registers are the library's.
	vdp2_scrn_coff_t back_offset;
	/// The screens and their amounts. The first names at least one screen.
	fade_mix_group_t groups[FADE_MIX_GROUPS];

	/// The library's: the target's channels as the chip reads them.
	uint8_t target[3];
	/// The library's: which of back_vram the next put writes.
	uint8_t back_place;
	/// The library's: the sprite's colour calculation condition before the fade (SPCTL's SPCCCS and SPCCN).
	uint16_t sprite_condition;
} fade_mix_t;

/**
 * The state of a fade: the VDP2's colour offset over the chosen screens, from one offset to another in steps, one step
 * a call, or a fade by mix's amounts.
 */
typedef struct fade {
	/// The screens the offset goes to, as Janus's vdp2_scrn_t bits: NBG0 to NBG3, RBG0, the sprite and the back
	/// screen (CLOFEN's enable bits, p. 251).
	uint16_t screens;
	/// Colour offset A or B (CLOFSL, p. 252).
	vdp2_scrn_coff_t select;
	/** The colour offset at step 0, each channel in FADE_OFFSET_MIN..FADE_OFFSET_MAX. */
	vdp2_scrn_coff_rgb_t from;
	/** The colour offset at the last step, each channel in FADE_OFFSET_MIN..FADE_OFFSET_MAX. */
	vdp2_scrn_coff_rgb_t to;
	/** The number of steps from from to to, at least 1. */
	uint16_t steps;
	/// The step whose offset is in the registers' shadow: 0 is from, steps is to.
	uint16_t step;
	/// The fade by mix of fade_mix_start, or NULL for a fade by offset, which the fields above but steps and step
	/// are for.
	fade_mix_t *mix;
} fade_t;

/** A colour offset a fade can start from; the fade-to-black example in the file starts from it. */
extern const vdp2_scrn_coff_rgb_t FADE_RGB_NONE;
/** A colour offset a fade can end at; the fade-to-black example in the file ends at it. */
extern const vdp2_scrn_coff_rgb_t FADE_RGB_BLACK;
/** A colour offset a fade can start from or end at: FADE_TO_WHITE on the three channels, every colour white. */
extern const vdp2_scrn_coff_rgb_t FADE_RGB_WHITE;

/// Turns the offset on for screens, selecting offset select for each, and puts from in the offset's registers
/// (step 0). Each channel of from and to is in FADE_OFFSET_MIN..FADE_OFFSET_MAX and steps is at least 1. The
/// registers reach the VDP2 at the next vdp2_sync.
///
/// @param fade The fade to start; its step is reset to 0.
/// @param screens The screens whose colour offset is turned on (NBG0-NBG3, RBG0, the sprite and the back screen).
/// @param select The offset to select for each screen, VDP2_SCRN_COFF_A or VDP2_SCRN_COFF_B.
/// @param from The offset at step 0, each channel in FADE_OFFSET_MIN..FADE_OFFSET_MAX.
/// @param to The offset at the last step, each channel in FADE_OFFSET_MIN..FADE_OFFSET_MAX.
/// @param steps The number of steps, at least 1.
///
/// ### Example
/// @code{.c}
/// fade_t fade;
/// fade_start(&fade, VDP2_SCRN_NBG0 | VDP2_SCRN_SPRITE | VDP2_SCRN_BACK,
/// 	VDP2_SCRN_COFF_A, &FADE_RGB_NONE, &FADE_RGB_BLACK, 16);
/// @endcode
void fade_start(fade_t *fade, uint16_t screens, vdp2_scrn_coff_t select,
    const vdp2_scrn_coff_rgb_t *from, const vdp2_scrn_coff_rgb_t *to, uint16_t steps);

/// Goes one step on and puts its offset in the registers' shadow: each channel is
/// from + (to - from) * step / steps, the division truncated toward 0, so the last step is to exactly. Returns
/// true when it went a step on; at the end it changes nothing and returns false, so a loop that syncs after each
/// true call sends every step, the last one included.
///
/// @param fade The fade to advance.
/// @return true when it went a step on; false at the end, when it changes nothing.
///
/// ### Example
/// @code{.c}
/// fade_t fade;
/// fade_start(&fade, VDP2_SCRN_NBG0 | VDP2_SCRN_SPRITE | VDP2_SCRN_BACK,
/// 	VDP2_SCRN_COFF_A, &FADE_RGB_NONE, &FADE_RGB_BLACK, 16);
/// while (fade_step(&fade)) {
/// 	// the program sends the shadow to the VDP2 here, with its own sync calls
/// }
/// @endcode
bool fade_step(fade_t *fade);

/// The offset of step step, by the rule fade_step uses.
///
/// @param fade The fade whose offset is wanted.
/// @param step The step, 0 to steps.
/// @return The offset of that step: each channel is from + (to - from) * step / steps, truncated toward 0.
///
/// ### Example
/// @code{.c}
/// fade_t fade;
/// fade_start(&fade, VDP2_SCRN_NBG0 | VDP2_SCRN_SPRITE | VDP2_SCRN_BACK,
/// 	VDP2_SCRN_COFF_A, &FADE_RGB_NONE, &FADE_RGB_BLACK, 16);
/// vdp2_scrn_coff_rgb_t mid = fade_offset_get(&fade, fade.steps / 2);
/// @endcode
vdp2_scrn_coff_rgb_t fade_offset_get(const fade_t *fade, uint16_t step);

/// Turns the offset off for the fade's screens (the offset registers are left as they are). For a fade by mix it is
/// fade_mix_end.
///
/// @param fade The fade whose screens are to have the offset turned off.
///
/// ### Example
/// @code{.c}
/// fade_t fade;
/// fade_start(&fade, VDP2_SCRN_NBG0 | VDP2_SCRN_SPRITE | VDP2_SCRN_BACK,
/// 	VDP2_SCRN_COFF_A, &FADE_RGB_NONE, &FADE_RGB_BLACK, 16);
/// fade_stop(&fade);
/// @endcode
void fade_stop(const fade_t *fade);

/// Sets a fade by mix up and puts each group's from: writes color into line_cram and line_vram, takes the screens'
/// colour calculation and the line colour screen, and sets the sprite's condition. Asserts that no screen of the fade
/// has a mix already and that nothing else uses the line colour screen. The registers reach the VDP2 at the next
/// vdp2_sync.
///
/// @param mix The fade by mix, its fields above the library's filled.
///
/// ### Example
/// @code{.c}
/// static fade_mix_t mix = {
/// 	.line_cram = 1023, .line_vram = VDP2_VRAM_ADDR(3, 0x1FFFE),
/// 	.groups = { { .screens = VDP2_SCRN_NBG0, .from = 0, .to = FADE_MIX_WHOLE } }
/// };
/// fade_mix_begin(&mix);
/// fade_mix_put(&mix, 8, 0);
/// @endcode
void fade_mix_begin(fade_mix_t *mix);

/// Puts each group's amount in the registers' shadow, and the back screen's colour, for a program that works the
/// amounts out itself. Once a vdp2_sync at most, as the back screen's word takes its places in turn.
///
/// @param mix A fade by mix that fade_mix_begin set up.
/// @param first The first group's amount, 0 to FADE_MIX_WHOLE.
/// @param second The second group's amount, 0 to FADE_MIX_WHOLE; ignored when the group names no screen.
///
/// ### Example
/// @code{.c}
/// static fade_mix_t mix = {
/// 	.line_cram = 1023, .line_vram = VDP2_VRAM_ADDR(3, 0x1FFFE),
/// 	.groups = { { .screens = VDP2_SCRN_NBG0, .from = 0, .to = FADE_MIX_WHOLE } }
/// };
/// fade_mix_begin(&mix);
/// fade_mix_put(&mix, FADE_MIX_WHOLE / 2, FADE_MIX_WHOLE / 4);
/// vdp2_sync();
/// @endcode
void fade_mix_put(fade_mix_t *mix, uint8_t first, uint8_t second);

/// Undoes fade_mix_begin: the screens' colour calculation off, the line colour screen off, the sprite's condition as
/// it was, the back screen's colour as it is in back_color with its offset off. The ratios are left at the last.
///
/// @param mix A fade by mix that fade_mix_begin set up.
///
/// ### Example
/// @code{.c}
/// static fade_mix_t mix = {
/// 	.line_cram = 1023, .line_vram = VDP2_VRAM_ADDR(3, 0x1FFFE),
/// 	.groups = { { .screens = VDP2_SCRN_NBG0, .from = 0, .to = FADE_MIX_WHOLE } }
/// };
/// fade_mix_begin(&mix);
/// fade_mix_end(&mix);
/// @endcode
void fade_mix_end(fade_mix_t *mix);

/// fade_mix_begin, then a fade of steps steps that fade_step advances from each group's from to its to, and
/// fade_stop ends.
///
/// @param fade The fade to start; its step is reset to 0.
/// @param mix The fade by mix, kept by the program while the fade lasts.
/// @param steps The number of steps, at least 1.
///
/// ### Example
/// @code{.c}
/// static fade_mix_t mix = {
/// 	.line_cram = 1023, .line_vram = VDP2_VRAM_ADDR(3, 0x1FFFE),
/// 	.groups = { { .screens = VDP2_SCRN_NBG0, .from = 0, .to = FADE_MIX_WHOLE } }
/// };
/// fade_t fade;
/// fade_mix_start(&fade, &mix, 16);
/// while (fade_step(&fade)) {
/// 	vdp2_sync();
/// 	vdp2_sync_wait();
/// }
/// @endcode
void fade_mix_start(fade_t *fade, fade_mix_t *mix, uint16_t steps);

/// The amount of a group at step step, by the rule fade_step uses: from + (to - from) * step / steps, truncated
/// toward 0.
///
/// @param fade A fade that fade_mix_start started.
/// @param group The group, 0 to FADE_MIX_GROUPS - 1.
/// @param step The step, 0 to steps.
/// @return The amount, 0 to FADE_MIX_WHOLE.
///
/// ### Example
/// @code{.c}
/// static fade_mix_t mix = {
/// 	.line_cram = 1023, .line_vram = VDP2_VRAM_ADDR(3, 0x1FFFE),
/// 	.groups = { { .screens = VDP2_SCRN_NBG0, .from = 0, .to = FADE_MIX_WHOLE } }
/// };
/// fade_t fade;
/// fade_mix_start(&fade, &mix, 16);
/// uint8_t half = fade_mix_amount_get(&fade, 0, fade.steps / 2);
/// @endcode
uint8_t fade_mix_amount_get(const fade_t *fade, uint32_t group, uint16_t step);

__END_DECLS

#endif /* !_LAYER2D_FADE_H_ */
