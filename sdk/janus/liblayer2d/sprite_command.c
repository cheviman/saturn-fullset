/**
 *    Name:         sprite_command.c
 *    Description:  A sprite's command table words from what the program gives (#587, #484): the implementation of
 *                  sprite_command.h, whose header has the rules. Only <stdbool.h>, <stdint.h>, vdp1/corners.h and
 *                  sprite_turn_fine.h are included, so the PC builds it as it is.
 *    Version:      0.1.1
 *    Created:      09-12-2026
 *    Modified:     21-12-2026 (0.1.1: a corner's limits worked out once, in 32 bits, #929);
 *                  09-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>

#include <vdp1/corners.h>

#include "sprite_command.h"
#include "sprite_turn_fine.h"

// A zoom point's code in CMDCTRL's ZP, bits 11-8 (6.1, p. 70): a code past 4 bits would reach END and JP.
#define SPRITE_COMMAND_ZP(code)	((uint16_t)(((code) << SPRITE_COMMAND_ZP_SHIFT) & SPRITE_COMMAND_ZP_MASK))

// One axis of sprite_command_inside's limits as 16.16 in int32_t: first and last, both inside. A limit past what 16.16
// holds is its end, as no corner is past that; false when the range is all beyond it, where no corner is.
static bool
_range(int32_t from, int32_t to, int32_t local, int32_t margin, int32_t *first, int32_t *last)
{
	const int32_t first_dot = from - local - margin;
	const int32_t last_dot = to + 1 - local + margin;

	if ((first_dot > INT16_MAX) || (last_dot < INT16_MIN)) {
		return false;
	}

	*first = (first_dot < INT16_MIN) ? INT32_MIN : (first_dot * (INT32_C(1) << SPRITE_TURN_FINE_SHIFT));
	*last = (last_dot > INT16_MAX) ? INT32_MAX : (last_dot * (INT32_C(1) << SPRITE_TURN_FINE_SHIFT));

	return true;
}

bool
sprite_command_corners_inside(const sprite_command_limits_t *limits, const int32_t *corners)
{
	int32_t first_x;
	int32_t last_x;
	int32_t first_y;
	int32_t last_y;

	// sprite_command_inside's four limits, worked out once and in 32 bits, which the corners have (#929).
	if (!_range(limits->left, limits->right, limits->local_x, limits->margin_x, &first_x, &last_x) ||
	    !_range(limits->top, limits->bottom, limits->local_y, limits->margin_y, &first_y, &last_y)) {
		return false;
	}

	for (uint32_t k = VDP1_CORNERS_A; k < VDP1_CORNERS_COUNT; k++) {
		const int32_t x = corners[k * VDP1_CORNERS_WORDS];
		const int32_t y = corners[k * VDP1_CORNERS_WORDS + SPRITE_COMMAND_Y];

		if ((x < first_x) || (x > last_x) || (y < first_y) || (y > last_y)) {
			return false;
		}
	}

	return true;
}

bool
sprite_command_turned_inside(const sprite_command_limits_t *limits, const sprite_turn_fine_corner_t *corners)
{
	for (uint32_t k = VDP1_CORNERS_A; k < VDP1_CORNERS_COUNT; k++) {
		if (!sprite_command_inside(limits, corners[k].x, corners[k].y)) {
			return false;
		}
	}

	return true;
}

uint16_t
sprite_command_scaled_size(uint16_t size, int32_t scale)
{
	// |scale| in 64 bits: -2^31's size is 2^31, and size times it is under 2^47.
	const int64_t magnitude = (scale < 0) ? -(int64_t)scale : (int64_t)scale;
	const int64_t dots = ((int64_t)size * magnitude) >> SPRITE_TURN_FINE_SHIFT;

	return (dots > 0) ? (uint16_t)(dots - 1) : 0;
}

void
sprite_command_table_set(uint16_t *command, const uint16_t *table)
{
	for (uint32_t w = 0; w < SPRITE_COMMAND_READ_WORDS; w++) {
		command[w] = table[w];
	}
}

void
sprite_command_character_set(uint16_t *command, const sprite_command_look_t *look,
    const sprite_command_texture_t *table)
{
	const sprite_command_texture_t * const texture = &table[look->texture];

	command[SPRITE_COMMAND_PMOD_WORD] = look->draw_mode;
	command[SPRITE_COMMAND_COLR_WORD] = look->color;
	command[SPRITE_COMMAND_SRCA_WORD] = texture->address;
	command[SPRITE_COMMAND_SIZE_WORD] = texture->size;
	command[SPRITE_COMMAND_GRDA_WORD] = look->gouraud;
}

void
sprite_command_corners_set(uint16_t *command, const sprite_command_look_t *look,
    const sprite_command_texture_t *table, const int32_t *corners)
{
	command[VDP1_CORNERS_CTRL_WORD] = look->ctrl;
	sprite_command_character_set(command, look, table);
	for (uint32_t w = 0; w < VDP1_CORNERS_COUNT * VDP1_CORNERS_WORDS; w++) {
		command[VDP1_CORNERS_XA_WORD + w] = sprite_command_dot(corners[w]);
	}
}

void
sprite_command_scaled_set(uint16_t *command, const sprite_command_look_t *look,
    const sprite_command_texture_t *table, const sprite_command_place_t *place, uint32_t zoom_otherwise)
{
	const sprite_command_texture_t * const texture = &table[look->texture];
	const uint32_t zoom = sprite_command_zoom_point(look->ctrl, zoom_otherwise);
	uint16_t ctrl = (uint16_t)((look->ctrl & SPRITE_COMMAND_LOW_BYTE & ~SPRITE_COMMAND_COMM_MASK)
	    | SPRITE_COMMAND_COMM_SCALED | SPRITE_COMMAND_ZP(zoom));

	// A negative scale mirrors its axis: the character read the other way (Figure 6.4, p. 77).
	if (place->scale_x < 0) {
		ctrl ^= VDP1_CORNERS_DIR_ACROSS;
	}
	if (place->scale_y < 0) {
		ctrl ^= VDP1_CORNERS_DIR_DOWN;
	}

	command[VDP1_CORNERS_CTRL_WORD] = ctrl;
	sprite_command_character_set(command, look, table);
	command[VDP1_CORNERS_XA_WORD] = sprite_command_dot(place->x);
	command[VDP1_CORNERS_XA_WORD + SPRITE_COMMAND_Y] = sprite_command_dot(place->y);
	command[SPRITE_COMMAND_XB_WORD] = sprite_command_scaled_size(texture->width, place->scale_x);
	command[SPRITE_COMMAND_YB_WORD] = sprite_command_scaled_size(texture->height, place->scale_y);
}

void
sprite_command_zoom_start(uint16_t *command, uint32_t zoom_point)
{
	const uint32_t column = zoom_point & SPRITE_COMMAND_ZOOM_PLACE_MASK;
	const uint32_t row = (zoom_point >> SPRITE_COMMAND_ZOOM_ROW_SHIFT) & SPRITE_COMMAND_ZOOM_PLACE_MASK;

	// Across first, then down: C, both, is the two turns, which commute (vdp1_corners_start_at).
	if (column == SPRITE_COMMAND_ZOOM_FAR) {
		vdp1_corners_start_at(command, VDP1_CORNERS_B);
	}
	if (row == SPRITE_COMMAND_ZOOM_FAR) {
		vdp1_corners_start_at(command, VDP1_CORNERS_D);
	}
}

void
sprite_command_turned_set(uint16_t *command, const sprite_command_look_t *look,
    const sprite_command_texture_t *table, const sprite_turn_fine_corner_t *corners, sprite_turn_corners_rule_t rule,
    uint32_t zoom_point, sprite_command_start_t start)
{
	command[VDP1_CORNERS_CTRL_WORD] = (uint16_t)((look->ctrl & SPRITE_COMMAND_LOW_BYTE)
	    | SPRITE_COMMAND_ZP(zoom_point));
	sprite_command_character_set(command, look, table);
	for (uint32_t k = VDP1_CORNERS_A; k < VDP1_CORNERS_COUNT; k++) {
		command[VDP1_CORNERS_XA_WORD + k * VDP1_CORNERS_WORDS] = (uint16_t)sprite_turn_fine_dot(rule, corners[k].x);
		command[VDP1_CORNERS_XA_WORD + k * VDP1_CORNERS_WORDS + SPRITE_COMMAND_Y] =
		    (uint16_t)sprite_turn_fine_dot(rule, corners[k].y);
	}
	if (start == SPRITE_COMMAND_START_ZOOM_SIDE) {
		sprite_command_zoom_start(command, zoom_point);
	}
}
