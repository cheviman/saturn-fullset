/**
 *    Name:         sprite.c
 *    Description:  SGL's sprite module (#18, #271): slSetSprite, slDispSprite4P and slDispSpriteHV without a turn,
 *                  from spec/sgl/sprite.md
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Each call makes its command and takes its slot of the frame's list (list.c), which keeps its own copy: a
 *    SPRITE, a SPR_ATTR and the FIXED array can change as soon as the call returns. Each one returns 1 when the
 *    command is in the list and 0 when it isn't. sdk/tests/sgl_list.py checks them against the records.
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

static bool
_sgl_x_allowed(FIXED x, const sgl_window_t *window)
{
	const int64_t first = window->left - window->center_x - SGL_LIMIT_X;
	const int64_t last = window->right + 1 - window->center_x + SGL_LIMIT_X;

	return (x >= first * SGL_FIXED_ONE) && (x <= last * SGL_FIXED_ONE);
}

static bool
_sgl_y_allowed(FIXED y, const sgl_window_t *window)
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

/* The sprite's command in the frame's list at z, with its 16 words at 0, or NULL when its z or MaxPolygons
 * refuses it. The key is the whole part of z less the near plane. */
static uint16_t *
_sgl_sprite_add(FIXED z, const sgl_window_t *window)
{
	const FIXED near = _sgl_list_near_plane();

	if ((z <= near) || (z > _sgl_list_far_plane(window, near))) {
		return NULL;
	}

	sgl_slot_t * const slot = _sgl_list_take(1, 0);

	if (slot == NULL) {
		return NULL;
	}

	slot->kind = SGL_SLOT_COMMAND;
	slot->key = _sgl_dot(z - near);
	for (uint32_t k = 0; k < SGL_CMD_WORDS; k++) {
		slot->as.command[k] = 0;
	}

	return slot->as.command;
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

/* Angle 0 alone, the scaled sprite. //? With any other angle SGL draws a four-corner sprite with a sine spec/
 * doesn't give (#361): the one it has for the corners measured isn't exact, so nothing is drawn and it returns 0
 * here, as for a sprite that can't be drawn. */
bool
slDispSpriteHV(FIXED *pos, SPR_ATTR *attr, ANGLE angle)
{
	const sgl_window_t * const window = _sgl_list_window();
	const FIXED scale_x = pos[SGL_POS_SCALE_X];
	const FIXED scale_y = pos[SGL_POS_SCALE_Y];

	if (angle != 0) {
		return false;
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
