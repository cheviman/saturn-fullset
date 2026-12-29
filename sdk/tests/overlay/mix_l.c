/**
 *    Name:         mix_l.c
 *    Description:  The overlay test's overlay MIXL (#1167): C and assembly with a library of its own, liblayer2d.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <layer2d/sprite_turn.h>

#include "mix_test.h"

extern uint32_t mix_l_asm(uint32_t x);

static uint32_t _count = MIX_TEST_L_COUNT;

uint32_t
mixl_run(uint32_t x)
{
	_count++;

	return overlay_test_mix(mix_l_asm(x), _count);
}

uint32_t
mixl_turn(void)
{
	int16_vec2_t corners[4] = { 0 };
	const sprite_turn_t turn = {
		.position = INT16_VEC2_INITIALIZER(100, 100),
		.zoom_point = VDP1_CMDT_ZOOM_POINT_CENTER,
		.scale_x = FIX16(1.0),
		.scale_y = FIX16(1.0)
	};

	sprite_turn_corners(&turn, 16, 16, corners);

	return (corners[1].x > corners[0].x) && (corners[3].y > corners[0].y);
}
