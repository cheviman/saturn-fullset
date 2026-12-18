/**
 *    Name:         ember.h
 *    Description:  EMBER TIDE (#664), the SDK 0.1's 2D game: what its scenes share, the loaded sprites, sounds and
 *                  songs, the score, and which of the VDP2's screens hold what (the tile maps of the stage, or one
 *                  map on the rotation screen).
 *    Version:      0.1.0
 *    Created:      17-12-2026
 *    Modified:     17-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef EMBER_H
#define EMBER_H

#include <game2d.h>

// The game's actions (bindAction), player 1's pad.
enum {
	ACTION_UP,
	ACTION_DOWN,
	ACTION_LEFT,
	ACTION_RIGHT,
	ACTION_FIRE,
	ACTION_CHARGE,
	ACTION_START,
	ACTION_PRACTICE
};

// The scenes: the title, the stage, the end.
extern const Scene title_scene;
extern const Scene play_scene;
extern const Scene over_scene;

// The sprites, loaded once (main.c).
extern Sprite player_sprite;
extern Sprite shot_sprite;
extern Sprite charge_sprite;
extern Sprite bullet_sprite;
extern Sprite gull_sprite;
extern Sprite mine_sprite;
extern Sprite ray_sprite;
extern Sprite explosion_sprite;
extern Sprite item_sprite;
extern Sprite boss_sprite;
extern Sprite boss_arm_sprite;
extern Sprite logo_sprite;

// The sounds and the songs, loaded once, the songs first (main.c).
extern Sound shot_sound;
extern Sound charge_sound;
extern Sound boom_sound;
extern Sound hit_sound;
extern Sound item_sound;
extern Music title_music;
extern Music tide_music;
extern Music over_music;

// The stage's four tile maps, back to front: loaded by useStageMaps. Named _layer, not _map as game2d.h's example
// names its TileMap: satasset writes <symbol>_map for the map's entries, and sky_map would be both.
// game2d.h's TileMapAsset lists the names satasset writes, and its examples keep clear of them (#855).
extern TileMap sky_layer;
extern TileMap sea_layer;
extern TileMap cliffs_layer;
extern TileMap fog_layer;

// The score of the last game, and the best since the console was turned on.
extern int score;
extern int high_score;

// The practice: START with Z held on the title starts at the lighthouse-machine (play.c).
extern bool practice;

// The colours the scenes' text and back screens share.
#define INK_TITLE		COLOR_RGB(31, 24, 8)
#define INK_TEXT		COLOR_WHITE
#define INK_SCORE		COLOR_RGB(31, 28, 16)
#define INK_DIM			COLOR_RGB(16, 18, 24)
#define NIGHT_TOP		COLOR_RGB(2, 1, 6)
#define NIGHT_HORIZON		COLOR_RGB(10, 6, 16)

// The built-in font's rows (drawText): 8 dots.
#define TEXT_HEIGHT		8

// The rotation screen's maps: the title's emblem and the end's water.
typedef enum RotationUse {
	ROTATION_TITLE,
	ROTATION_FLOOR
} RotationUse;

// Puts the stage's tile maps on the VDP2 (the rotation map off first), once: loading them again is a blank of the
// screen for each, so a scene that already has them keeps them.
void useStageMaps(void);
// Puts one map on the rotation screen, the tile maps and the other rotation map off first.
RotationMap useRotationMap(RotationUse use);

// A smooth wave without a sine table: phase 0 to 255 is a turn, a parabola each half (4x(1 - x)), amplitude its peak.
int wave(int phase, int amplitude);

// The text, centred across the screen.
void drawCentered(const char *text, int y, Color color);
// A number as text, zero-padded to digits (the score's).
void formatNumber(char *text, int value, int digits);

#endif /* EMBER_H */
