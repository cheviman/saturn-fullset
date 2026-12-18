/**
 *    Name:         sprite_turn.h
 *    Description:  A sprite scaled, flipped and turned about its zoom point (#573, #484): the four corners of a
 *                  character turned by an angle with Janus's sine, drawn as a distorted sprite through
 *                  draw_list_sprite_add. The VDP1 scales a sprite from a zoom point but doesn't turn one; four
 *                  corners do.
 *    Version:      0.2.2
 *    Created:      08-12-2026
 *    Modified:     18-12-2026 (0.2.2: an example for every function, #44);
 *                  13-12-2026 (0.2.1: a doc comment for every public name, #44);
 *                  08-12-2026 (0.2.0: the corners walked by their sides as an option, over sprite_turn_fine.h, #577)
 *    Author:       Sebastian Toyos
 *
 *    The corners are sprite_turn_fine.h's, with the position in whole dots, and their dots are its
 *    sprite_turn_fine_dot: that header has the arithmetic and its two rules, a field of sprite_turn_t whose 0,
 *    the exact corners, is the default. With the default:
 *
 *    A w x h character drawn at its own size from a zoom point covers the drawing area of ST-013-R3 6.1,
 *    Figure 6.2, p. 75, with the display width XB = w - 1 and YB = h - 1: the dot the zoom point names (its
 *    column, row) is drawn at the zoom point's coordinates, and the edges are inclusive. So the zoom dot is the
 *    character's dot
 *
 *        zx = 0, (w - 1) / 2 or w - 1   (left, center, right; p. 75 rounds off what it calls the left of the
 *        zy = 0, (h - 1) / 2 or h - 1    decimal point, read as the division dropping the fraction)
 *
 *    and the corners A, B, C, D are the character's corner dots, as offsets from it:
 *
 *        A (-zx, -zy)   B (w - 1 - zx, -zy)   C (w - 1 - zx, h - 1 - zy)   D (-zx, h - 1 - zy)
 *
 *    which is the order of a distorted sprite's vertices: A the character's upper left, B its upper right, C its
 *    lower right, D its lower left (ST-013-R3 7.6, p. 124). Each offset is scaled, then turned about the zoom
 *    point:
 *
 *        ox' = scale_x * ox, oy' = scale_y * oy                   (fix16_t, exact: a whole number times fix16)
 *        X = position.x + round((ox' * cos - oy' * sin) / 2^32)
 *        Y = position.y + round((ox' * sin + oy' * cos) / 2^32)
 *
 *    sin and cos are fix16_sincos(angle) (gamemath: its table of 1024 a turn, the angle's top 10 bits). The two
 *    products of each sum are taken whole, in 64 bits, added, and the sum rounded once, to the nearest dot, a half
 *    up (towards +infinity): floor(sum / 2^32 + 1/2). The VDP1's y grows down the screen, so a positive angle
 *    turns the sprite clockwise as it is seen.
 *
 *    At angle 0 and scales 1 the corners are Figure 6.2's drawing area exactly (cos 0 is 1.0 in the table, sin 0
 *    is 0): the sprite at its own size, a normal or a scaled sprite's dots. A scale multiplies the corner dots'
 *    distances from the zoom dot, so scale 2 puts B 2 (w - 1) dots right of A: 2w - 1 dots drawn across, the
 *    corner dots' centers scaled, not the character's outer edges. A negative scale mirrors the corners across
 *    the zoom point: the VDP1 then reads the character the other way (7.6, p. 124: the order of the vertices
 *    inverts the character), so the sprite is flipped by it as by Dir. The sprite's flip (Dir) goes to the
 *    command as it is, the corners don't change for it.
 *
 *    The other rule (sprite_turn_fine.h): SPRITE_TURN_CORNERS_SIDES_16_16 works out A and walks to B, C and D
 *    by the turned sides, every product taken to 16.16 on its own and the dot rounded down: six products for
 *    eight, and the corners an exact parallelogram, for a program that would rather spend fewer cycles than be
 *    a dot nearer the true rotation. libsgl's slDispSpriteHV calls sprite_turn_fine_corners with it (#577).
 */

/**
 * @file
 * @brief A sprite scaled, flipped and turned about its zoom point (#573, #484): the four corners of a character turned
 * by an angle with Janus's sine, drawn as a distorted sprite through draw_list_sprite_add. The VDP1 scales a sprite
 * from a zoom point but doesn't turn one; four corners do.
 */

#ifndef _LAYER2D_SPRITE_TURN_H_
#define _LAYER2D_SPRITE_TURN_H_

#include <stdint.h>

#include <sys/cdefs.h>

#include <gamemath/angle.h>
#include <gamemath/fix16.h>
#include <vdp1/cmdt.h>

#include "draw_list.h"
#include "sprite_turn_fine.h"

__BEGIN_DECLS

// A corner outside int16_t stops the program with an assert, as sprite_turn_fine.h's limits do (a sprite the VDP1
// can draw is far inside: its coordinates are -1024..1023, ST-013-R3 6.7, p. 105, which draw_list_sprite_add
// checks).

/// How a sprite turns.
typedef struct sprite_turn {
	/// Where the zoom dot is drawn, in dots (CMDXA and CMDYA of the scaled sprite, 6.1, p. 74).
	int16_vec2_t position;
	/// Which dot of the character turns: one of the nine codes (Figure 6.1, p. 73). VDP1_CMDT_ZOOM_POINT_NONE
	/// isn't one, and stops the program with an assert.
	vdp1_cmdt_zoom_point_t zoom_point;
	/// The scales across and down (fix16_t: 1.0 is the character's own size); a negative one mirrors.
	fix16_t scale_x;
	/**
	 * The scale down the character in fix16_t (1.0 is the character's own size); a negative one mirrors the corners
	 * across the zoom point.
	 */
	fix16_t scale_y;
	/// The turn: angle_t, 65536 a turn, clockwise on the screen.
	angle_t angle;
	/// The rule of sprite_turn_fine.h, 0 for the default: each corner exact, rounded once to the nearest dot.
	sprite_turn_corners_rule_t rule;
} sprite_turn_t;

/// The four corners, A, B, C and D (vdp1/corners.h's VDP1_CORNERS_A..D), of a width x height character turned as
/// turn says, by the rule turn chooses. Writes no VDP1: a program can look at where a sprite falls before it adds it.
///
/// @param turn The turn: position, zoom point, scale, angle and rule.
/// @param width The character's width in dots.
/// @param height The character's height in dots.
/// @param corners The four corners, A, B, C and D, where the character falls.
///
/// ### Example
/// @code{.c}
/// sprite_turn_t turn = { { 160, 128 }, VDP1_CMDT_ZOOM_POINT_CENTER,
/// 	FIX16(1.0), FIX16(1.0), DEG2ANGLE(30), 0 };
/// int16_vec2_t corners[4];
/// sprite_turn_corners(&turn, 32, 32, corners);
/// @endcode
void sprite_turn_corners(const sprite_turn_t *turn, uint16_t width, uint16_t height, int16_vec2_t *corners);

/// The same with the sine and cosine given: what sprite_turn_corners does once fix16_sincos(turn->angle) has
/// given them, for a program that turns several sprites by one angle; turn->angle isn't read.
///
/// @param turn The turn: position, zoom point, scale and rule; turn->angle isn't read.
/// @param width The character's width in dots.
/// @param height The character's height in dots.
/// @param sine The sine of the angle, fix16_sincos's.
/// @param cosine The cosine of the angle, fix16_sincos's.
/// @param corners The four corners, A, B, C and D, where the character falls.
///
/// ### Example
/// @code{.c}
/// const sprite_turn_t turn = { { 160, 128 }, VDP1_CMDT_ZOOM_POINT_CENTER, FIX16(1.0), FIX16(1.0), 0, 0 };
/// fix16_t sine, cosine;
/// fix16_sincos(DEG2ANGLE(45), &sine, &cosine);
/// int16_vec2_t corners[4];
/// sprite_turn_corners_sincos(&turn, 32, 32, sine, cosine, corners);
/// @endcode
void sprite_turn_corners_sincos(const sprite_turn_t *turn, uint16_t width, uint16_t height, fix16_t sine,
    fix16_t cosine, int16_vec2_t *corners);

/// Adds sprite turned: a distorted sprite (DRAW_LIST_FORM_DISTORTED) whose points are sprite_turn_corners's for
/// sprite's width and height, the rest of sprite as it is (its form, zoom point and points aren't read), at depth,
/// through draw_list_sprite_add, which checks what the VDP1 won't take.
///
/// @param sprite The sprite to add; its form, zoom point and points aren't read.
/// @param turn The turn to apply.
/// @param depth The depth to draw at.
///
/// ### Example
/// @code{.c}
/// extern const draw_list_sprite_t sprite; // the program's sprite, its width and height set
/// const sprite_turn_t turn = {
/// 	{ 160, 128 }, VDP1_CMDT_ZOOM_POINT_CENTER, FIX16(1.0), FIX16(1.0), DEG2ANGLE(45), 0
/// };
/// sprite_turn_add(&sprite, &turn, 0);
/// @endcode
void sprite_turn_add(const draw_list_sprite_t *sprite, const sprite_turn_t *turn, uint16_t depth);

__END_DECLS

#endif /* !_LAYER2D_SPRITE_TURN_H_ */
