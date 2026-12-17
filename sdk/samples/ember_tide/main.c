/**
 *    Name:         main.c
 *    Description:  EMBER TIDE (#664), the SDK 0.1's 2D game, written with libgame2d alone: a mechanical moth with a
 *                  lantern body flies at night over a stormy sea towards a lighthouse-machine. This file loads the
 *                  assets, binds the pad and holds the title and the end; play.c is the stage. Its pictures, sounds
 *                  and songs are drawn and written by make_art.py and make_audio.py, CC0.
 *    Version:      0.1.0
 *    Created:      17-12-2026
 *    Modified:     17-12-2026
 *    Author:       Sebastian Toyos
 */

#include "ember.h"

#include "boom.h"
#include "boss.h"
#include "boss_arm.h"
#include "bullet.h"
#include "charge.h"
#include "charge_snd.h"
#include "cliffs.h"
#include "explosion.h"
#include "water.h"
#include "fog.h"
#include "gull.h"
#include "hit.h"
#include "item.h"
#include "item_snd.h"
#include "logo.h"
#include "mine.h"
#include "over.h"
#include "player.h"
#include "ray.h"
#include "sea.h"
#include "shot.h"
#include "shot_snd.h"
#include "sky_far.h"
#include "tide.h"
#include "title.h"
#include "title_song.h"

// The title: the emblem, in the middle of its 512 x 512 map (make_art.py), turns a whole turn in TITLE_TURN_FRAMES
// and breathes in size by TITLE_BREATH around TITLE_SCALE, a step of the breath's phase a frame; the map's navy
// around it fills the screen, so its repeats (the rotation screen repeats a map across the plane) never show.
//? libgame2d takes no screen-over process for the rotation map (liblayer2d's rotation_plane.h has it, PLSZ RxOVR,
//? ST-058-R2 p. 81): with one, the emblem's map could be its 256 x 256 and transparent outside (s11-ember's
//? proposal 3).
#define TITLE_TURN_FRAMES	1024
#define TITLE_SCALE		160
#define TITLE_BREATH		12
#define TITLE_BREATH_STEP	2
#define TITLE_EMBLEM_CENTRE	256
#define TITLE_LOGO_Y		6
#define TITLE_START_Y		186
#define TITLE_HIGH_Y		200
#define TITLE_CREDIT_Y		213
// "PRESS START" shows TITLE_BLINK frames, then hides as long.
#define TITLE_BLINK		32
// The back screen behind the emblem.
#define TITLE_BACK		COLOR_RGB(1, 1, 5)

// The end: the water as a floor in perspective, the eye drifting over it and turning slowly. The point under the eye
// is taken modulo the map, which repeats across the plane: the rotation table's shift holds -8192 to 8192 dots
// (ST-058-R2 Figure 6.2), which the drift passes after 4096 frames.
//? game2d.h doesn't say drawRotationFloor's and drawRotationMap's map point is held to -8192..8192 dots, nor takes
//? it modulo the map (s11-ember's proposal 8).
#define OVER_HORIZON		96
#define OVER_EYE_HEIGHT		40
#define OVER_DRIFT		2
#define OVER_TURN		48
#define OVER_TITLE_Y		56
#define OVER_SCORE_Y		128
#define OVER_HIGH_Y		144
#define OVER_START_Y		176
// The end takes START only after this many frames, so a button held from the stage doesn't skip it.
#define OVER_WAIT		90
#define OVER_SKY_TOP		COLOR_RGB(1, 0, 4)
#define OVER_SKY_HORIZON	COLOR_RGB(12, 4, 12)

#define SCORE_DIGITS		7

static const SpriteAsset player_asset = SPRITE_ASSET(player, PLAYER);
static const SpriteAsset shot_asset = SPRITE_ASSET(shot, SHOT);
static const SpriteAsset charge_asset = SPRITE_ASSET(charge, CHARGE);
static const SpriteAsset bullet_asset = SPRITE_ASSET(bullet, BULLET);
static const SpriteAsset gull_asset = SPRITE_ASSET(gull, GULL);
static const SpriteAsset mine_asset = SPRITE_ASSET(mine, MINE);
static const SpriteAsset ray_asset = SPRITE_ASSET(ray, RAY);
static const SpriteAsset explosion_asset = SPRITE_ASSET(explosion, EXPLOSION);
static const SpriteAsset item_asset = SPRITE_ASSET(item, ITEM);
static const SpriteAsset boss_asset = SPRITE_ASSET(boss, BOSS);
static const SpriteAsset boss_arm_asset = SPRITE_ASSET(boss_arm, BOSS_ARM);
static const SpriteAsset logo_asset = SPRITE_ASSET(logo, LOGO);

static const SoundAsset shot_sound_asset = SOUND_ASSET(shot_snd, SHOT_SND);
static const SoundAsset charge_sound_asset = SOUND_ASSET(charge_snd, CHARGE_SND);
static const SoundAsset boom_sound_asset = SOUND_ASSET(boom, BOOM);
static const SoundAsset hit_sound_asset = SOUND_ASSET(hit, HIT);
static const SoundAsset item_sound_asset = SOUND_ASSET(item_snd, ITEM_SND);

static const MusicAsset title_music_asset = MUSIC_ASSET(title_song, TITLE_SONG);
static const MusicAsset tide_music_asset = MUSIC_ASSET(tide, TIDE);
static const MusicAsset over_music_asset = MUSIC_ASSET(over, OVER);

static const TileMapAsset sky_asset = TILE_MAP_ASSET(sky_far, SKY_FAR);
static const TileMapAsset sea_asset = TILE_MAP_ASSET(sea, SEA);
static const TileMapAsset cliffs_asset = TILE_MAP_ASSET(cliffs, CLIFFS);
static const TileMapAsset fog_asset = TILE_MAP_ASSET(fog, FOG);
static const TileMapAsset title_asset = TILE_MAP_ASSET(title, TITLE);
static const TileMapAsset water_asset = TILE_MAP_ASSET(water, WATER);

Sprite player_sprite;
Sprite shot_sprite;
Sprite charge_sprite;
Sprite bullet_sprite;
Sprite gull_sprite;
Sprite mine_sprite;
Sprite ray_sprite;
Sprite explosion_sprite;
Sprite item_sprite;
Sprite boss_sprite;
Sprite boss_arm_sprite;
Sprite logo_sprite;

Sound shot_sound;
Sound charge_sound;
Sound boom_sound;
Sound hit_sound;
Sound item_sound;
Music title_music;
Music tide_music;
Music over_music;

TileMap sky_layer;
TileMap sea_layer;
TileMap cliffs_layer;
TileMap fog_layer;

int score;
int high_score;
bool practice;

// What the VDP2's screens hold now.
static enum {
	SCREENS_NONE,
	SCREENS_STAGE,
	SCREENS_ROTATION
} _screens;
static RotationUse _rotation_use;
static RotationMap _rotation;

static unsigned int _scene_frames;

void
useStageMaps(void)
{
	if (_screens == SCREENS_STAGE) {
		return;
	}
	if (_screens == SCREENS_ROTATION) {
		unloadRotationMap();
	}
	// Back to front: each map loaded goes over the ones before it. The sea is the second, NBG1, as the line scroll
	// is NBG0's and NBG1's alone (setTileMapLineScroll); the sky behind it has nothing under the horizon.
	sky_layer = loadTileMap(&sky_asset);
	sea_layer = loadTileMap(&sea_asset);
	cliffs_layer = loadTileMap(&cliffs_asset);
	fog_layer = loadTileMap(&fog_asset);
	_screens = SCREENS_STAGE;
}

RotationMap
useRotationMap(RotationUse use)
{
	if ((_screens == SCREENS_ROTATION) && (_rotation_use == use)) {
		return _rotation;
	}
	if (_screens == SCREENS_STAGE) {
		unloadTileMaps();
	} else if (_screens == SCREENS_ROTATION) {
		unloadRotationMap();
	}
	_rotation = loadRotationMap((use == ROTATION_TITLE) ? &title_asset : &water_asset);
	_rotation_use = use;
	_screens = SCREENS_ROTATION;
	return _rotation;
}

int
wave(int phase, int amplitude)
{
	// WAVE_HALF steps of phase make half a turn; the parabola p * (WAVE_HALF - p) peaks at WAVE_PEAK in its middle.
	enum { WAVE_TURN = 256, WAVE_HALF = WAVE_TURN / 2, WAVE_PEAK = (WAVE_HALF / 2) * (WAVE_HALF / 2) };
	const int p = phase & (WAVE_TURN - 1);
	const int q = p & (WAVE_HALF - 1);
	const int value = (amplitude * q * (WAVE_HALF - q)) / WAVE_PEAK;

	return (p < WAVE_HALF) ? value : -value;
}

void
drawCentered(const char *text, int y, Color color)
{
	drawText(text, (GAME_WIDTH - measureText(text)) / 2, y, color);
}

void
formatNumber(char *text, int value, int digits)
{
	for (int i = digits - 1; i >= 0; i--) {
		text[i] = (char)('0' + (value % 10));
		value /= 10;
	}
	text[digits] = '\0';
}

// "HI 0012345" into text.
static void
formatHigh(char *text)
{
	text[0] = 'H';
	text[1] = 'I';
	text[2] = ' ';
	formatNumber(&text[3], high_score, SCORE_DIGITS);
}

static void
titleEnter(void)
{
	useRotationMap(ROTATION_TITLE);
	playMusic(title_music, true);
	_scene_frames = 0;
}

static void
titleUpdate(void)
{
	_scene_frames++;
	if (isActionPressed(ACTION_START) || isActionPressed(ACTION_FIRE)) {
		practice = isActionDown(ACTION_PRACTICE);
		setScene(&play_scene);
	}
}

static void
titleDraw(void)
{
	char high[3 + SCORE_DIGITS + 1];
	const int breath = wave((int)(_scene_frames * TITLE_BREATH_STEP), TITLE_BREATH);

	clearBackground(TITLE_BACK);
	drawRotationMap(_rotation, TITLE_EMBLEM_CENTRE, TITLE_EMBLEM_CENTRE,
	    (int)(_scene_frames * (GAME_TURN / TITLE_TURN_FRAMES)), TITLE_SCALE + breath);
	drawSprite(logo_sprite, (GAME_WIDTH - logo_sprite.width) / 2, TITLE_LOGO_Y);
	if (((_scene_frames / TITLE_BLINK) % 2) == 0) {
		drawCentered("PRESS START", TITLE_START_Y, INK_TEXT);
	}
	formatHigh(high);
	drawCentered(high, TITLE_HIGH_Y, INK_SCORE);
	drawCentered("SATURN-FULLSET SDK 0.1  CC0", TITLE_CREDIT_Y, INK_DIM);
}

static void
overEnter(void)
{
	if (score > high_score) {
		high_score = score;
	}
	useRotationMap(ROTATION_FLOOR);
	playMusic(over_music, false);
	_scene_frames = 0;
}

static void
overUpdate(void)
{
	_scene_frames++;
	if ((_scene_frames > OVER_WAIT) && isActionPressed(ACTION_START)) {
		setScene(&title_scene);
	}
}

static void
overDraw(void)
{
	char text[3 + SCORE_DIGITS + 1];
	const int drift = (int)(_scene_frames * OVER_DRIFT);

	clearBackgroundGradient(OVER_SKY_TOP, OVER_SKY_HORIZON);
	drawRotationFloor(_rotation, drift % _rotation.width, (drift / 2) % _rotation.height,
	    (int)(_scene_frames * OVER_TURN), OVER_EYE_HEIGHT, OVER_HORIZON);
	drawCentered("GAME OVER", OVER_TITLE_Y, INK_TITLE);
	text[0] = ' ';
	text[1] = ' ';
	text[2] = ' ';
	formatNumber(&text[3], score, SCORE_DIGITS);
	drawCentered("SCORE", OVER_SCORE_Y - TEXT_HEIGHT - 2, INK_DIM);
	drawCentered(&text[3], OVER_SCORE_Y, INK_SCORE);
	formatHigh(text);
	drawCentered(text, OVER_HIGH_Y, INK_SCORE);
	if ((_scene_frames > OVER_WAIT) && (((_scene_frames / TITLE_BLINK) % 2) == 0)) {
		drawCentered("PRESS START", OVER_START_Y, INK_TEXT);
	}
}

const Scene title_scene = { .enter = titleEnter, .update = titleUpdate, .draw = titleDraw };
const Scene over_scene = { .enter = overEnter, .update = overUpdate, .draw = overDraw };

void
main(void)
{
	initGame();

	player_sprite = loadSprite(&player_asset);
	shot_sprite = loadSprite(&shot_asset);
	charge_sprite = loadSprite(&charge_asset);
	bullet_sprite = loadSprite(&bullet_asset);
	gull_sprite = loadSprite(&gull_asset);
	mine_sprite = loadSprite(&mine_asset);
	ray_sprite = loadSprite(&ray_asset);
	explosion_sprite = loadSprite(&explosion_asset);
	item_sprite = loadSprite(&item_asset);
	boss_sprite = loadSprite(&boss_asset);
	boss_arm_sprite = loadSprite(&boss_arm_asset);
	logo_sprite = loadSprite(&logo_asset);

	// The songs before any sound plays: their voices take the last slots (loadMusic).
	title_music = loadMusic(&title_music_asset);
	tide_music = loadMusic(&tide_music_asset);
	over_music = loadMusic(&over_music_asset);
	shot_sound = loadSound(&shot_sound_asset);
	charge_sound = loadSound(&charge_sound_asset);
	boom_sound = loadSound(&boom_sound_asset);
	hit_sound = loadSound(&hit_sound_asset);
	item_sound = loadSound(&item_sound_asset);

	bindAction(ACTION_UP, 1, BUTTON_UP);
	bindAction(ACTION_DOWN, 1, BUTTON_DOWN);
	bindAction(ACTION_LEFT, 1, BUTTON_LEFT);
	bindAction(ACTION_RIGHT, 1, BUTTON_RIGHT);
	bindAction(ACTION_FIRE, 1, BUTTON_A | BUTTON_C);
	bindAction(ACTION_CHARGE, 1, BUTTON_B);
	bindAction(ACTION_START, 1, BUTTON_START);
	bindAction(ACTION_PRACTICE, 1, BUTTON_Z);

	runScenes(&title_scene);
}
