/**
 *    Name:         mixed.c
 *    Description:  libgame2d beside the layers under it (#46): liblayer2d's shapes under, between and over what it
 *                  draws, in one list, and a colour offset in the VDP2's registers, which endFrame must commit.
 *                  features.py has what the frame must be.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <string.h>

#include <janus.h>

#include <draw_list.h>
#include <fade.h>
#include <game2d.h>

// What features.py's control disc changes: the shape that goes under everything then goes over it.
#ifndef UNDER
#define UNDER (GAME_DEPTH + 1)
#endif
#define OVER (GAME_DEPTH - 1)

// The colour offset of the background: 64 of 255 more red and 64 less green (8 and 8 of 31).
#define OFFSET_STEPS 1
#define OFFSET_RED 64
#define OFFSET_GREEN (-64)

// liblayer2d's own polygon, as a game would add it.
static void
_shape_add(int x, int y, int width, int height, uint16_t color, uint16_t depth)
{
	draw_list_shape_t shape;

	memset(&shape, 0, sizeof(shape));
	shape.kind = DRAW_LIST_SHAPE_POLYGON;
	shape.points[0] = (int16_vec2_t){ .x = x, .y = y };
	shape.points[1] = (int16_vec2_t){ .x = x + width - 1, .y = y };
	shape.points[2] = (int16_vec2_t){ .x = x + width - 1, .y = y + height - 1 };
	shape.points[3] = (int16_vec2_t){ .x = x, .y = y + height - 1 };
	shape.color = color;
	draw_list_shape_add(&shape, depth);
}

void
main(void)
{
	const vdp2_scrn_coff_rgb_t offset = { .r = OFFSET_RED, .g = OFFSET_GREEN, .b = 0 };
	fade_t fade;

	initGame();
	fade_start(&fade, VDP2_SCRN_BACK, VDP2_SCRN_COFF_A, &FADE_RGB_NONE, &offset, OFFSET_STEPS);
	fade_step(&fade);

	while (true) {
		clearBackground(COLOR_RGB(16, 8, 4));

		// Added after the rectangle, and under it.
		drawRectangle(20, 20, 40, 40, COLOR_RED);
		_shape_add(10, 10, 60, 60, COLOR_GREEN, UNDER);

		// Between two rectangles, in the order of the calls.
		drawRectangle(100, 20, 40, 40, COLOR_RED);
		_shape_add(120, 30, 40, 20, COLOR_BLUE, GAME_DEPTH);
		drawRectangle(110, 36, 60, 6, COLOR_WHITE);

		// Added before the rectangle, and over it.
		_shape_add(180, 20, 40, 40, COLOR_YELLOW, OVER);
		drawRectangle(200, 30, 40, 20, COLOR_RED);

		endFrame();
	}
}
