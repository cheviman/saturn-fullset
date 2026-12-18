/**
 *    Name:         gradation.h
 *    Description:  The gradation calculation (#308): CCCTL's BOKEN and BOKN turn it on for one screen, whose
 *                  dots the VDP2 blends with the two to their left, 1:1:2 in quarters, as the second image
 *                  wherever that screen is the top or the second image (VDP2 User's Manual ST-058-R2, 12.2,
 *                  pp. 238-239; CCCTL, p. 240). It shows only through the colour calculation of the top image
 *                  over it (vdp2_scrn_cc_set): a screen with its own colour calculation off shows as it is.
 *    Version:      0.1.2
 *    Created:      29-11-2026
 *    Modified:     18-12-2026 (0.1.2: an example for every function, #44);
 *                  13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The hardware takes it only in the normal TV modes with colour RAM mode 0, and without the line colour
 *    screen (p. 238, p. 239): gradation_set asserts on the TV mode, the colour RAM mode and LNCLEN in force when
 *    it is called. It writes Janus's VDP2 register shadow, so it reaches the VDP2 at the next vdp2_sync. The
 *    extended colour calculation is ignored while it is on (p. 241). A distant background shaded:
 *
 *        vdp2_scrn_cc_set(VDP2_SCRN_NBG2);
 *        vdp2_scrn_cc_mode_set(VDP2_SCRN_CC_ADD);
 *        gradation_set(VDP2_SCRN_NBG2);
 *        vdp2_sync();
 */

/**
 * @file
 * @brief The gradation calculation (#308): CCCTL's BOKEN and BOKN turn it on for one screen, whose dots the VDP2 blends
 * with the two to their left, 1:1:2 in quarters, as the second image wherever that screen is the top or the second
 * image (VDP2 User's Manual ST-058-R2, 12.2, pp. 238-239; CCCTL, p. 240). It shows only through the colour calculation
 * of the top image over it (vdp2_scrn_cc_set): a screen with its own colour calculation off shows as it is.
 */

#ifndef _LAYER2D_GRADATION_H_
#define _LAYER2D_GRADATION_H_

#include <sys/cdefs.h>

#include <vdp2/scrn.h>

__BEGIN_DECLS

/// Turns the gradation calculation on for `screen`: VDP2_SCRN_NBG0 (NBG0, or RBG1 when it takes NBG0's place),
/// NBG1, NBG2, NBG3, RBG0 or the sprite. Asserts on any other screen and on what p. 238 refuses: a hi-res or
/// exclusive monitor mode, colour RAM mode 1 or 2; and on the line colour screen inserted anywhere (p. 239).
///
/// @param screen The screen to turn gradation on for: VDP2_SCRN_NBG0 (NBG0, or RBG1 when it takes NBG0's place), NBG1,
/// 	        NBG2, NBG3, RBG0 or the sprite.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_cc_set(VDP2_SCRN_NBG2);
/// vdp2_scrn_cc_mode_set(VDP2_SCRN_CC_ADD);
/// gradation_set(VDP2_SCRN_NBG2);
/// vdp2_sync(); // the shadow to the VDP2
/// @endcode
void gradation_set(vdp2_scrn_t screen);

/// Turns it off (BOKEN 0); BOKN is left as it is, which the VDP2 does not read then (p. 240).
///
/// ### Example
/// @code{.c}
/// gradation_clear();
/// @endcode
void gradation_clear(void);

__END_DECLS

#endif /* !_LAYER2D_GRADATION_H_ */
