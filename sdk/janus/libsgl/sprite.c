/**
 *    Name:         sprite.c
 *    Description:  SGL's sprite module (#18, #271, #401): slSetSprite, slDispSprite4P and slDispSpriteHV, from
 *                  spec/sgl/sprite.md
 *    Version:      0.5.0
 *    Created:      30-11-2026
 *    Modified:     02-12-2026 (0.2.0: slDispSpriteHV with a turn, by #361's sine and rounding, #401)
 *                  07-12-2026 (0.3.0: the command built in its SpriteBuf entry, the words it doesn't write kept, #509)
 *                  08-12-2026 (0.3.1: the zoom point's turn by Janus's vdp1/corners.h, #526)
 *                  08-12-2026 (0.4.0: slDispSpriteHV's corners by liblayer2d's sprite_turn_fine, its corners walked
 *                  by their sides; SGL's size and sine as SGL exceptions, #577)
 *                  09-12-2026 (0.5.0: every word, dot, scaled size and limit by liblayer2d's sprite_command, with
 *                  SGL's texture table, attributes, window, margins and zoom point passed; angle 0's limits across,
 *                  command and invalid zoom points as SGL exceptions, #587)
 *    Author:       Sebastian Toyos
 *
 *    Each call makes its command in its entry of the frame's half of SpriteBuf (list.c), from the half's end: a
 *    SPRITE, a SPR_ATTR and the FIXED array can change as soon as the call returns. The words a call doesn't write
 *    keep what the entry held (sprite.md, "Where a command is built", #386 item 12): CMDLINK in all but
 *    slSetSprite's, and XC, YC, XD and YD in slDispSpriteHV's scaled sprite. Each one returns 1 when the command is
 *    in the list and 0 when it isn't. sdk/tests/sgl_list.py checks them against the records.
 *
 *    libsgl does no work of its own here (#484, #587): liblayer2d's sprite_command.h writes every word, takes each
 *    dot and scaled size and checks the limits, and sprite_turn_fine.h turns the corners (#577). What sprite.c
 *    passes are SGL's choices: its texture table and SPR_ATTR, which are sprite_command's texture and look word for
 *    word; its window, with SGL_LIMIT_X and SGL_LIMIT_Y past the edges; the center for a code that isn't a zoom
 *    point; the corners walked by their sides and started on the zoom point's side. On top of the calls, SGL's
 *    exceptions, each marked and counted: the turned sprite's size and its sine (#577), and with angle 0 the limit
 *    across, CMDCTRL's command and the codes that aren't a zoom point.
 */

#include <stddef.h>
#include <stdint.h>

/* liblayer2d's sprite's words (#587) and turned sprite (#577), as libgame2d includes liblayer2d: by their path in
 * Janus's tree. */
#include "../liblayer2d/sprite_command.h"
#include "../liblayer2d/sprite_turn_fine.h"

#include "sgl_internal.h"
#include "list_internal.h"

/* How far past the window's edges a corner can be, across and up or down: sprite_command's margins. //? Measured
 * with 320x224 only, so whether they follow the screen isn't known (sprite.md). */
#define SGL_LIMIT_X	320
#define SGL_LIMIT_Y	512

/* The zoom point a code that isn't one of the nine takes, slDispSpriteHV's dir's bits 11 to 8: the center, AH
 * (sprite.md). */
#define SGL_HV_ZOOM_CENTER_CODE	0x0A

/* pos, the first argument of slDispSpriteHV */
enum { SGL_POS_X, SGL_POS_Y, SGL_POS_Z, SGL_POS_SCALE_X, SGL_POS_SCALE_Y };

/* slDispSpriteHV's sine and cosine with a turn (sprite.md, "The sine and cosine", #361): the step i = angle >> 1
 * (32768 a turn), its quarter i >> 13 and the step in the quarter k = i & 8191. v(k) is the true sine rounded
 * down, the table of math.c's first quarter, plus 2 below k 4096 and plus 1 from there on. */
#define SGL_HV_STEP_SHIFT	1
#define SGL_HV_QUARTER_SHIFT	13
#define SGL_HV_QUARTER_STEPS	8192
#define SGL_HV_HALF_QUARTER	4096
#define SGL_HV_LOW_ADD		2
#define SGL_HV_HIGH_ADD		1
/* The cosine is the sine a quarter turn on: 4000H in ANGLE's units. */
#define SGL_HV_QUARTER_TURN	0x4000
#define SGL_HV_ANGLE_MASK	0xFFFF

/* slDispSpriteHV's dir with angle 0 (sprite.md): its bits 3 to 0, the command, made the scaled sprite's by an XOR
 * with 3, and its bits 11 to 8, the zoom point. */
#define SGL_HV_COMM_MASK	0x000F
#define SGL_HV_SCALED		0x0003
#define SGL_HV_ZOOM_SHIFT	8
#define SGL_HV_ZOOM_MASK	0x0F00

/* SGL's TEXTURE and SPR_ATTR are sprite_command's texture and look word for word, so libsgl hands the program's
 * table and attributes to liblayer2d as they are (sprite_command.h reads them through may_alias). A SPRITE is a
 * command table's 16 words in the VDP1's order, which sprite_command_table_set copies. */
_Static_assert((sizeof(TEXTURE) == sizeof(sprite_command_texture_t))
    && (offsetof(TEXTURE, Hsize) == offsetof(sprite_command_texture_t, width))
    && (offsetof(TEXTURE, Vsize) == offsetof(sprite_command_texture_t, height))
    && (offsetof(TEXTURE, CGadr) == offsetof(sprite_command_texture_t, address))
    && (offsetof(TEXTURE, HVsize) == offsetof(sprite_command_texture_t, size)),
    "TEXTURE is not sprite_command_texture_t's words");
_Static_assert((sizeof(SPR_ATTR) == sizeof(sprite_command_look_t))
    && (offsetof(SPR_ATTR, texno) == offsetof(sprite_command_look_t, texture))
    && (offsetof(SPR_ATTR, atrb) == offsetof(sprite_command_look_t, draw_mode))
    && (offsetof(SPR_ATTR, colno) == offsetof(sprite_command_look_t, color))
    && (offsetof(SPR_ATTR, gstb) == offsetof(sprite_command_look_t, gouraud))
    && (offsetof(SPR_ATTR, dir) == offsetof(sprite_command_look_t, ctrl)),
    "SPR_ATTR is not sprite_command_look_t's words");
_Static_assert((sizeof(SPRITE) == SGL_CMD_WORDS * sizeof(uint16_t)) && (offsetof(SPRITE, CTRL) == 0)
    && (offsetof(SPRITE, GRDA) == SGL_CMD_GRDA * sizeof(uint16_t)), "SPRITE is not a command table's 16 words");

/* v(k) for the step in a quarter, k from 0 to 8191: v(0) 2, v(4095) 46334, v(4096) 46341, v(8191) 65536. */
static int32_t
_sgl_hv_step(uint32_t k)
{
	const int32_t add = (k < SGL_HV_HALF_QUARTER) ? SGL_HV_LOW_ADD : SGL_HV_HIGH_ADD;

	return (int32_t)_sgl_sine_quarter_get(k) + add;
}

/* The sine: v(k) in the first quarter, v(8191 - k) in the second, their NOT (-v - 1) in the third and fourth. A
 * quarter goes down the one before it from its last step, so no quarter has a step of its own for the exact
 * quarter turn, and 4000H is 65536 with a cosine of -3.
 *
 * SGL exception: all of it but v(k)'s table, which is ours (math.c's _sgl_sine_quarter_get, gamemath's
 * fix16_sincos_trunc_step(angle, 1, ...) at the join, #576: the true sine truncated, 32768 steps a turn). The 2 and
 * the 1 added, the second quarter's step mirrored one early and the NOT make it differ from ours in 31930 of the
 * 32768 steps, the cosine too (08-12-2026, mpmath against sine_table.inc); sgl_list.py's controls take each out. */
static FIXED
_sgl_hv_sine(uint32_t angle)
{
	const uint32_t i = (angle & SGL_HV_ANGLE_MASK) >> SGL_HV_STEP_SHIFT;
	const uint32_t quarter = i >> SGL_HV_QUARTER_SHIFT;
	const uint32_t k = i & (SGL_HV_QUARTER_STEPS - 1);
	const int32_t v = _sgl_hv_step(((quarter & 1) != 0) ? (SGL_HV_QUARTER_STEPS - 1 - k) : k);

	return (quarter < 2) ? v : ~v;
}

/* The program's texture table, kept by slInitSystem (system.md, "The texture table"): read when a call draws. */
static inline const sprite_command_texture_t *
_sgl_textures(void)
{
	return (const sprite_command_texture_t *)_sgl_system.textures;
}

static inline const sprite_command_look_t *
_sgl_look(const SPR_ATTR *attr)
{
	return (const sprite_command_look_t *)attr;
}

/* SGL's limits: the window the calls are in, its center the local coordinates, with SGL_LIMIT_X and SGL_LIMIT_Y
 * past its edges (sprite.md, "The z that returns 0"). */
static sprite_command_limits_t
_sgl_limits(const sgl_window_t *window)
{
	return (sprite_command_limits_t){
		.left = window->left,
		.top = window->top,
		.right = window->right,
		.bottom = window->bottom,
		.local_x = window->center_x,
		.local_y = window->center_y,
		.margin_x = SGL_LIMIT_X,
		.margin_y = SGL_LIMIT_Y
	};
}

bool
slSetSprite(SPRITE *sprite, FIXED z)
{
	uint16_t * const command = _sgl_list_sprite_take(z);

	if (command == NULL) {
		return false;
	}
	/* As they were given, whatever the command; the 16th word, which the VDP1 doesn't read, isn't written. */
	sprite_command_table_set(command, (const uint16_t *)sprite);

	return true;
}

bool
slDispSprite4P(FIXED *p, FIXED z, SPR_ATTR *attr)
{
	const sgl_window_t * const window = _sgl_list_window();
	const sprite_command_limits_t limits = _sgl_limits(window);

	if (!sprite_command_corners_inside(&limits, p)) {
		return false;
	}

	uint16_t * const command = _sgl_list_sprite_take(z);

	if (command == NULL) {
		return false;
	}
	/* CMDCTRL is dir as it is, the corners each rounded down to a dot. */
	sprite_command_corners_set(command, _sgl_look(attr), _sgl_textures(), p);
	_sgl_list_corners_turn(command, window, false);

	return true;
}

/* SGL exception (#577): the dots a texture's side gains for slDispSpriteHV's turned corners (below). */
#define SGL_HV_EXCEPTION_DOTS	1

/* With a turn (sprite.md, "Any other angle gives a four-corner sprite", #361): liblayer2d's corners (#577), each
 * walked from A by their sides, every product taken to 16.16 and each coordinate rounded down to a dot
 * (SPRITE_TURN_CORNERS_SIDES_16_16, SGL's option), with SGL's exception on the size below; and SGL's sine. The
 * window's limits are compared with the corners to 1/65536 of a dot (sprite.md). */
static bool
_sgl_hv_turned(FIXED *pos, SPR_ATTR *attr, ANGLE angle, const sgl_window_t *window)
{
	const TEXTURE * const texture = &_sgl_system.textures[attr->texno];
	const FIXED sine = _sgl_hv_sine((uint16_t)angle);
	const FIXED cosine = _sgl_hv_sine((uint32_t)(uint16_t)angle + SGL_HV_QUARTER_TURN);
	const uint32_t code = sprite_command_zoom_point(attr->dir, SGL_HV_ZOOM_CENTER_CODE);

	/* A negative scale gives a negative size, which liblayer2d's turn mirrors. //? A size or a product past 32 bits
	 * isn't measured (sprite.md): liblayer2d keeps them in 64 bits until the dot. */
	const sprite_turn_fine_t turn = {
		.x = pos[SGL_POS_X],
		.y = pos[SGL_POS_Y],
		.zoom_point = code,
		.scale_x = pos[SGL_POS_SCALE_X],
		.scale_y = pos[SGL_POS_SCALE_Y],
		.rule = SPRITE_TURN_CORNERS_SIDES_16_16
	};
	sprite_turn_fine_corner_t corner[SGL_CORNERS];

	/* SGL exception: the corners of a texture one dot wider and taller (SGL_HV_EXCEPTION_DOTS). SGL puts B at A plus
	 * the whole scaled size, w, and a middle zoom point at half of it, w / 2, where ST-013-R3 Figure 6.2 (p. 75) has
	 * the last dot at w - 1 and the VDP1's middle dot at (w - 1) / 2, the fraction dropped, which liblayer2d gives.
	 * Its own rule for a side of w + 1 dots gives SGL's: the far corner at (w + 1) - 1 = w, the middle dot at
	 * w / 2, exact since a texture's sides are multiples of 8 (sprite.md; //? one that isn't isn't measured, and
	 * SGL's half towards 0 would differ there). Taken out, sgl_list.py's records differ in 24695 values (08-12-2026,
	 * PC): list_corners_turned 14529 words, list_turns 6735 words and the 65535 angles' SHA-256, list_sprites 2652
	 * words, list_sines 767 sizes, list_z 12 returns. */
	sprite_turn_fine_corners(&turn, texture->Hsize + SGL_HV_EXCEPTION_DOTS, texture->Vsize + SGL_HV_EXCEPTION_DOTS,
	    sine, cosine, corner);

	const sprite_command_limits_t limits = _sgl_limits(window);

	if (!sprite_command_turned_inside(&limits, corner)) {
		return false;
	}

	uint16_t * const command = _sgl_list_sprite_take(pos[SGL_POS_Z]);

	if (command == NULL) {
		return false;
	}
	/* CMDCTRL is dir's low byte with the zoom point's code; the zoom point on the right turns the corners across, at
	 * the bottom down, before the corner inside the window is looked for, each with its bit of CMDCTRL. A negative
	 * scale doesn't change CMDCTRL. */
	sprite_command_turned_set(command, _sgl_look(attr), _sgl_textures(), corner, turn.rule, code,
	    SPRITE_COMMAND_START_ZOOM_SIDE);
	_sgl_list_corners_turn(command, window, false);

	return true;
}

/* Angle 0 is the scaled sprite; any other the four-corner sprite of _sgl_hv_turned. */
bool
slDispSpriteHV(FIXED *pos, SPR_ATTR *attr, ANGLE angle)
{
	const sgl_window_t * const window = _sgl_list_window();

	if (angle != 0) {
		return _sgl_hv_turned(pos, attr, angle, window);
	}

	const sprite_command_limits_t limits = _sgl_limits(window);
	/* SGL exception: x is compared by its whole part, the dot its command gets, and y as it is (sprite.md: 480.99998
	 * across is still in, 624.0 down is the last): one position's two coordinates by two rules, which no fact of the
	 * hardware's asks for. Ours compares the position given, as it compares a turned sprite's corners
	 * (sprite_command_inside). Taken out, sgl_list.py's records differ in 12 returns (list_z's). The scales aren't
	 * looked at. */
	const FIXED whole_x = (FIXED)((uint32_t)pos[SGL_POS_X] & ~(uint32_t)(SGL_FIXED_ONE - 1));

	if (!sprite_command_inside(&limits, whole_x, pos[SGL_POS_Y])) {
		return false;
	}

	uint16_t * const command = _sgl_list_sprite_take(pos[SGL_POS_Z]);

	if (command == NULL) {
		return false;
	}

	const sprite_command_place_t place = {
		.x = pos[SGL_POS_X],
		.y = pos[SGL_POS_Y],
		.scale_x = pos[SGL_POS_SCALE_X],
		.scale_y = pos[SGL_POS_SCALE_Y]
	};

	sprite_command_scaled_set(command, _sgl_look(attr), _sgl_textures(), &place, SGL_HV_ZOOM_CENTER_CODE);

	/* SGL exception: CMDCTRL's command, bits 3 to 0, is dir's XOR 3 (sprite.md), where ours writes the scaled
	 * sprite's, 0001B (ST-013-R3 Table 6.1, p. 71), whatever dir's is: the two agree for 0010B, the four-corner
	 * sprite's, and SGL's XOR turns any other into a command dir didn't name, 0011B, 0111B and 1011B among them,
	 * which Table 6.1 prohibits. Here SGL's command takes ours' place. Taken out, list_sprites differs in 72 CMDCTRL
	 * words (18 calls, each over its frames). */
	command[SGL_CMD_CTRL] ^= (uint16_t)(((attr->dir & SGL_HV_COMM_MASK) ^ SGL_HV_SCALED) ^ SPRITE_COMMAND_COMM_SCALED);

	/* SGL exception: a code in dir's bits 11 to 8 that isn't a zoom point but 0 (1 to 4, 8 and C) goes to CMDCTRL as
	 * it is (sprite.md), where ST-013-R3 6.1 (p. 73) says drawing can't be guaranteed with it: ours gives it the
	 * center, as SGL does with a turn and with 0. Taken out, list_sprites differs in 56 CMDCTRL words (14 calls). */
	const uint32_t code = (attr->dir & SGL_HV_ZOOM_MASK) >> SGL_HV_ZOOM_SHIFT;

	if ((code != 0) && !sprite_command_zoom_point_valid(code)) {
		command[SGL_CMD_CTRL] = (uint16_t)((command[SGL_CMD_CTRL] & ~SGL_HV_ZOOM_MASK)
		    | (attr->dir & SGL_HV_ZOOM_MASK));
	}

	return true;
}
