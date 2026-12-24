/**
 *    Name:         main.c
 *    Description:  The editors sample (#691): a village from a Tiled map and a cave from an LDtk level, each with its
 *                  layers, its objects and what is solid as the editor has them, and a hero from an Aseprite sprite, whose
 *                  tags play at the file's milliseconds. The build converts the editors' files (CMakeLists.txt); nothing
 *                  was exported by hand. The scenes take turns; left and right scroll the village, A changes the scene.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <game2d.h>

#include "cave.h"
#include "cave_grid.h"
#include "cave_things.h"
#include "hero.h"
#include "hero_moves.h"
#include "village_decor.h"
#include "village_grid.h"
#include "village_ground.h"
#include "village_things.h"

// editors.py's: change one, change the other.
#define SCENE_FRAMES 360

#define COIN_SIDE 4

static const TileMapAsset ground_asset = TILE_MAP_ASSET(village_ground, VILLAGE_GROUND);
static const TileMapAsset decor_asset = TILE_MAP_ASSET(village_decor, VILLAGE_DECOR);
static const TileMapAsset cave_asset = TILE_MAP_ASSET(cave, CAVE);
static const SpriteAsset hero_asset = SPRITE_ASSET(hero, HERO);

static TileMap ground;
static TileMap decor;
static TileMap cave_layer;
static Sprite hero_sprite;

// How far down a thing of 16 dots can fall from y in the village: to the first cell of grass or dirt.
static int
_village_floor(int x, int y)
{
	const int column = (x + 8) / VILLAGE_GRID_CELL;
	int row = y / VILLAGE_GRID_CELL;

	while ((village_grid[row][column] != VILLAGE_GRID_VALUE_GROUND) && (village_grid[row][column] != VILLAGE_GRID_VALUE_DIRT)) {
		row++;
	}
	return row * VILLAGE_GRID_CELL;
}

static int
_cave_floor(int x, int y)
{
	int row = y / CAVE_GRID_CELL;

	while (cave_grid[row][(x + 8) / CAVE_GRID_CELL] != CAVE_GRID_VALUE_WALL) {
		row++;
	}
	return row * CAVE_GRID_CELL;
}

static void
_village_draw(const Animation *idle, const Animation *walk, int camera)
{
	drawTileMap(ground, -camera, 0);
	drawTileMap(decor, -camera, 0);
	for (int i = 0; i < VILLAGE_THINGS_COUNT; i++) {
		const village_things_object_t *thing = &village_things[i];
		const int x = thing->x - camera;

		switch (thing->type) {
		case VILLAGE_THINGS_TYPE_HERO:
			drawAnimation(hero_sprite, idle, x, _village_floor(thing->x, thing->y) - thing->height, FLIP_NONE);
			break;
		case VILLAGE_THINGS_TYPE_GUARD:
			// It looks at who it watches.
			drawAnimation(hero_sprite, walk, x, _village_floor(thing->x, thing->y) - thing->height,
			    (village_things[thing->prop_watches].x < thing->x) ? FLIP_HORIZONTAL : FLIP_NONE);
			break;
		case VILLAGE_THINGS_TYPE_COIN:
			drawRectangle(x, thing->y, COIN_SIDE, COIN_SIDE, thing->prop_tint);
			break;
		case VILLAGE_THINGS_TYPE_ZONE:
			for (int p = 0; p < thing->point_count; p++) {
				const village_things_point_t *a = &thing->points[p];
				const village_things_point_t *b = &thing->points[(p + 1) % thing->point_count];

				drawLine(x + a->x, thing->y + a->y, x + b->x, thing->y + b->y, thing->prop_tint);
			}
			break;
		default:
			break;
		}
	}
}

static void
_cave_draw(const Animation *jump, const Animation *idle, const Animation *walk)
{
	drawTileMap(cave_layer, 0, 0);
	for (int i = 0; i < CAVE_THINGS_COUNT; i++) {
		const cave_things_object_t *thing = &cave_things[i];

		if (thing->type == CAVE_THINGS_TYPE_GEM) {
			drawRectangle(thing->x, thing->y, thing->width, thing->height, thing->prop_tint);
			if (thing->prop_near >= 0) {
				drawAnimation(hero_sprite, walk, thing->x - 16, _cave_floor(thing->x - 16, thing->y) - 16, FLIP_NONE);
			}
		} else if (thing->type == CAVE_THINGS_TYPE_HERO) {
			// Two jumps, the tag's repeats, and it rests.
			drawAnimation(hero_sprite, isAnimationOver(jump) ? idle : jump, thing->x, _cave_floor(thing->x, thing->y) - thing->height, FLIP_NONE);
		}
	}
}

int
main(void)
{
	int scene = 0;
	int frames = 0;
	int camera = 0;
	Animation idle = hero_moves[HERO_MOVES_IDLE];
	Animation walk = hero_moves[HERO_MOVES_WALK];
	Animation jump = hero_moves[HERO_MOVES_JUMP];

	initGame();
	hero_sprite = loadSprite(&hero_asset);
	ground = loadTileMap(&ground_asset);
	decor = loadTileMap(&decor_asset);
	cave_layer = loadTileMap(&cave_asset);

	while (true) {
		clearBackground(COLOR_BLACK);
		if (scene == 0) {
			_village_draw(&idle, &walk, camera);
		} else {
			_cave_draw(&jump, &idle, &walk);
		}
		endFrame();

		updateAnimation(&idle);
		updateAnimation(&walk);
		updateAnimation(&jump);
		if (isButtonDown(BUTTON_RIGHT) && (camera < ground.width - GAME_WIDTH)) {
			camera++;
		}
		if (isButtonDown(BUTTON_LEFT) && (camera > 0)) {
			camera--;
		}
		frames++;
		if ((frames == SCENE_FRAMES) || isButtonPressed(BUTTON_A)) {
			scene = !scene;
			frames = 0;
			resetAnimation(&idle);
			resetAnimation(&walk);
			resetAnimation(&jump);
		}
	}
}
