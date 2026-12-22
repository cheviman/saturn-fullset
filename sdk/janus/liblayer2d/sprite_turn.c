/**
 *    Name:         sprite_turn.c
 *    Description:  A sprite scaled, flipped and turned about its zoom point (#573, #484): the implementation of
 *                  sprite_turn.h, whose header has the corners and their rule: the arithmetic is
 *                  sprite_turn_fine.c's, here in whole dots.
 *    Version:      0.2.1
 *    Created:      08-12-2026
 *    Modified:     21-12-2026 (0.2.1: a game's turns in 32 bits, sprite_turn_fine_dots, #929);
 *                  08-12-2026 (0.2.0: over sprite_turn_fine.c, with the turn's rule, #577)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdint.h>

#include <gamemath/fix16/fix16_trig.h>
#include <vdp1/corners.h>

#include "sprite_turn.h"

// A dot in whole dots as a fix16_t, the fine units of sprite_turn_fine.h.
#define SPRITE_TURN_DOT_FINE		(INT32_C(1) << SPRITE_TURN_FINE_SHIFT)

// A corner's dot by the turn's rule, which must fit int16_t (sprite_turn.h).
static int16_t
_dot(sprite_turn_corners_rule_t rule, int64_t fine)
{
	const int64_t dot = sprite_turn_fine_dot(rule, fine);

	assert((dot >= INT16_MIN) && (dot <= INT16_MAX) && "sprite_turn: a corner is outside int16_t");

	return (int16_t)dot;
}

void
sprite_turn_corners_sincos(const sprite_turn_t *turn, uint16_t width, uint16_t height, fix16_t sine,
    fix16_t cosine, int16_vec2_t *corners)
{
	assert((turn != NULL) && (corners != NULL));
	assert((width > 0) && (height > 0) && "sprite_turn: a character has no dots");

	const sprite_turn_fine_t fine = {
		.x = (int32_t)turn->position.x * SPRITE_TURN_DOT_FINE,
		.y = (int32_t)turn->position.y * SPRITE_TURN_DOT_FINE,
		.zoom_point = (uint32_t)turn->zoom_point,
		.scale_x = turn->scale_x,
		.scale_y = turn->scale_y,
		.rule = turn->rule
	};
	int32_t dots[VDP1_CORNERS_COUNT * 2];

	if (sprite_turn_fine_dots(&fine, width, height, sine, cosine, dots)) {
		for (uint32_t k = 0; k < VDP1_CORNERS_COUNT; k++) {
			const int32_t x = dots[k * 2];
			const int32_t y = dots[(k * 2) + 1];

			assert((x == (int16_t)x) && (y == (int16_t)y) && "sprite_turn: a corner is outside int16_t");
			corners[k].x = (int16_t)x;
			corners[k].y = (int16_t)y;
		}

		return;
	}

	sprite_turn_fine_corner_t fine_corners[VDP1_CORNERS_COUNT];

	sprite_turn_fine_corners(&fine, width, height, sine, cosine, fine_corners);
	for (uint32_t k = 0; k < VDP1_CORNERS_COUNT; k++) {
		corners[k].x = _dot(turn->rule, fine_corners[k].x);
		corners[k].y = _dot(turn->rule, fine_corners[k].y);
	}
}

void
sprite_turn_corners(const sprite_turn_t *turn, uint16_t width, uint16_t height, int16_vec2_t *corners)
{
	assert(turn != NULL);

	fix16_t sine;
	fix16_t cosine;

	fix16_sincos(turn->angle, &sine, &cosine);
	sprite_turn_corners_sincos(turn, width, height, sine, cosine, corners);
}

void
sprite_turn_add(const draw_list_sprite_t *sprite, const sprite_turn_t *turn, uint16_t depth)
{
	assert(sprite != NULL);

	draw_list_sprite_t turned = *sprite;

	turned.form = DRAW_LIST_FORM_DISTORTED;
	turned.zoom_point = VDP1_CMDT_ZOOM_POINT_NONE;
	sprite_turn_corners(turn, sprite->width, sprite->height, turned.points);
	draw_list_sprite_add(&turned, depth);
}
