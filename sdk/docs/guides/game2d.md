# A 2D game in plain calls

libgame2d talks about the game and not about the chips: draw this here, is this button down, play that. A call draws
at once into the frame's list, over what came before it, and `endFrame` shows the frame and reads the pads. It is
built on liblayer2d and libjanus, and a game can call those too.

## The shortest game

```c
#include <game2d.h>

void
main(void)
{
	int x = GAME_WIDTH / 2;

	initGame();
	while (true) {
		if (isButtonDown(BUTTON_RIGHT)) {
			x++;
		}
		clearBackground(COLOR_BLACK);
		drawCircle(x, GAME_HEIGHT / 2, 10, COLOR_WHITE);
		drawText("PRESS RIGHT", 8, 8, COLOR_YELLOW);
		endFrame();
	}
}
```

The screen is 320 x 224 dots, with (0, 0) at the top left. The names are in camelCase, unlike the rest of the SDK, so
that you always see which layer a call belongs to.

## Sprites and the pad

`saturn_add_asset(mygame player.png FORMAT sprite4 FRAME 16x16)` cuts the sheet into frames and writes `player.h`.
`SPRITE_ASSET` puts what it holds together.

```c
#include <game2d.h>

// player.h, from the build
extern const uint8_t player[];
extern const uint16_t player_palette[];
#define PLAYER_FRAME_SIZE 128
#define PLAYER_FRAME_WIDTH 16
#define PLAYER_FRAME_HEIGHT 16
#define PLAYER_FRAMES 3
#define PLAYER_BPP 4

static const SpriteAsset player_asset = SPRITE_ASSET(player, PLAYER);
static Sprite hero;
static Animation walk = { .first = 0, .count = PLAYER_FRAMES, .ticks = 6, .loop = true };
static int hero_x = 100;
static Flip hero_flip = FLIP_NONE;

void
heroLoad(void)
{
	hero = loadSprite(&player_asset);
}

void
heroFrame(void)
{
	if (isButtonDown(BUTTON_LEFT) && hero_x > 0) {
		hero_x -= 2;
		hero_flip = FLIP_HORIZONTAL;
	}
	if (isButtonDown(BUTTON_RIGHT) && hero_x < GAME_WIDTH - hero.width) {
		hero_x += 2;
		hero_flip = FLIP_NONE;
	}
	if (isButtonDown(BUTTON_LEFT | BUTTON_RIGHT)) {
		updateAnimation(&walk);
	} else {
		resetAnimation(&walk);
	}
	drawAnimation(hero, &walk, hero_x, 180, hero_flip);
}
```

`isButtonDown` is true while the button is held, and `isButtonPressed` only in the frame it goes down.

## A tile map and the camera

A tile map is a plane of the VDP2, so its size costs the sprites nothing. Between `beginCamera` and `endCamera`, every
call takes places in the world. What comes after them, a score, takes places on the screen.

```c
#include <game2d.h>

// level.h, from saturn_add_asset(mygame level.png FORMAT tile4)
extern const uint8_t level[];
extern const uint32_t level_map[];
extern const uint16_t level_palette[];
#define LEVEL_TILE_SIZE 32
#define LEVEL_TILE_SIDE 8
#define LEVEL_TILES 200
#define LEVEL_MAP_WIDTH 128
#define LEVEL_MAP_HEIGHT 32
#define LEVEL_PALETTES 2
#define LEVEL_BPP 4

static const TileMapAsset level_asset = TILE_MAP_ASSET(level, LEVEL);
static TileMap ground;

void
levelLoad(void)
{
	ground = loadTileMap(&level_asset);
}

void
levelDraw(int hero_x)
{
	const Camera camera = { .x = hero_x - GAME_WIDTH / 2, .y = 0 };

	beginCamera(camera);
	drawTileMap(ground, 0, 0);
	drawRectangle(hero_x, 180, 16, 16, COLOR_RED);
	endCamera();
	drawText("SCORE 0", 8, 8, COLOR_WHITE);
}
```

A second map drawn as a picture of its own can use the first one's tiles: `saturn_add_asset(mygame level.png FORMAT tile4
MAPS trees trees.png)` makes one set for both, a tile that is in both pictures kept once, and
`TILE_MAP_ASSET_NAMED(level, LEVEL, trees, TREES)` is the second map. `loadTileMap` then writes the tiles once.

## A sound

The program has to carry the sound driver: `saturn_add_sound_driver(mygame)`, and then the WAV with `FORMAT pcm`.

```c
#include <game2d.h>

// jump.h, from the build
extern const uint16_t jump[];
#define JUMP_SAMPLES 4000
#define JUMP_BITS 16
#define JUMP_OCT 0xF
#define JUMP_FNS 0

static const SoundAsset jump_asset = SOUND_ASSET(jump, JUMP);
static Sound jump_sound;

void
soundsLoad(void)
{
	jump_sound = loadSound(&jump_asset);
}

void
soundsFrame(void)
{
	if (isButtonPressed(BUTTON_A)) {
		playSound(jump_sound);
	}
}
```

The SCSP has 32 slots, less the music's voices, and each sound that plays takes one. With all of them taken, one gives
way to the new sound: the one of least priority, among equals the quietest and then the oldest. A looped one gives way
only to a greater priority, so an engine's hum survives a burst of effects. When every sound playing matters more than
the new one, the new one isn't played. `playSound` plays at priority 0 (`GAME_SOUND_PRIORITY`); `playSoundPriority` says
another, and returns false when it wasn't played:

```c
#include <game2d.h>

// From loadSound, as jump_sound above.
static Sound boss_roar;
static Sound footstep;

void
bossFrame(void)
{
	playSoundPriority(boss_roar, GAME_VOLUME_MAX, 0, false, 2);
	if (!playSoundPriority(footstep, 120, 0, false, -1)) {
		// Too much going on: the step is left out.
	}
}
```

A sound that takes a slot starts at the end of the frame it was asked in, or of the next: the slot is first let go
quiet, about 6 ms, so that it doesn't click.

## Scenes

A scene is one part of the game: a title, a level, the end. `runScenes` is the main loop, and calls `endFrame` itself.
A scene needs its `update` and its `draw`; `enter` and `leave` load and free what is its own.

```c
#include <game2d.h>

static const Scene level_scene;

static void
titleUpdate(void)
{
	if (isButtonPressed(BUTTON_START)) {
		setScene(&level_scene); // when this frame ends
	}
}

static void
titleDraw(void)
{
	drawText("PRESS START", 112, 108, COLOR_WHITE);
}

static void
levelUpdate(void)
{
}

static void
levelDraw(void)
{
	clearBackground(COLOR_BLUE);
}

static const Scene title_scene = { .update = titleUpdate, .draw = titleDraw };
static const Scene level_scene = { .update = levelUpdate, .draw = levelDraw };

void
main(void)
{
	initGame();
	runScenes(&title_scene);
}
```

## Limits and costs

- A frame holds 2044 commands. A sprite, a letter, a line or a rectangle is one. A circle of radius 16 is 19.
- Four sprite sheets of 256 colours at once, and four tile maps. A sheet of 16 colours has no such limit.
- The VDP1's time is what runs out first, by the dots drawn. A sprite costs its width by its height, seen or not.
- A sprite call takes about 300 cycles of the SH-2, and a letter the same. `playSound` takes about 1,200. Measured in
  the emulator.
- 16 colours of text in a frame.
