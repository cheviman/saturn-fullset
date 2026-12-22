/**
 *    Name:         polygon.c
 *    Description:  drawTriangle and drawQuad (#872): a scene of both, wholly on the screen, cut by its sides and past
 *                  it, some with the camera, which polygon.py reads from this file and checks dot by dot against the
 *                  shapes' own geometry. DIRECT 1 draws the same corners with liblayer2d's draw_list_shape_add: the
 *                  frame must be the same. CONTROL 1 moves one corner 4 dots, which polygon.py must see.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>

#include <draw_list.h>

#ifndef DIRECT
#define DIRECT		0
#endif

#ifndef CONTROL
#define CONTROL		0
#endif

// polygon.py reads these rows: corners in the world, 3 or 4 of them, the camera and the colour's three channels.
typedef struct {
	int corners;
	int at[8];
	int camera_x;
	int camera_y;
	Color color;
} shape_t;

static const shape_t _shapes[] = {
	{ 3, { 40, 20, 20, 60, 60, 60 }, 0, 0, COLOR_RGB(31, 0, 0) },
	{ 3, { 80, 20, 140, 30, 100, 70 }, 0, 0, COLOR_RGB(0, 31, 0) },
	{ 3, { 160, 60, 160, 20, 210, 60 }, 0, 0, COLOR_RGB(0, 0, 31) },
	{ 3, { 300, 30, 340, 50, 290, 70 }, 0, 0, COLOR_RGB(31, 31, 0) },
	{ 3, { 1030, 1200, 1010, 1215, 1050, 1240 }, 1000, 1100, COLOR_RGB(0, 31, 31) },
	{ 3, { -100, 10, -20, 40, -60, 90 }, 0, 0, COLOR_RGB(31, 0, 31) },
	{ 4, { 100, 90, 130, 115, 100, 140, 70, 115 }, 0, 0, COLOR_RGB(31, 16, 0) },
	{ 4, { 150, 90, 220, 95, 210, 140, 140, 130 }, 0, 0, COLOR_RGB(16, 31, 16) },
	{ 4, { 240, 90, 240, 130, 280, 130, 280, 90 }, 0, 0, COLOR_RGB(31, 31, 31) },
	{ 4, { 120, 200, 180, 170, 200, 240, 110, 250 }, 0, 0, COLOR_RGB(16, 16, 31) },
	{ 4, { 5020, 5010, 5060, 5020, 5050, 5050, 5010, 5040 }, 4800, 4860, COLOR_RGB(31, 16, 16) }
};

void
main(void)
{
	initGame();
	clearBackground(COLOR_BLACK);

	for (;;) {
		for (unsigned int i = 0; i < (sizeof(_shapes) / sizeof(_shapes[0])); i++) {
			const shape_t * const s = &_shapes[i];
			const int * const p = s->at;
			const int moved = (CONTROL && (i == 0)) ? 4 : 0;

			if (DIRECT) {
				draw_list_shape_t shape = { .kind = DRAW_LIST_SHAPE_POLYGON, .color = s->color };
				bool out = true;

				for (int k = 0; k < 4; k++) {
					const int from = ((s->corners == 3) && (k == 3)) ? 2 : k;

					shape.points[k].x = (int16_t)(p[2 * from] - s->camera_x);
					shape.points[k].y = (int16_t)(p[(2 * from) + 1] - s->camera_y);
					out = out && (shape.points[k].x < 0);
				}
				if (!out) {
					draw_list_shape_add(&shape, GAME_DEPTH);
				}
				continue;
			}

			beginCamera((Camera){ .x = s->camera_x, .y = s->camera_y });
			if (s->corners == 3) {
				drawTriangle(p[0], p[1], p[2] + moved, p[3], p[4], p[5], s->color);
			} else {
				drawQuad(p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], s->color);
			}
			endCamera();
		}
		endFrame();
	}
}
