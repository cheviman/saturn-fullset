/**
 *    Name:         map_load.c
 *    Description:  libgame2d's tile maps loaded in the middle of the game (#374): a map drawn in a frame before
 *                  another one is loaded in it, a load in a scene's enter, and unloadTileMaps between a draw and a
 *                  load. Each scenario ends on the frame of the load: the program then stops, and the screen keeps
 *                  that frame. features.py works it out from drawBefore's and drawAfter's calls.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>

#include "big.h"
#include "plane.h"

// Which scenario the disc is (CMakeLists.txt): the load after a draw, in a scene's enter, or after unloadTileMaps.
#define SCENARIO_AFTER 1
#define SCENARIO_ENTER 2
#define SCENARIO_UNLOAD 3
#ifndef SCENARIO
#define SCENARIO SCENARIO_AFTER
#endif

// What features.py's control disc changes: the far map a dot to the right.
#ifndef FAR_X
#define FAR_X 3
#endif

// The frames drawn before the one that loads: the program is in its loop long before features.py's last frame.
#define SETTLE_FRAMES 30

static const TileMapAsset _plane_asset = TILE_MAP_ASSET(plane, PLANE);
static const TileMapAsset _big_asset = TILE_MAP_ASSET(big, BIG);

static TileMap _far;
static TileMap _near;

// One statement a line, as features.py reads it. The far map is loaded first and drawn through a camera that has
// crossed pages of it, so a map put back at scroll (0, 0) shows other dots.
static void
drawBefore(void)
{
	clearBackground(COLOR_RGB(0, 8, 4));
	beginCamera((Camera){ 1000, 600 });
	drawTileMap(_far, FAR_X, 2);
	endCamera();
	drawRectangle(20, 20, 40, 30, COLOR_ORANGE);
}

// After the load: the near map, over the far one, and text over both.
static void
drawAfter(void)
{
	drawTileMap(_near, 11, 6);
	drawText("LOADED", 120, 100, COLOR_WHITE);
}

// The frame just closed stays on the screen: nothing draws or commits after it.
static void
_stay(void)
{
	while (true) {
	}
}

#if SCENARIO == SCENARIO_ENTER

static unsigned int _frames;

static void
_second_enter(void)
{
	_near = loadTileMap(&_big_asset);
}

static void
_second_update(void)
{
	// The scene's first frame is closed: it is the one shown.
	if (_frames++ == 1) {
		_stay();
	}
}

static void
_second_draw(void)
{
	drawBefore();
	drawAfter();
}

static const Scene _second = { .enter = _second_enter, .update = _second_update, .draw = _second_draw };

static void
_first_update(void)
{
	if (++_frames == SETTLE_FRAMES) {
		_frames = 0;
		setScene(&_second);
	}
}

static const Scene _first = { .update = _first_update, .draw = drawBefore };

void
main(void)
{
	initGame();
	_far = loadTileMap(&_plane_asset);
	runScenes(&_first);
}

#else

void
main(void)
{
	initGame();
	_far = loadTileMap(&_plane_asset);

	for (unsigned int i = 0; i < SETTLE_FRAMES; i++) {
		drawBefore();
		endFrame();
	}

	drawBefore();
#if SCENARIO == SCENARIO_UNLOAD
	unloadTileMaps();
#endif
	_near = loadTileMap(&_big_asset);
	drawAfter();
	endFrame();
	_stay();
}

#endif
