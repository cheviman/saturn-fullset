/**
 *    Name:         fade.h
 *    Description:  Fades (#127): the VDP2's colour offset over the screens chosen, from one offset to another in
 *                  N steps, one step a call. A fade to black takes every channel down by FADE_TO_BLACK, to white
 *                  up by FADE_TO_WHITE. The offset is added after the colour calculation, to the top image only
 *                  (CLOFEN's note, VDP2 User's Manual ST-058-R2 p. 251), and each channel of the result is kept in
 *                  0..FFH.
 *    Version:      0.1.2
 *    Created:      23-11-2026
 *    Modified:     18-12-2026 (0.1.2: an example for every function, #44);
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
 */

/**
 * @file
 * @brief Fades (#127): the VDP2's colour offset over the screens chosen, from one offset to another in N steps, one
 * step a call. A fade to black takes every channel down by FADE_TO_BLACK, to white up by FADE_TO_WHITE. The offset is
 * added after the colour calculation, to the top image only (CLOFEN's note, VDP2 User's Manual ST-058-R2 p. 251), and
 * each channel of the result is kept in 0..FFH.
 */

#ifndef _LAYER2D_FADE_H_
#define _LAYER2D_FADE_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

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

/**
 * The state of a fade: the VDP2's colour offset over the chosen screens, from one offset to another in steps, one step
 * a call.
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
} fade_t;

/** A colour offset a fade can start from; the fade-to-black example in the file starts from it. */
extern const vdp2_scrn_coff_rgb_t FADE_RGB_NONE;
/** A colour offset a fade can end at; the fade-to-black example in the file ends at it. */
extern const vdp2_scrn_coff_rgb_t FADE_RGB_BLACK;
/**
 * A colour offset of the fades, of the type fade_start takes as from and to.
 *
 * Still uncertain: the flagged blocks (59, 60, 61) are the three the review names, and the .c that would show their
 * channel values is not among the files I was given, so I removed the channel-value claims and left only what fade.h
 * shows (their type, and for NONE and BLACK their place in the file's example). If the .c is meant to be part of the
 * files, the three blocks above are the ones to redo.
 */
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

/// Turns the offset off for the fade's screens (the offset registers are left as they are).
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

__END_DECLS

#endif /* !_LAYER2D_FADE_H_ */
