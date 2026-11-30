/**
 *    Name:         logic.c
 *    Description:  libgame2d's scenes, actions and collisions (#46): the program writes on the screen what happened,
 *                  and features.py works out what it must say. Each collision of the tables is a cell, green for
 *                  true and red for false.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <game2d.h>

#include "plane.h"

// features.py's control disc binds the action to one button of its two.
#ifndef ACTION_BUTTONS
#define ACTION_BUTTONS (BUTTON_A | BUTTON_B)
#endif

// The cells of the tables' results: where each table's start, their step and their size.
#define CELL_X 8
#define CELL_Y 80
#define CELL_STEP 12
#define CELL_SIDE 8

// Rows of x, y, width, height of one rectangle and then of the other.
#define RECTANGLES_FIELDS 8
static const int rectangles[] = {
	0, 0, 10, 10, 9, 9, 5, 5,
	0, 0, 10, 10, 10, 0, 5, 5,
	0, 0, 10, 10, 0, 10, 5, 5,
	0, 0, 10, 10, 2, 2, 3, 3,
	2, 2, 3, 3, 0, 0, 10, 10,
	-5, -5, 6, 6, 0, 0, 4, 4,
	-5, -5, 5, 5, 0, 0, 4, 4,
	0, 0, 10, 10, 5, 5, 0, 5,
	4, 0, 2, 10, 0, 4, 10, 2
};

// Rows of x, y, radius of one circle and then of the other.
#define CIRCLES_FIELDS 6
static const int circles[] = {
	0, 0, 5, 10, 0, 5,
	0, 0, 5, 11, 0, 5,
	0, 0, 0, 0, 0, 0,
	0, 0, 0, 1, 0, 0,
	0, 0, 10, 3, 4, 2,
	0, 0, 5, 7, 7, 5,
	0, 0, 5, 8, 8, 5,
	-20000, 0, 100, 20000, 0, 100,
	-20000, 5, 20000, 20000, 5, 20000
};

// Rows of x, y, radius of a circle and x, y, width, height of a rectangle.
#define MIXED_FIELDS 7
static const int mixed[] = {
	0, 0, 5, 5, 0, 4, 4,
	0, 0, 5, 6, 0, 4, 4,
	0, 0, 5, -8, -2, 4, 4,
	0, 0, 5, -9, -2, 4, 4,
	0, 0, 5, 4, 4, 10, 10,
	0, 0, 5, 3, 4, 10, 10,
	5, 5, 1, 0, 0, 20, 20,
	0, 0, 5, 0, 0, 0, 3,
	0, 0, 8, -6, -20, 3, 15
};

// Rows of x, y of a dot and x, y, width, height of a rectangle.
#define POINTS_FIELDS 6
static const int points[] = {
	0, 0, 0, 0, 1, 1,
	1, 0, 0, 0, 1, 1,
	9, 19, 5, 10, 5, 10,
	10, 19, 5, 10, 5, 10,
	9, 20, 5, 10, 5, 10,
	4, 12, 5, 10, 5, 10,
	7, 9, 5, 10, 5, 10
};

#define LENGTH(array) (sizeof(array) / sizeof((array)[0]))

// A player's action and another's.
enum {
	ACTION_FIRST,
	ACTION_SECOND
};

// Where each thing that happened is written, and the longest line of them.
#define LOG_X 8
#define LOG_Y 8
#define LOG_STEP 12
#define LOG_LENGTH 40

// The frames the first scene runs.
#define SCENE_FRAMES 3

static const TileMapAsset _plane_asset = TILE_MAP_ASSET(plane, PLANE);

static char _scenes_log[LOG_LENGTH];
static unsigned int _scene_frames;

static unsigned int _pressed;
static unsigned int _released;
static bool _down;
static unsigned int _pressed_second;

static TileMap _map;

static void _log(const char *what);

static void _first_enter(void);
static void _first_update(void);
static void _first_leave(void);
static void _second_enter(void);
static void _second_update(void);
static void _second_leave(void);
static void _last_enter(void);
static void _last_update(void);
static void _nothing_draw(void);
static void _last_draw(void);

static const Scene _first = {
	.enter = _first_enter, .update = _first_update, .draw = _nothing_draw, .leave = _first_leave
};
static const Scene _second = {
	.enter = _second_enter, .update = _second_update, .draw = _nothing_draw, .leave = _second_leave
};
static const Scene _last = { .enter = _last_enter, .update = _last_update, .draw = _last_draw };

void
main(void)
{
	initGame();
	_map = loadTileMap(&_plane_asset);
	bindAction(ACTION_FIRST, 1, ACTION_BUTTONS);
	bindAction(ACTION_SECOND, 2, BUTTON_C);
	runScenes(&_first);
}

static void
_log(const char *what)
{
	strncat(_scenes_log, what, LOG_LENGTH - 1 - strlen(_scenes_log));
}

static void
_first_enter(void)
{
	_log("1in ");
}

static void
_first_update(void)
{
	_scene_frames++;
	if (_scene_frames == SCENE_FRAMES) {
		// The last call counts.
		setScene(&_last);
		setScene(&_second);
	}
}

static void
_first_leave(void)
{
	_log("1out ");
}

// Asks for another scene before its own first frame, so it has none.
static void
_second_enter(void)
{
	_log("2in ");
	setScene(&_last);
}

static void
_second_update(void)
{
	_log("2run ");
}

static void
_second_leave(void)
{
	_log("2out ");
}

static void
_last_enter(void)
{
	_log("3in");
}

static void
_last_update(void)
{
	_pressed += isActionPressed(ACTION_FIRST) ? 1 : 0;
	_released += isActionReleased(ACTION_FIRST) ? 1 : 0;
	_down = isActionDown(ACTION_FIRST);
	_pressed_second += isActionPressed(ACTION_SECOND) ? 1 : 0;
}

static void
_nothing_draw(void)
{
}

static void
_cell(int row, int column, bool value)
{
	drawRectangle(CELL_X + (column * CELL_STEP), CELL_Y + (row * CELL_STEP), CELL_SIDE, CELL_SIDE,
	    value ? COLOR_GREEN : COLOR_RED);
}

// Every tile of the map by a dot of it, against the map satasset wrote; and nothing outside.
static bool
_tiles_right(void)
{
	for (int row = 0; row < PLANE_MAP_HEIGHT; row++) {
		for (int column = 0; column < PLANE_MAP_WIDTH; column++) {
			const int x = (column * PLANE_TILE_SIDE) + (row % PLANE_TILE_SIDE);
			const int y = (row * PLANE_TILE_SIDE) + (column % PLANE_TILE_SIDE);
			// The pattern name's character number (docs/decisions.md, #129): one a tile, as they are 32 bytes.
			const int tile = (int)(plane_map[(row * PLANE_MAP_WIDTH) + column] & 0x7FFF);

			if (getTile(_map, x, y) != tile) {
				return false;
			}
		}
	}
	return (getTile(_map, -1, 0) == GAME_NO_TILE) && (getTile(_map, 0, -1) == GAME_NO_TILE) &&
	    (getTile(_map, _map.width, 0) == GAME_NO_TILE) && (getTile(_map, 0, _map.height) == GAME_NO_TILE) &&
	    (_map.width == PLANE_WIDTH) && (_map.height == PLANE_HEIGHT);
}

static void
_last_draw(void)
{
	char line[LOG_LENGTH];

	clearBackground(COLOR_BLACK);
	drawText(_scenes_log, LOG_X, LOG_Y, COLOR_WHITE);
	snprintf(line, sizeof(line), "frames %u", _scene_frames);
	drawText(line, LOG_X, LOG_Y + LOG_STEP, COLOR_WHITE);
	snprintf(line, sizeof(line), "first %u %u %d", _pressed, _released, _down ? 1 : 0);
	drawText(line, LOG_X, LOG_Y + (2 * LOG_STEP), COLOR_WHITE);
	snprintf(line, sizeof(line), "second %u %d", _pressed_second, isPlayerConnected(3) ? 1 : 0);
	drawText(line, LOG_X, LOG_Y + (3 * LOG_STEP), COLOR_WHITE);
	snprintf(line, sizeof(line), "tiles %s", _tiles_right() ? "right" : "wrong");
	drawText(line, LOG_X, LOG_Y + (4 * LOG_STEP), COLOR_WHITE);

	for (size_t i = 0; i < LENGTH(rectangles) / RECTANGLES_FIELDS; i++) {
		const int * const f = &rectangles[i * RECTANGLES_FIELDS];

		_cell(0, (int)i, checkCollisionRectangles((Rectangle){ f[0], f[1], f[2], f[3] },
		    (Rectangle){ f[4], f[5], f[6], f[7] }));
	}
	for (size_t i = 0; i < LENGTH(circles) / CIRCLES_FIELDS; i++) {
		const int * const f = &circles[i * CIRCLES_FIELDS];

		_cell(1, (int)i, checkCollisionCircles(f[0], f[1], f[2], f[3], f[4], f[5]));
	}
	for (size_t i = 0; i < LENGTH(mixed) / MIXED_FIELDS; i++) {
		const int * const f = &mixed[i * MIXED_FIELDS];

		_cell(2, (int)i, checkCollisionCircleRectangle(f[0], f[1], f[2], (Rectangle){ f[3], f[4], f[5], f[6] }));
	}
	for (size_t i = 0; i < LENGTH(points) / POINTS_FIELDS; i++) {
		const int * const f = &points[i * POINTS_FIELDS];

		_cell(3, (int)i, checkCollisionPoint(f[0], f[1], (Rectangle){ f[2], f[3], f[4], f[5] }));
	}
}
