/**
 *    Name:         world.c
 *    Description:  libgame2d's tile maps, cameras and animations (#46): two maps under the sprites, one over them and
 *                  one that isn't drawn, seen by a camera that has crossed more than a page of them. features.py
 *                  works the frame out from drawScene's calls and the tiles sample's pictures.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>

#include "big.h"
#include "plane.h"
#include "sheet4.h"

// What features.py's control disc changes: the frame must then differ.
#ifndef CAMERA_STEP_X
#define CAMERA_STEP_X 7
#endif

// The camera goes on for this many frames, 7 dots across and 5 down each, so it ends 1,050 dots right (two pages,
// and the maps' tiles written into them on the way) and 750 down; then it stays.
#define CAMERA_FRAMES 150
#define CAMERA_STEP_Y 5

// The frames the animations are moved on for: 108 of the walk's 24 a turn leave it 12 in, on its second frame;
// the other one is long over.
#define WALK_UPDATES 108

static const TileMapAsset _plane_asset = TILE_MAP_ASSET(plane, PLANE);
static const TileMapAsset _big_asset = TILE_MAP_ASSET(big, BIG);
static const SpriteAsset _sheet_asset = SPRITE_ASSET(sheet4, SHEET4);

static TileMap _far;
static TileMap _near;
static TileMap _front;
static Sprite _ship;
static Camera _camera;
static Camera _far_camera;

static Animation _walk = { .first = 0, .count = 3, .ticks = 8, .loop = true };
static Animation _once = { .first = 0, .count = 3, .ticks = 5, .loop = false };

static int _walk_frame;
static int _once_frame;

// One statement a line, as primitives.py's reference reads it.
static void
drawScene(void)
{
	clearBackground(COLOR_RGB(0, 8, 4));

	// A parallax: the far map moves at half the camera's pace.
	beginCamera(_far_camera);
	drawTileMap(_far, 3, 2);
	endCamera();

	beginCamera(_camera);
	drawTileMap(_near, 11, 6);
	drawRectangle(1100, 800, 64, 32, COLOR_BLACK);
	drawCircle(1200, 860, 24, COLOR_ORANGE);
	drawSpriteFrame(_ship, _walk_frame, 1060, 760, FLIP_NONE);
	drawSpriteFrame(_ship, _once_frame, 1084, 760, FLIP_NONE);
	endCamera();

	drawTileMap(_front, 24, 100);
	drawText("WORLD", 140, 4, COLOR_WHITE);
}

void
main(void)
{
	initGame();

	_far = loadTileMap(&_plane_asset);
	_near = loadTileMap(&_big_asset);
	_front = loadTileMap(&_plane_asset);
	// Loaded and never drawn: not on the screen.
	(void)loadTileMap(&_plane_asset);
	setTileMapFront(_front, true);
	_ship = loadSprite(&_sheet_asset);

	while (true) {
		if (_camera.x < CAMERA_FRAMES * CAMERA_STEP_X) {
			_camera.x += CAMERA_STEP_X;
			_camera.y += CAMERA_STEP_Y;
		}
		_far_camera.x = _camera.x / 2;
		_far_camera.y = _camera.y / 2;

		if (getFrameCount() < WALK_UPDATES) {
			updateAnimation(&_walk);
			updateAnimation(&_once);
		}
		_walk_frame = getAnimationFrame(&_walk);
		_once_frame = isAnimationOver(&_once) ? getAnimationFrame(&_once) : 0;

		drawScene();
		endFrame();
	}
}
