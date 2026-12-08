/**
 *    Name:         sprite.c
 *    Description:  SGL's sprite module (#18, #271, #401): slSetSprite, slDispSprite4P and slDispSpriteHV, from
 *                  spec/sgl/sprite.md
 *    Version:      0.3.0
 *    Created:      30-11-2026
 *    Modified:     02-12-2026 (0.2.0: slDispSpriteHV with a turn, by #361's sine and rounding, #401)
 *                  07-12-2026 (0.3.0: the command built in its SpriteBuf entry, the words it doesn't write kept, #509)
 *    Author:       Sebastian Toyos
 *
 *    Each call makes its command in its entry of the frame's half of SpriteBuf (list.c), from the half's end: a
 *    SPRITE, a SPR_ATTR and the FIXED array can change as soon as the call returns. The words a call doesn't write
 *    keep what the entry held (sprite.md, "Where a command is built", #386 item 12): CMDLINK in all but
 *    slSetSprite's, and XC, YC, XD and YD in slDispSpriteHV's scaled sprite. Each one returns 1 when the command is
 *    in the list and 0 when it isn't. sdk/tests/sgl_list.py checks them against the records.
 */

#include <stddef.h>
#include <stdint.h>

#include "sgl_internal.h"
#include "list_internal.h"

/* How far past the window's edges a coordinate can be, across and up or down. //? Measured with 320x224 only,
 * so whether they follow the screen isn't known (sprite.md). */
#define SGL_LIMIT_X	320
#define SGL_LIMIT_Y	512

/* slDispSpriteHV's CMDCTRL (sprite.md): dir's low byte, with dir 0002 turned into the scaled sprite, and dir's
 * bits 11 to 8, the zoom point, whose A is the center. */
#define SGL_HV_DIR_MASK		0x00FF
#define SGL_HV_SCALED		0x0003
#define SGL_HV_ZOOM_MASK	0x0F00
#define SGL_HV_ZOOM_CENTER	0x0A00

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

/* The zoom point's code with a turn (sprite.md): bits 1-0 its column (1 left, 2 middle, 3 right) and bits 3-2 its
 * row (1 top, 2 middle, 3 bottom); a code with either at 0 (0 to 4, 8, C) is invalid and is the center's, A. */
#define SGL_HV_ZOOM_SHIFT	8
#define SGL_HV_ZOOM_CODE_MASK	0x0F
#define SGL_HV_ZOOM_COLUMN_MASK	0x03
#define SGL_HV_ZOOM_ROW_SHIFT	2
#define SGL_HV_ZOOM_CENTER_CODE	0x0A
#define SGL_HV_ZOOM_NEAR	1
#define SGL_HV_ZOOM_FAR		3

/* v(k) for the step in a quarter, k from 0 to 8191: v(0) 2, v(4095) 46334, v(4096) 46341, v(8191) 65536. */
static int32_t
_sgl_hv_step(uint32_t k)
{
	const int32_t add = (k < SGL_HV_HALF_QUARTER) ? SGL_HV_LOW_ADD : SGL_HV_HIGH_ADD;

	return (int32_t)_sgl_sine_quarter_get(k) + add;
}

/* The sine: v(k) in the first quarter, v(8191 - k) in the second, their NOT (-v - 1) in the third and fourth. A
 * quarter goes down the one before it from its last step, so no quarter has a step of its own for the exact
 * quarter turn, and 4000H is 65536 with a cosine of -3. */
static FIXED
_sgl_hv_sine(uint32_t angle)
{
	const uint32_t i = (angle & SGL_HV_ANGLE_MASK) >> SGL_HV_STEP_SHIFT;
	const uint32_t quarter = i >> SGL_HV_QUARTER_SHIFT;
	const uint32_t k = i & (SGL_HV_QUARTER_STEPS - 1);
	const int32_t v = _sgl_hv_step(((quarter & 1) != 0) ? (SGL_HV_QUARTER_STEPS - 1 - k) : k);

	return (quarter < 2) ? v : ~v;
}

/* [a]: a 16.16 product divided by 65536 and rounded down, as 64 bits (sprite.md). */
static int64_t
_sgl_hv_product(int64_t a, FIXED b)
{
	return (a * b) >> SGL_FIXED_SHIFT;
}

static bool
_sgl_x_allowed(int64_t x, const sgl_window_t *window)
{
	const int64_t first = window->left - window->center_x - SGL_LIMIT_X;
	const int64_t last = window->right + 1 - window->center_x + SGL_LIMIT_X;

	return (x >= first * SGL_FIXED_ONE) && (x <= last * SGL_FIXED_ONE);
}

static bool
_sgl_y_allowed(int64_t y, const sgl_window_t *window)
{
	const int64_t first = window->top - window->center_y - SGL_LIMIT_Y;
	const int64_t last = window->bottom + 1 - window->center_y + SGL_LIMIT_Y;

	return (y >= first * SGL_FIXED_ONE) && (y <= last * SGL_FIXED_ONE);
}

/* A whole dot, rounded down. */
static uint16_t
_sgl_dot(FIXED value)
{
	return (uint16_t)((uint32_t)value >> SGL_FIXED_SHIFT);
}

/* The sprite's command in the frame's list at z, with its 16th word 0 and the others as its entry held them, or
 * NULL when its z or MaxPolygons refuses it. The key is the whole part of z less the near plane. */
static uint16_t *
_sgl_sprite_add(FIXED z, const sgl_window_t *window)
{
	const FIXED near = _sgl_list_near_plane();

	if ((z <= near) || (z > _sgl_list_far_plane(window, near))) {
		return NULL;
	}

	return _sgl_list_sprite_take(_sgl_dot(z - near));
}

/* The words slDispSprite4P and slDispSpriteHV share. The table's entry is read here, when it draws (system.md,
 * "The texture table"). */
static void
_sgl_sprite_attributes(uint16_t *command, const SPR_ATTR *attr)
{
	const TEXTURE * const texture = &_sgl_system.textures[attr->texno];

	command[SGL_CMD_PMOD] = attr->atrb;
	command[SGL_CMD_COLR] = attr->colno;
	command[SGL_CMD_SRCA] = texture->CGadr;
	command[SGL_CMD_SIZE] = texture->HVsize;
	command[SGL_CMD_GRDA] = attr->gstb;
}

bool
slSetSprite(SPRITE *sprite, FIXED z)
{
	uint16_t * const command = _sgl_sprite_add(z, _sgl_list_window());

	if (command == NULL) {
		return false;
	}

	/* As they were given, whatever the command; the word the VDP1 doesn't read stays 0. */
	command[SGL_CMD_CTRL] = sprite->CTRL;
	command[SGL_CMD_LINK] = sprite->LINK;
	command[SGL_CMD_PMOD] = sprite->PMOD;
	command[SGL_CMD_COLR] = sprite->COLR;
	command[SGL_CMD_SRCA] = sprite->SRCA;
	command[SGL_CMD_SIZE] = sprite->SIZE;
	command[SGL_CMD_XA] = (uint16_t)sprite->XA;
	command[SGL_CMD_YA] = (uint16_t)sprite->YA;
	command[SGL_CMD_XB] = (uint16_t)sprite->XB;
	command[SGL_CMD_YB] = (uint16_t)sprite->YB;
	command[SGL_CMD_XC] = (uint16_t)sprite->XC;
	command[SGL_CMD_YC] = (uint16_t)sprite->YC;
	command[SGL_CMD_XD] = (uint16_t)sprite->XD;
	command[SGL_CMD_YD] = (uint16_t)sprite->YD;
	command[SGL_CMD_GRDA] = sprite->GRDA;

	return true;
}

bool
slDispSprite4P(FIXED *p, FIXED z, SPR_ATTR *attr)
{
	const sgl_window_t * const window = _sgl_list_window();

	for (uint32_t k = 0; k < SGL_CORNERS; k++) {
		if (!_sgl_x_allowed(p[k * 2], window) || !_sgl_y_allowed(p[k * 2 + 1], window)) {
			return false;
		}
	}

	uint16_t * const command = _sgl_sprite_add(z, window);

	if (command == NULL) {
		return false;
	}

	command[SGL_CMD_CTRL] = attr->dir;
	_sgl_sprite_attributes(command, attr);
	for (uint32_t k = 0; k < SGL_CORNERS * 2; k++) {
		command[SGL_CMD_XA + k] = _sgl_dot(p[k]);
	}
	_sgl_list_corners_turn(command, window);

	return true;
}

/* A scaled size, less 1 and never below 0. //? One too large for the VDP1 isn't measured. */
static uint16_t
_sgl_scaled_size(uint16_t size, FIXED scale)
{
	const int64_t magnitude = (scale < 0) ? -(int64_t)scale : scale;
	const int64_t dots = (size * magnitude) >> SGL_FIXED_SHIFT;

	return (dots > 0) ? (uint16_t)(dots - 1) : 0;
}

/* With a turn (sprite.md, "Any other angle gives a four-corner sprite", #361): the scaled size w x h turned
 * around the zoom point (px, py), each product rounded down on its own, then each coordinate to a dot. */
static bool
_sgl_hv_turned(FIXED *pos, SPR_ATTR *attr, ANGLE angle, const sgl_window_t *window)
{
	const TEXTURE * const texture = &_sgl_system.textures[attr->texno];
	const FIXED sine = _sgl_hv_sine((uint16_t)angle);
	const FIXED cosine = _sgl_hv_sine((uint32_t)(uint16_t)angle + SGL_HV_QUARTER_TURN);

	uint32_t code = (attr->dir >> SGL_HV_ZOOM_SHIFT) & SGL_HV_ZOOM_CODE_MASK;
	uint32_t column = code & SGL_HV_ZOOM_COLUMN_MASK;
	uint32_t row = code >> SGL_HV_ZOOM_ROW_SHIFT;

	if ((column == 0) || (row == 0)) {
		code = SGL_HV_ZOOM_CENTER_CODE;
		column = code & SGL_HV_ZOOM_COLUMN_MASK;
		row = code >> SGL_HV_ZOOM_ROW_SHIFT;
	}

	/* A negative scale gives a negative size. Half a size is exact for a side that is a multiple of 8 (sprite.md):
	 * //? one that isn't isn't measured, and is halved towards 0 here. */
	const int64_t w = (int64_t)texture->Hsize * pos[SGL_POS_SCALE_X];
	const int64_t h = (int64_t)texture->Vsize * pos[SGL_POS_SCALE_Y];
	const int64_t px = (w * (int64_t)(column - SGL_HV_ZOOM_NEAR)) / 2;
	const int64_t py = (h * (int64_t)(row - SGL_HV_ZOOM_NEAR)) / 2;

	/* //? A size or a product past 32 bits isn't measured (sprite.md): here they are 64 bits until the dot. */
	int64_t corner[SGL_CORNERS][2];

	corner[0][0] = pos[SGL_POS_X] + _sgl_hv_product(py, sine) - _sgl_hv_product(px, cosine);
	corner[0][1] = pos[SGL_POS_Y] - _sgl_hv_product(px, sine) - _sgl_hv_product(py, cosine);
	corner[1][0] = corner[0][0] + _sgl_hv_product(w, cosine);
	corner[1][1] = corner[0][1] + _sgl_hv_product(w, sine);
	corner[3][0] = corner[0][0] - _sgl_hv_product(h, sine);
	corner[3][1] = corner[0][1] + _sgl_hv_product(h, cosine);
	corner[2][0] = corner[1][0] - _sgl_hv_product(h, sine);
	corner[2][1] = corner[1][1] + _sgl_hv_product(h, cosine);

	for (uint32_t k = 0; k < SGL_CORNERS; k++) {
		if (!_sgl_x_allowed(corner[k][0], window) || !_sgl_y_allowed(corner[k][1], window)) {
			return false;
		}
	}

	uint16_t * const command = _sgl_sprite_add(pos[SGL_POS_Z], window);

	if (command == NULL) {
		return false;
	}

	command[SGL_CMD_CTRL] = (uint16_t)((attr->dir & SGL_HV_DIR_MASK) | (code << SGL_HV_ZOOM_SHIFT));
	_sgl_sprite_attributes(command, attr);
	for (uint32_t k = 0; k < SGL_CORNERS; k++) {
		command[SGL_CMD_XA + k * 2] = _sgl_dot((FIXED)corner[k][0]);
		command[SGL_CMD_YA + k * 2] = _sgl_dot((FIXED)corner[k][1]);
	}

	/* The zoom point on the right turns the corners across, at the bottom down, before the corner inside the
	 * window is looked for, each with its bit of CMDCTRL. A negative scale doesn't change CMDCTRL. */
	if (column == SGL_HV_ZOOM_FAR) {
		_sgl_words_swap(command, SGL_CMD_XA, SGL_CMD_XB);
		_sgl_words_swap(command, SGL_CMD_XD, SGL_CMD_XC);
		command[SGL_CMD_CTRL] ^= SGL_CTRL_FLIP_ACROSS;
	}
	if (row == SGL_HV_ZOOM_FAR) {
		_sgl_words_swap(command, SGL_CMD_XA, SGL_CMD_XD);
		_sgl_words_swap(command, SGL_CMD_XB, SGL_CMD_XC);
		command[SGL_CMD_CTRL] ^= SGL_CTRL_FLIP_DOWN;
	}
	_sgl_list_corners_turn(command, window);

	return true;
}

/* Angle 0 is the scaled sprite; any other the four-corner sprite of _sgl_hv_turned. */
bool
slDispSpriteHV(FIXED *pos, SPR_ATTR *attr, ANGLE angle)
{
	const sgl_window_t * const window = _sgl_list_window();
	const FIXED scale_x = pos[SGL_POS_SCALE_X];
	const FIXED scale_y = pos[SGL_POS_SCALE_Y];

	if (angle != 0) {
		return _sgl_hv_turned(pos, attr, angle, window);
	}

	/* x by its whole part, y as it is, and the scales aren't looked at. */
	const FIXED whole_x = (FIXED)((uint32_t)pos[SGL_POS_X] & ~(uint32_t)(SGL_FIXED_ONE - 1));

	if (!_sgl_x_allowed(whole_x, window) || !_sgl_y_allowed(pos[SGL_POS_Y], window)) {
		return false;
	}

	uint16_t * const command = _sgl_sprite_add(pos[SGL_POS_Z], window);

	if (command == NULL) {
		return false;
	}

	const TEXTURE * const texture = &_sgl_system.textures[attr->texno];
	uint16_t zoom = attr->dir & SGL_HV_ZOOM_MASK;

	if (zoom == 0) {
		zoom = SGL_HV_ZOOM_CENTER;
	}

	command[SGL_CMD_CTRL] = (uint16_t)(((attr->dir & SGL_HV_DIR_MASK) ^ SGL_HV_SCALED) | zoom);
	if (scale_x < 0) {
		command[SGL_CMD_CTRL] ^= SGL_CTRL_FLIP_ACROSS;
	}
	if (scale_y < 0) {
		command[SGL_CMD_CTRL] ^= SGL_CTRL_FLIP_DOWN;
	}
	_sgl_sprite_attributes(command, attr);
	command[SGL_CMD_XA] = _sgl_dot(pos[SGL_POS_X]);
	command[SGL_CMD_YA] = _sgl_dot(pos[SGL_POS_Y]);
	command[SGL_CMD_XB] = _sgl_scaled_size(texture->Hsize, scale_x);
	command[SGL_CMD_YB] = _sgl_scaled_size(texture->Vsize, scale_y);

	return true;
}
