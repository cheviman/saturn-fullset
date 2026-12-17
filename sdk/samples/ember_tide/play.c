/**
 *    Name:         play.c
 *    Description:  EMBER TIDE's stage (#664): the moth, its ember bolts and its charged shot, the gulls, mines and
 *                  rays of a fixed timeline, the lighthouse-machine at its end, and the night sea in four tile maps
 *                  scrolled at their own pace, the sea's lines each at its depth's (the line scroll) and the fog
 *                  blended over everything. The stage loops, faster, while the moth has lives.
 *    Version:      0.1.0
 *    Created:      17-12-2026
 *    Modified:     17-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>

#include "ember.h"

#ifdef EMBER_CONTROL
// The control disc (ember.py): every frame waits for one more field before it ends, so none can take a single field.
#include <vdp.h>
#endif

// Places and speeds in 1/256 dots: SUB dots a dot.
#define SUB_SHIFT		8
#define SUB			(1 << SUB_SHIFT)
#define TO_DOTS(v)		((v) >> SUB_SHIFT)

/*
 * The world's scroll: the stage moves SCROLL_SPEED 1/256 dots a frame, and each map at its share of it.
 */
#define SCROLL_SPEED		SUB
#define SKY_DIVISOR		8
#define CLIFFS_DIVISOR		3
#define FOG_NUMERATOR		3
#define FOG_DENOMINATOR		2
// The sea's lines: line HORIZON_LINE (the sea's top row) moves 1/SEA_FAR_DIVISOR of the stage, and each line under it
// SEA_DEPTH_STEP 256ths more, so the bottom line moves about twice the stage: the sea in perspective.
#define HORIZON_LINE		112
#define SEA_FAR_DIVISOR		4
#define SEA_DEPTH_STEP		4
// The waves: each line sways by up to SEA_SWAY dots, its phase SEA_SWAY_LINE apart from the line above and moving
// SEA_SWAY_SPEED a frame.
#define SEA_SWAY		2
#define SEA_SWAY_LINE		6
#define SEA_SWAY_SPEED		3
// The fog's part of each dot's colour, in 32nds, over the sprites (setTileMapBlend); stronger where the beam lights it.
#define FOG_SHARE		8
#define FOG_LIT_SHARE		20
// The maps' widths repeat: a scroll is taken modulo them (drawTileMap takes up to 32,767 dots).
#define WRAP(v, width)		((v) % (width))
// The sky, the cliffs and the fog are not taken modulo their width but modulo FAR_WRAP, a multiple of every width
// (512 and 1024) within drawTileMap's 32,767 dots. liblayer2d keeps a window of the map in the screen's page and
// writes the tiles that enter it as the scroll moves; a jump of a whole map's width rewrites the whole window, 64 x
// 64 entries, which the native measured at 3 fields more for that frame (ember_tide.py, a frame of 4 fields each time
// the fog wrapped, every 341 frames).
//? liblayer2d's plane_scroll_set rewrites its window for a jump of whole map periods, which leaves it as it was
//? (s11-ember's proposal 7). Until then the fog still jumps once every 21,845 frames (6 minutes), the frame 3 fields
//? long, the sky and the cliffs far more rarely.
#define FAR_WRAP		32768

/*
 * The moth.
 */
#define PLAYER_START_X		40
#define PLAYER_START_Y		96
#define PLAYER_SPEED		(2 * SUB)
#define PLAYER_TOP		16
#define PLAYER_BOTTOM		(GAME_HEIGHT - 24)
#define PLAYER_FLAP_TICKS	4
// Its hit circle: the lantern in the middle of the sprite, smaller than the wings, as a shooter's player is.
#define PLAYER_HIT_RADIUS	4
#define PLAYER_LIVES		3
// After a hit: the frames until it comes back, then the frames it can't be hit, blinking every PLAYER_BLINK.
#define PLAYER_RESPAWN		90
#define PLAYER_SAFE		150
#define PLAYER_BLINK		4
// The game over comes this many frames after the last life's explosion.
#define PLAYER_LAST_WAIT	120

/*
 * The bolts: one every SHOT_INTERVAL frames while FIRE is held, SHOT_SPEED to the right; with power 1 two, with
 * power 2 three in a fan.
 */
#define SHOTS_MAX		24
#define SHOT_INTERVAL		6
#define SHOT_SPEED		(8 * SUB)
#define SHOT_SPREAD		(SUB / 2)
#define SHOT_PAIR_GAP		5
#define SHOT_DAMAGE		1
#define POWER_MAX		2
// The charged shot: CHARGE_FULL frames of CHARGE held make it; let go it flies CHARGE_SPEED and burns what it passes.
#define CHARGE_FULL		60
#define CHARGE_SPEED		(5 * SUB)
#define CHARGE_RADIUS		11
#define CHARGE_DAMAGE		1
#define CHARGE_FRAME_TICKS	3
// The charge gauge at the bottom of the screen.
#define GAUGE_X			112
#define GAUGE_Y			(GAME_HEIGHT - 12)
#define GAUGE_WIDTH		96
#define GAUGE_HEIGHT		4

/*
 * The enemies, the timeline's.
 */
#define ENEMIES_MAX		20
#define BULLETS_MAX		64
#define BULLET_RADIUS		3
#define BULLET_FRAME_TICKS	4
#define SPAWN_X			(GAME_WIDTH + 8)
// Gone past the left edge by this much: forgotten.
#define LEAVE_X			(-48)

#define GULL_HP			1
#define GULL_SCORE		100
#define GULL_SPEED		(3 * SUB / 2)
#define GULL_SWING		24
#define GULL_SWING_SPEED	3
#define GULL_RADIUS		7
#define GULL_FLAP_TICKS		5

#define MINE_HP			5
#define MINE_SCORE		300
#define MINE_SPEED		(3 * SUB / 4)
#define MINE_BOB		3
#define MINE_BOB_SPEED		4
#define MINE_TURN		384
#define MINE_RADIUS		9
// A mine bursts into MINE_BURST bullets, MINE_BURST_SPEED each, one more each loop of the stage.
#define MINE_BURST		8
#define MINE_BURST_SPEED	(3 * SUB / 2)

#define RAY_HP			3
#define RAY_SCORE		200
#define RAY_SPEED		(5 * SUB / 2)
#define RAY_CRUISE_X		240
#define RAY_CRUISE_SPEED	SUB
#define RAY_CLIMB		(SUB / 4)
#define RAY_RADIUS		9
#define RAY_FIRE_INTERVAL	70
#define RAY_FIRE_FIRST		20
#define RAY_FLAP_TICKS		6
#define AIMED_SPEED		(2 * SUB)

// Every ITEM_KILLS kills drop an ember; a ray always does.
#define ITEMS_MAX		4
#define ITEM_KILLS		12
#define ITEM_SPEED		SUB
#define ITEM_BOB		4
#define ITEM_BOB_SPEED		5
#define ITEM_RADIUS		7
#define ITEM_FRAME_TICKS	6
#define ITEM_SCORE		1000

#define EXPLOSIONS_MAX		16
#define EXPLOSION_TICKS		3
// The explosion's frames from EXPLOSION_SMOKE on are smoke, blended with what is under them.
#define EXPLOSION_SMOKE		5
#define EXPLOSION_SMOKE_SHARE	16

// A hit enemy's frames shown not drawn, so it blinks.
#define FLASH_FRAMES		2

/*
 * The lighthouse-machine.
 */
#define BOSS_HP			240
#define BOSS_SCORE		10000
#define BOSS_ENTER_X		(GAME_WIDTH + 4)
#define BOSS_HOLD_X		208
#define BOSS_ENTER_SPEED	SUB
#define BOSS_Y			56
#define BOSS_BOB		16
#define BOSS_BOB_SPEED		1
#define BOSS_RADIUS		36
// Its eye on the head's left side, and the arm's shoulder under it, from the sprite's top left.
#define BOSS_EYE_X		14
#define BOSS_EYE_Y		44
#define BOSS_SHOULDER_X		30
#define BOSS_SHOULDER_Y		78
// The pattern: BOSS_CYCLE frames, aimed fans every BOSS_FAN_INTERVAL until BOSS_BEAM_START, then the beam: a warning
// (the lamp half open) and then the light, sweeping.
#define BOSS_CYCLE		300
#define BOSS_FAN_INTERVAL	28
#define BOSS_FAN_SPREAD		(SUB / 2)
#define BOSS_BEAM_START		150
#define BOSS_BEAM_WARN		40
#define BOSS_BEAM_SWEEP		12
#define BOSS_BEAM_SWEEP_SPEED	2
// The beam's cone: at d dots from the eye its half height is d / BEAM_SPREAD + BEAM_CORE, and its middle rises
// slope / BEAM_SLOPE_ONE dots a dot; the slope must stay under BEAM_SLOPE_ONE / BEAM_SPREAD.
#define BEAM_SPREAD		4
#define BEAM_CORE		2
#define BEAM_SLOPE_ONE		64
// The arm swings by BOSS_ARM_SWING 256ths of a turn about its shoulder; its claw is BOSS_ARM_REACH dots out.
#define BOSS_ARM_SWING		20
#define BOSS_ARM_SWING_SPEED	2
#define BOSS_ARM_HALF		24
#define BOSS_ARM_REACH		44
#define BOSS_CLAW_RADIUS	7
// The fall: explosions over it every BOSS_FALL_STEP frames for BOSS_FALL frames.
#define BOSS_FALL		150
#define BOSS_FALL_STEP		8
// The text after it.
#define CLEAR_FRAMES		180
// The health bar.
#define BOSS_BAR_X		60
#define BOSS_BAR_Y		14
#define BOSS_BAR_WIDTH		200
#define BOSS_BAR_HEIGHT		3

// The phase turns of wave(): 256 a turn, 64 a quarter.
#define PHASE_TURN		256
#define PHASE_QUARTER		64

/*
 * The heads-up text.
 */
#define HUD_Y			4
#define HUD_SCORE_X		8
#define HUD_HIGH_X		224
#define HUD_LIVES_X		8
#define HUD_LIVES_Y		(GAME_HEIGHT - 16)
#define HUD_LIFE_WIDTH		16
#define HUD_LIFE_HEIGHT		12
#define HUD_LIFE_STEP		18
#define MESSAGE_Y		100
#define SCORE_DIGITS		7

// A hit's mosaic over the maps: MOSAIC_FRAMES frames, from MOSAIC_SIZE down to 1.
#define MOSAIC_FRAMES		24
#define MOSAIC_SIZE		8

// The stage's random numbers, its own LCG (the art's and the sounds' constants), so a run is always the same.
#define LCG_MULTIPLIER		1103515245u
#define LCG_INCREMENT		12345u
#define LCG_SHIFT		16
#define LCG_SEED		0x7E1Du

typedef enum Kind {
	KIND_GULL,
	KIND_MINE,
	KIND_RAY
} Kind;

typedef struct Enemy {
	bool alive;
	Kind kind;
	int x;
	int y;
	int base_y;
	int hp;
	int timer;
	int flash;
} Enemy;

typedef struct Bolt {
	bool alive;
	int x;
	int y;
	int dy;
} Bolt;

typedef struct Bullet {
	bool alive;
	int x;
	int y;
	int dx;
	int dy;
} Bullet;

typedef struct Item {
	bool alive;
	int x;
	int y;
	int base_y;
	int timer;
} Item;

typedef struct Explosion {
	bool alive;
	int x;
	int y;
	Animation animation;
} Explosion;

// One line of the timeline: at frame, count enemies of kind from y, every gap frames, each step_y lower.
typedef struct Spawn {
	int frame;
	Kind kind;
	int y;
	int count;
	int gap;
	int step_y;
} Spawn;

// The stage: 60 seconds of waves, then the lighthouse-machine once the sea is clear.
static const Spawn _timeline[] = {
	{ 60, KIND_GULL, 60, 5, 16, 0 },
	{ 240, KIND_GULL, 140, 5, 16, 0 },
	{ 420, KIND_MINE, 176, 1, 1, 0 },
	{ 480, KIND_GULL, 40, 6, 12, 12 },
	{ 660, KIND_RAY, 196, 1, 1, 0 },
	{ 720, KIND_MINE, 160, 2, 60, 24 },
	{ 840, KIND_GULL, 100, 8, 10, 0 },
	{ 1020, KIND_RAY, 190, 2, 40, 8 },
	{ 1140, KIND_GULL, 150, 6, 12, -14 },
	{ 1320, KIND_MINE, 184, 3, 45, -12 },
	{ 1500, KIND_GULL, 50, 5, 14, 0 },
	{ 1520, KIND_GULL, 160, 5, 14, 0 },
	{ 1700, KIND_RAY, 186, 3, 30, 6 },
	{ 1900, KIND_GULL, 30, 10, 8, 14 },
	{ 2120, KIND_MINE, 168, 4, 30, 8 },
	{ 2300, KIND_RAY, 200, 2, 20, -10 },
	{ 2400, KIND_GULL, 120, 8, 10, 0 },
	{ 2600, KIND_GULL, 60, 6, 12, 10 },
	{ 2620, KIND_GULL, 170, 6, 12, -10 },
	{ 2820, KIND_MINE, 150, 3, 40, 20 },
	{ 2900, KIND_RAY, 194, 3, 30, -4 },
	{ 3100, KIND_GULL, 80, 12, 8, 6 },
	{ 3300, KIND_RAY, 180, 4, 24, 6 },
	{ 3420, KIND_MINE, 190, 4, 24, -14 },
};
#define TIMELINE_COUNT		((int)(sizeof(_timeline) / sizeof(_timeline[0])))
// The lighthouse-machine comes after the last line, once no enemy is left.
#define BOSS_AFTER		3600

typedef enum BossState {
	BOSS_NONE,
	BOSS_ENTER,
	BOSS_FIGHT,
	BOSS_FALL_STATE,
	BOSS_CLEARED
} BossState;

static struct {
	int x;
	int y;
	int lives;
	int power;
	int charge;
	int shot_timer;
	int dead;
	int safe;
	Animation flap;
} _moth;

static struct {
	BossState state;
	int x;
	int y;
	int hp;
	int timer;
	int flash;
	int arm_angle;
	bool beam;
	bool beam_lit;
	int beam_slope;
} _boss;

static Bolt _bolts[SHOTS_MAX];
static struct {
	bool alive;
	int x;
	int y;
	Animation animation;
} _charged;
static Enemy _enemies[ENEMIES_MAX];
static Bullet _bullets[BULLETS_MAX];
static Item _items[ITEMS_MAX];
static Explosion _explosions[EXPLOSIONS_MAX];

static unsigned int _stage_frame;
static int _scroll;
static int _next_spawn;
static int _spawn_left[TIMELINE_COUNT];
static int _round;
static int _kills;
static int _mosaic;
static bool _paused;
static unsigned int _random;
static int _sea_lines[GAME_LINE_SCROLL_LINES];
static WindowSpan _beam_spans[GAME_HEIGHT];
static int _beam_top;
static int _beam_count;

static int
roll(int below)
{
	_random = (_random * LCG_MULTIPLIER) + LCG_INCREMENT;
	return (int)((_random >> LCG_SHIFT) % (unsigned int)below);
}

static int
absolute(int v)
{
	return (v < 0) ? -v : v;
}

// A vector's length without a square root: the larger side and half the smaller, within 12% (octagonal distance).
static int
roughLength(int dx, int dy)
{
	const int a = absolute(dx);
	const int b = absolute(dy);

	return (a > b) ? (a + (b / 2)) : (b + (a / 2));
}

static void
addScore(int points)
{
	score += points;
}

static void
explode(int x, int y)
{
	for (int i = 0; i < EXPLOSIONS_MAX; i++) {
		if (!_explosions[i].alive) {
			_explosions[i].alive = true;
			_explosions[i].x = x;
			_explosions[i].y = y;
			_explosions[i].animation = (Animation){ .first = 0, .count = (unsigned short)explosion_sprite.frames,
			    .ticks = EXPLOSION_TICKS, .loop = false };
			return;
		}
	}
}

static void
fireBullet(int x, int y, int dx, int dy)
{
	for (int i = 0; i < BULLETS_MAX; i++) {
		if (!_bullets[i].alive) {
			_bullets[i] = (Bullet){ .alive = true, .x = x, .y = y, .dx = dx, .dy = dy };
			return;
		}
	}
}

// A bullet from (x, y) towards the moth, speed 1/256 dots a frame, turned by spread 1/256 dots across.
static void
fireAimed(int x, int y, int speed, int spread)
{
	const int dx = _moth.x - x;
	const int dy = _moth.y - y;
	const int length = roughLength(TO_DOTS(dx), TO_DOTS(dy));

	if (length == 0) {
		return;
	}
	const int vx = (TO_DOTS(dx) * speed) / length;
	const int vy = (TO_DOTS(dy) * speed) / length;

	// The spread is across the way it flies: the vector turned a quarter, in its share.
	fireBullet(x, y, vx - ((vy * spread) / speed), vy + ((vx * spread) / speed));
}

static void
dropItem(int x, int y)
{
	for (int i = 0; i < ITEMS_MAX; i++) {
		if (!_items[i].alive) {
			_items[i] = (Item){ .alive = true, .x = x, .y = y, .base_y = y };
			return;
		}
	}
}

static void
spawnEnemy(Kind kind, int y)
{
	static const int hp[] = { [KIND_GULL] = GULL_HP, [KIND_MINE] = MINE_HP, [KIND_RAY] = RAY_HP };

	for (int i = 0; i < ENEMIES_MAX; i++) {
		if (!_enemies[i].alive) {
			_enemies[i] = (Enemy){ .alive = true, .kind = kind, .x = SPAWN_X * SUB, .y = y * SUB,
			    .base_y = y * SUB, .hp = hp[kind], .timer = 0, .flash = 0 };
			return;
		}
	}
}

static void
resetStage(void)
{
	for (int i = 0; i < ENEMIES_MAX; i++) {
		_enemies[i].alive = false;
	}
	for (int i = 0; i < BULLETS_MAX; i++) {
		_bullets[i].alive = false;
	}
	for (int i = 0; i < ITEMS_MAX; i++) {
		_items[i].alive = false;
	}
	for (int i = 0; i < TIMELINE_COUNT; i++) {
		_spawn_left[i] = 0;
	}
	_stage_frame = 0;
	_next_spawn = 0;
	_boss.state = BOSS_NONE;
	_boss.beam = false;
}

static void
placeMoth(void)
{
	_moth.x = PLAYER_START_X * SUB;
	_moth.y = PLAYER_START_Y * SUB;
	_moth.charge = 0;
	_moth.shot_timer = 0;
	_moth.dead = 0;
	_moth.safe = PLAYER_SAFE;
}

static void
playEnter(void)
{
	useStageMaps();
	// The first line scroll call places the maps again with the screen off a field (setTileMapLineScroll): here,
	// where the loads are, and every frame after it.
	for (int i = 0; i < GAME_LINE_SCROLL_LINES; i++) {
		_sea_lines[i] = 0;
	}
	setTileMapLineScroll(sea_layer, _sea_lines);
	setTileMapFront(fog_layer, true);
	setTileMapBlend(fog_layer, FOG_SHARE);

	for (int i = 0; i < SHOTS_MAX; i++) {
		_bolts[i].alive = false;
	}
	for (int i = 0; i < EXPLOSIONS_MAX; i++) {
		_explosions[i].alive = false;
	}
	_charged.alive = false;
	_moth.lives = PLAYER_LIVES;
	_moth.power = 0;
	_moth.flap = (Animation){ .first = 0, .count = (unsigned short)player_sprite.frames, .ticks = PLAYER_FLAP_TICKS,
	    .loop = true };
	placeMoth();
	resetStage();
	_round = 0;
	_kills = 0;
	_mosaic = 0;
	_paused = false;
	_scroll = 0;
	_random = LCG_SEED;
	score = 0;
	if (practice) {
		// The timeline over: the lighthouse-machine comes on the next frame.
		_stage_frame = BOSS_AFTER;
		_next_spawn = TIMELINE_COUNT;
	}
	playMusic(tide_music, true);
}

static void
hitMoth(void)
{
	explode(TO_DOTS(_moth.x), TO_DOTS(_moth.y));
	playSound(hit_sound);
	_moth.lives--;
	_moth.dead = (_moth.lives > 0) ? PLAYER_RESPAWN : PLAYER_LAST_WAIT;
	_moth.power = (_moth.power > 0) ? (_moth.power - 1) : 0;
	_charged.alive = false;
	_mosaic = MOSAIC_FRAMES;
}

static bool
mothHittable(void)
{
	return (_moth.dead == 0) && (_moth.safe == 0);
}

static void
fireBolts(void)
{
	static const int fan[POWER_MAX + 1][3] = { { 0 }, { -SHOT_PAIR_GAP, SHOT_PAIR_GAP }, { 0, -1, 1 } };
	static const int count[POWER_MAX + 1] = { 1, 2, 3 };
	const int level = _moth.power;
	int fired = 0;

	for (int i = 0; (i < SHOTS_MAX) && (fired < count[level]); i++) {
		if (_bolts[i].alive) {
			continue;
		}
		Bolt * const bolt = &_bolts[i];

		bolt->alive = true;
		bolt->x = _moth.x + ((player_sprite.width / 2) * SUB);
		bolt->y = _moth.y - ((shot_sprite.height / 2) * SUB);
		bolt->dy = 0;
		if (level == 1) {
			bolt->y += fan[level][fired] * SUB;
		} else if (level == 2) {
			bolt->dy = fan[level][fired] * SHOT_SPREAD;
		}
		fired++;
	}
	if (fired > 0) {
		playSoundEx(shot_sound, GAME_VOLUME_MAX / 2, 0, false);
	}
}

static void
updateMoth(void)
{
	if (_moth.dead > 0) {
		if (--_moth.dead == 0) {
			if (_moth.lives == 0) {
				setScene(&over_scene);
				return;
			}
			placeMoth();
		}
		return;
	}
	if (_moth.safe > 0) {
		_moth.safe--;
	}
	if (isActionDown(ACTION_UP)) {
		_moth.y -= PLAYER_SPEED;
	}
	if (isActionDown(ACTION_DOWN)) {
		_moth.y += PLAYER_SPEED;
	}
	if (isActionDown(ACTION_LEFT)) {
		_moth.x -= PLAYER_SPEED;
	}
	if (isActionDown(ACTION_RIGHT)) {
		_moth.x += PLAYER_SPEED;
	}
	// The moth's place is its lantern, the sprite's middle: it stays whole on the screen.
	const int half_w = (player_sprite.width / 2) * SUB;
	const int half_h = (player_sprite.height / 2) * SUB;

	_moth.x = (_moth.x < half_w) ? half_w : _moth.x;
	_moth.x = (_moth.x > (GAME_WIDTH * SUB) - half_w) ? (GAME_WIDTH * SUB) - half_w : _moth.x;
	_moth.y = (_moth.y < (PLAYER_TOP * SUB) + half_h) ? (PLAYER_TOP * SUB) + half_h : _moth.y;
	_moth.y = (_moth.y > (PLAYER_BOTTOM * SUB)) ? (PLAYER_BOTTOM * SUB) : _moth.y;
	updateAnimation(&_moth.flap);

	if (_moth.shot_timer > 0) {
		_moth.shot_timer--;
	}
	if (isActionDown(ACTION_FIRE) && (_moth.shot_timer == 0)) {
		fireBolts();
		_moth.shot_timer = SHOT_INTERVAL;
	}
	if (isActionDown(ACTION_CHARGE)) {
		_moth.charge = (_moth.charge < CHARGE_FULL) ? (_moth.charge + 1) : CHARGE_FULL;
	} else {
		if ((_moth.charge == CHARGE_FULL) && !_charged.alive) {
			_charged.alive = true;
			_charged.x = _moth.x + (half_w / 2);
			_charged.y = _moth.y;
			_charged.animation = (Animation){ .first = 0, .count = (unsigned short)charge_sprite.frames,
			    .ticks = CHARGE_FRAME_TICKS, .loop = true };
			playSound(charge_sound);
		}
		_moth.charge = 0;
	}
}

static void
killEnemy(Enemy *enemy)
{
	static const int points[] = { [KIND_GULL] = GULL_SCORE, [KIND_MINE] = MINE_SCORE, [KIND_RAY] = RAY_SCORE };
	const int x = TO_DOTS(enemy->x);
	const int y = TO_DOTS(enemy->y);

	enemy->alive = false;
	explode(x, y);
	playSound(boom_sound);
	addScore(points[enemy->kind]);
	_kills++;
	if ((enemy->kind == KIND_RAY) || ((_kills % ITEM_KILLS) == 0)) {
		dropItem(enemy->x, enemy->y);
	}
	if (enemy->kind == KIND_MINE) {
		const int burst = MINE_BURST + _round;

		for (int i = 0; i < burst; i++) {
			const int phase = (i * PHASE_TURN) / burst;

			fireBullet(enemy->x, enemy->y, wave(phase + PHASE_QUARTER, MINE_BURST_SPEED),
			    wave(phase, MINE_BURST_SPEED));
		}
	}
}

static int
enemyRadius(Kind kind)
{
	static const int radius[] = { [KIND_GULL] = GULL_RADIUS, [KIND_MINE] = MINE_RADIUS, [KIND_RAY] = RAY_RADIUS };

	return radius[kind];
}

// The bolts and the charged shot against a circle; returns the damage done this frame.
static int
shotsAgainst(int x, int y, int radius)
{
	int damage = 0;

	for (int i = 0; i < SHOTS_MAX; i++) {
		Bolt * const bolt = &_bolts[i];

		if (!bolt->alive) {
			continue;
		}
		const Rectangle box = { .x = TO_DOTS(bolt->x), .y = TO_DOTS(bolt->y), .width = shot_sprite.width,
		    .height = shot_sprite.height };

		if (checkCollisionCircleRectangle(x, y, radius, box)) {
			bolt->alive = false;
			damage += SHOT_DAMAGE;
		}
	}
	if (_charged.alive &&
	    checkCollisionCircles(x, y, radius, TO_DOTS(_charged.x), TO_DOTS(_charged.y), CHARGE_RADIUS)) {
		damage += CHARGE_DAMAGE;
	}
	return damage;
}

static void
updateEnemies(void)
{
	for (int i = 0; i < ENEMIES_MAX; i++) {
		Enemy * const enemy = &_enemies[i];

		if (!enemy->alive) {
			continue;
		}
		enemy->timer++;
		if (enemy->flash > 0) {
			enemy->flash--;
		}
		switch (enemy->kind) {
		case KIND_GULL:
			enemy->x -= GULL_SPEED;
			enemy->y = enemy->base_y + wave(enemy->timer * GULL_SWING_SPEED, GULL_SWING * SUB);
			break;
		case KIND_MINE:
			enemy->x -= MINE_SPEED;
			enemy->y = enemy->base_y + wave(enemy->timer * MINE_BOB_SPEED, MINE_BOB * SUB);
			break;
		case KIND_RAY:
			enemy->x -= (enemy->x > (RAY_CRUISE_X * SUB)) ? RAY_SPEED : RAY_CRUISE_SPEED;
			// It climbs towards the moth's height while it cruises.
			if (enemy->x <= (RAY_CRUISE_X * SUB)) {
				enemy->y += (_moth.y < enemy->y) ? -RAY_CLIMB : RAY_CLIMB;
			}
			if ((enemy->timer % RAY_FIRE_INTERVAL) == RAY_FIRE_FIRST) {
				fireAimed(enemy->x, enemy->y, AIMED_SPEED + (_round * SUB / 2), 0);
			}
			break;
		}
		if (enemy->x < (LEAVE_X * SUB)) {
			enemy->alive = false;
			continue;
		}
		const int x = TO_DOTS(enemy->x);
		const int y = TO_DOTS(enemy->y);
		const int radius = enemyRadius(enemy->kind);
		const int damage = shotsAgainst(x, y, radius);

		if (damage > 0) {
			enemy->hp -= damage;
			enemy->flash = FLASH_FRAMES;
			if (enemy->hp <= 0) {
				killEnemy(enemy);
				continue;
			}
		}
		if (mothHittable() &&
		    checkCollisionCircles(x, y, radius, TO_DOTS(_moth.x), TO_DOTS(_moth.y), PLAYER_HIT_RADIUS)) {
			hitMoth();
		}
	}
}

static void
updateShots(void)
{
	for (int i = 0; i < SHOTS_MAX; i++) {
		Bolt * const bolt = &_bolts[i];

		if (!bolt->alive) {
			continue;
		}
		bolt->x += SHOT_SPEED;
		bolt->y += bolt->dy;
		if ((TO_DOTS(bolt->x) >= GAME_WIDTH) || (TO_DOTS(bolt->y) < 0) || (TO_DOTS(bolt->y) >= GAME_HEIGHT)) {
			bolt->alive = false;
		}
	}
	if (_charged.alive) {
		_charged.x += CHARGE_SPEED;
		updateAnimation(&_charged.animation);
		if (TO_DOTS(_charged.x) - CHARGE_RADIUS >= GAME_WIDTH) {
			_charged.alive = false;
		}
	}
}

static void
updateBullets(void)
{
	for (int i = 0; i < BULLETS_MAX; i++) {
		Bullet * const bullet = &_bullets[i];

		if (!bullet->alive) {
			continue;
		}
		bullet->x += bullet->dx;
		bullet->y += bullet->dy;
		const int x = TO_DOTS(bullet->x);
		const int y = TO_DOTS(bullet->y);

		if ((x < -BULLET_RADIUS) || (x >= GAME_WIDTH + BULLET_RADIUS) || (y < -BULLET_RADIUS) ||
		    (y >= GAME_HEIGHT + BULLET_RADIUS)) {
			bullet->alive = false;
			continue;
		}
		if (mothHittable() &&
		    checkCollisionCircles(x, y, BULLET_RADIUS, TO_DOTS(_moth.x), TO_DOTS(_moth.y), PLAYER_HIT_RADIUS)) {
			bullet->alive = false;
			hitMoth();
		}
	}
}

static void
updateItems(void)
{
	for (int i = 0; i < ITEMS_MAX; i++) {
		Item * const item = &_items[i];

		if (!item->alive) {
			continue;
		}
		item->timer++;
		item->x -= ITEM_SPEED;
		item->y = item->base_y + wave(item->timer * ITEM_BOB_SPEED, ITEM_BOB * SUB);
		if (item->x < (LEAVE_X * SUB)) {
			item->alive = false;
			continue;
		}
		if ((_moth.dead == 0) && checkCollisionCircles(TO_DOTS(item->x), TO_DOTS(item->y), ITEM_RADIUS,
		    TO_DOTS(_moth.x), TO_DOTS(_moth.y), (player_sprite.height / 2))) {
			item->alive = false;
			playSound(item_sound);
			if (_moth.power < POWER_MAX) {
				_moth.power++;
			} else {
				addScore(ITEM_SCORE);
			}
		}
	}
}

static void
updateExplosions(void)
{
	for (int i = 0; i < EXPLOSIONS_MAX; i++) {
		if (_explosions[i].alive) {
			updateAnimation(&_explosions[i].animation);
			if (isAnimationOver(&_explosions[i].animation)) {
				_explosions[i].alive = false;
			}
		}
	}
}

static void
updateTimeline(void)
{
	while ((_next_spawn < TIMELINE_COUNT) && (_timeline[_next_spawn].frame <= (int)_stage_frame)) {
		_spawn_left[_next_spawn] = _timeline[_next_spawn].count;
		_next_spawn++;
	}
	for (int i = 0; i < _next_spawn; i++) {
		const Spawn * const line = &_timeline[i];

		if (_spawn_left[i] == 0) {
			continue;
		}
		const int done = line->count - _spawn_left[i];

		if (((int)_stage_frame - line->frame) == (done * line->gap)) {
			spawnEnemy(line->kind, line->y + (done * line->step_y));
			_spawn_left[i]--;
		}
	}
}

static bool
enemiesLeft(void)
{
	for (int i = 0; i < ENEMIES_MAX; i++) {
		if (_enemies[i].alive) {
			return true;
		}
	}
	return false;
}

// The beam's spans, a line each from its first lit line: the cone from the eye leftwards (BEAM_SPREAD's comment).
// At d dots from the eye, line y is lit when |y - eye_y - slope * d / BEAM_SLOPE_ONE| <= d / BEAM_SPREAD + BEAM_CORE:
// both sides are linear in d, so each line is lit from its least d to the screen's left edge.
static void
buildBeam(int eye_x, int eye_y, int slope)
{
	const int up = slope + (BEAM_SLOPE_ONE / BEAM_SPREAD);
	const int down = (BEAM_SLOPE_ONE / BEAM_SPREAD) - slope;

	_beam_count = 0;
	_beam_top = 0;
	for (int y = 0; y < GAME_HEIGHT; y++) {
		const int delta = y - eye_y;
		// d * up / BEAM_SLOPE_ONE >= delta - BEAM_CORE, and d * down / BEAM_SLOPE_ONE >= -delta - BEAM_CORE.
		const int a = ((delta - BEAM_CORE) * BEAM_SLOPE_ONE + up - 1) / up;
		const int b = ((-delta - BEAM_CORE) * BEAM_SLOPE_ONE + down - 1) / down;
		int least = (a > b) ? a : b;

		least = (least < 0) ? 0 : least;
		if (least >= eye_x) {
			if (_beam_count > 0) {
				break;
			}
			continue;
		}
		if (_beam_count == 0) {
			_beam_top = y;
		}
		_beam_spans[_beam_count].x = 0;
		_beam_spans[_beam_count].width = eye_x - least;
		_beam_count++;
	}
}

static bool
inBeam(int x, int y)
{
	const int line = y - _beam_top;

	return (_beam_count > 0) && (line >= 0) && (line < _beam_count) &&
	    (x >= _beam_spans[line].x) && (x < _beam_spans[line].x + _beam_spans[line].width);
}

static void
updateBoss(void)
{
	switch (_boss.state) {
	case BOSS_NONE:
		if (((int)_stage_frame >= BOSS_AFTER) && !enemiesLeft()) {
			_boss.state = BOSS_ENTER;
			_boss.x = BOSS_ENTER_X * SUB;
			_boss.hp = BOSS_HP + (_round * BOSS_HP / 2);
			_boss.timer = 0;
			_boss.flash = 0;
		}
		return;
	case BOSS_ENTER:
		_boss.x -= BOSS_ENTER_SPEED;
		if (_boss.x <= (BOSS_HOLD_X * SUB)) {
			_boss.x = BOSS_HOLD_X * SUB;
			_boss.state = BOSS_FIGHT;
			_boss.timer = 0;
		}
		break;
	case BOSS_FIGHT:
		break;
	case BOSS_FALL_STATE:
		_boss.timer++;
		if ((_boss.timer % BOSS_FALL_STEP) == 0) {
			explode(TO_DOTS(_boss.x) + roll(boss_sprite.width), TO_DOTS(_boss.y) + roll(boss_sprite.height));
			playSound(boom_sound);
		}
		if (_boss.timer >= BOSS_FALL) {
			_boss.state = BOSS_CLEARED;
			_boss.timer = 0;
		}
		return;
	case BOSS_CLEARED:
		if (++_boss.timer >= CLEAR_FRAMES) {
			// The next loop, faster: the bullets one step quicker and the mines' bursts larger (_round).
			_round++;
			resetStage();
		}
		return;
	}

	_boss.y = (BOSS_Y * SUB) + wave(_stage_frame * BOSS_BOB_SPEED, BOSS_BOB * SUB);
	_boss.arm_angle = wave(_stage_frame * BOSS_ARM_SWING_SPEED, BOSS_ARM_SWING);
	if (_boss.flash > 0) {
		_boss.flash--;
	}
	const int head_x = TO_DOTS(_boss.x) + (boss_sprite.width / 2);
	const int head_y = TO_DOTS(_boss.y) + (boss_sprite.height / 2);
	const int eye_x = TO_DOTS(_boss.x) + BOSS_EYE_X;
	const int eye_y = TO_DOTS(_boss.y) + BOSS_EYE_Y;

	_boss.beam = false;
	_boss.beam_lit = false;
	if (_boss.state == BOSS_FIGHT) {
		const int step = _boss.timer % BOSS_CYCLE;

		_boss.timer++;
		if (step < BOSS_BEAM_START) {
			if ((step % BOSS_FAN_INTERVAL) == 0) {
				const int speed = AIMED_SPEED + (_round * SUB / 2);

				fireAimed(eye_x * SUB, eye_y * SUB, speed, 0);
				fireAimed(eye_x * SUB, eye_y * SUB, speed, -BOSS_FAN_SPREAD);
				fireAimed(eye_x * SUB, eye_y * SUB, speed, BOSS_FAN_SPREAD);
			}
		} else {
			const int beam = step - BOSS_BEAM_START;

			_boss.beam = true;
			_boss.beam_lit = (beam >= BOSS_BEAM_WARN);
			_boss.beam_slope = wave(beam * BOSS_BEAM_SWEEP_SPEED, BOSS_BEAM_SWEEP);
			buildBeam(eye_x, eye_y, _boss.beam_slope);
			if (_boss.beam_lit && mothHittable() && inBeam(TO_DOTS(_moth.x), TO_DOTS(_moth.y))) {
				hitMoth();
			}
		}

		const int damage = shotsAgainst(head_x, head_y, BOSS_RADIUS);

		if (damage > 0) {
			_boss.hp -= damage;
			_boss.flash = FLASH_FRAMES;
			if (_boss.hp <= 0) {
				_boss.state = BOSS_FALL_STATE;
				_boss.timer = 0;
				_boss.beam = false;
				addScore(BOSS_SCORE * (_round + 1));
				for (int i = 0; i < BULLETS_MAX; i++) {
					_bullets[i].alive = false;
				}
				return;
			}
		}
	}
	// The claw at the arm's end, turned about the shoulder: (-reach, 0) turned clockwise by the swing.
	const int shoulder_x = TO_DOTS(_boss.x) + BOSS_SHOULDER_X;
	const int shoulder_y = TO_DOTS(_boss.y) + BOSS_SHOULDER_Y;
	const int claw_x = shoulder_x - wave(_boss.arm_angle + PHASE_QUARTER, BOSS_ARM_REACH);
	const int claw_y = shoulder_y - wave(_boss.arm_angle, BOSS_ARM_REACH);

	if (mothHittable() && (checkCollisionCircles(claw_x, claw_y, BOSS_CLAW_RADIUS, TO_DOTS(_moth.x),
	    TO_DOTS(_moth.y), PLAYER_HIT_RADIUS) || checkCollisionCircles(head_x, head_y, BOSS_RADIUS,
	    TO_DOTS(_moth.x), TO_DOTS(_moth.y), PLAYER_HIT_RADIUS))) {
		hitMoth();
	}
}

static void
playUpdate(void)
{
	if (isActionPressed(ACTION_START)) {
		_paused = !_paused;
	}
	if (_paused) {
		return;
	}
	_stage_frame++;
	_scroll += SCROLL_SPEED;
	updateTimeline();
	updateMoth();
	updateShots();
	updateEnemies();
	updateBoss();
	updateBullets();
	updateItems();
	updateExplosions();
	if (_mosaic > 0) {
		_mosaic--;
	}
}

// The mosaic over the three maps behind the sprites. The VDP2 has one size for all its screens (MZCTL), and
// setTileMapMosaic stops a map's new size while another map has the old one: each map goes back to 1 first.
//? libgame2d has no call that changes the size of several maps at once (s11-ember's proposal 5).
static void
setMosaic(int size)
{
	setTileMapMosaic(sky_layer, 1);
	setTileMapMosaic(sea_layer, 1);
	setTileMapMosaic(cliffs_layer, 1);
	if (size > 1) {
		setTileMapMosaic(sky_layer, size);
		setTileMapMosaic(sea_layer, size);
		setTileMapMosaic(cliffs_layer, size);
	}
}

static void
drawWorld(void)
{
	const int dots = TO_DOTS(_scroll);
	const unsigned int frame = getFrameCount();

	clearBackgroundGradient(NIGHT_TOP, NIGHT_HORIZON);
	drawTileMap(sky_layer, -WRAP(dots / SKY_DIVISOR, FAR_WRAP), 0);
	drawTileMap(sea_layer, 0, 0);
	drawTileMap(cliffs_layer, -WRAP(dots / CLIFFS_DIVISOR, FAR_WRAP), 0);
	drawTileMap(fog_layer, -WRAP((dots * FOG_NUMERATOR) / FOG_DENOMINATOR, FAR_WRAP), 0);

	// Each line of the sea at its depth's pace, and swaying: the map shown further right as the stage goes on.
	for (int y = 0; y < GAME_LINE_SCROLL_LINES; y++) {
		const int depth = (y > HORIZON_LINE) ? (y - HORIZON_LINE) : 0;
		const int pace = (dots / SEA_FAR_DIVISOR) + ((dots * depth * SEA_DEPTH_STEP) / GAME_SCALE_ONE);
		const int sway = (y >= HORIZON_LINE) ? wave((int)(frame * SEA_SWAY_SPEED) + (y * SEA_SWAY_LINE), SEA_SWAY) : 0;

		_sea_lines[y] = WRAP(pace + sway + sea_layer.width, sea_layer.width);
	}
	setTileMapLineScroll(sea_layer, _sea_lines);

	const int mosaic = (_mosaic * MOSAIC_SIZE) / MOSAIC_FRAMES;

	setMosaic((mosaic < 1) ? 1 : mosaic);

	// The beam lights the fog inside its cone, and the fog elsewhere is gone in its glare.
	if (_boss.beam && (_beam_count > 0)) {
		setWindowLines(SCREEN_WINDOW_0, _beam_top, _beam_count, _beam_spans);
		setTileMapWindow(fog_layer, SCREEN_WINDOW_0, WINDOW_SHOWS_INSIDE);
		setTileMapBlend(fog_layer, _boss.beam_lit ? FOG_LIT_SHARE : FOG_SHARE);
	} else {
		setTileMapWindow(fog_layer, SCREEN_WINDOW_0, WINDOW_SHOWS_ALL);
		setTileMapBlend(fog_layer, FOG_SHARE);
	}
}

static void
drawBoss(void)
{
	if ((_boss.state == BOSS_NONE) || (_boss.state == BOSS_CLEARED)) {
		return;
	}
	if ((_boss.flash > 0) && ((_boss.flash % 2) == 1)) {
		return;
	}
	const int x = TO_DOTS(_boss.x);
	const int y = TO_DOTS(_boss.y);
	const int shoulder_x = x + BOSS_SHOULDER_X;
	const int shoulder_y = y + BOSS_SHOULDER_Y;
	// The arm's middle, half its length out from the shoulder along the swing.
	const int arm_x = shoulder_x - wave(_boss.arm_angle + PHASE_QUARTER, BOSS_ARM_HALF);
	const int arm_y = shoulder_y - wave(_boss.arm_angle, BOSS_ARM_HALF);

	drawSpriteRotated(boss_arm_sprite, 0, arm_x, arm_y, _boss.arm_angle * (GAME_TURN / PHASE_TURN), GAME_SCALE_ONE,
	    FLIP_NONE);
	drawSpriteFrame(boss_sprite, _boss.beam ? 1 : 0, x, y, FLIP_NONE);
}

static void
drawActors(void)
{
	for (int i = 0; i < ITEMS_MAX; i++) {
		if (_items[i].alive) {
			drawSpriteFrame(item_sprite, (_items[i].timer / ITEM_FRAME_TICKS) % item_sprite.frames,
			    TO_DOTS(_items[i].x) - (item_sprite.width / 2), TO_DOTS(_items[i].y) - (item_sprite.height / 2),
			    FLIP_NONE);
		}
	}
	for (int i = 0; i < ENEMIES_MAX; i++) {
		const Enemy * const enemy = &_enemies[i];

		if (!enemy->alive || ((enemy->flash % 2) == 1)) {
			continue;
		}
		const int x = TO_DOTS(enemy->x);
		const int y = TO_DOTS(enemy->y);

		switch (enemy->kind) {
		case KIND_GULL:
			drawSpriteFrame(gull_sprite, (enemy->timer / GULL_FLAP_TICKS) % gull_sprite.frames,
			    x - (gull_sprite.width / 2), y - (gull_sprite.height / 2), FLIP_NONE);
			break;
		case KIND_MINE:
			drawSpriteRotated(mine_sprite, 0, x, y, enemy->timer * MINE_TURN, GAME_SCALE_ONE, FLIP_NONE);
			break;
		case KIND_RAY:
			drawSpriteFrame(ray_sprite, (enemy->timer / RAY_FLAP_TICKS) % ray_sprite.frames,
			    x - (ray_sprite.width / 2), y - (ray_sprite.height / 2), FLIP_NONE);
			break;
		}
	}
	drawBoss();
	for (int i = 0; i < SHOTS_MAX; i++) {
		if (_bolts[i].alive) {
			drawSpriteFrame(shot_sprite, (int)(getFrameCount() % (unsigned int)shot_sprite.frames),
			    TO_DOTS(_bolts[i].x), TO_DOTS(_bolts[i].y), FLIP_NONE);
		}
	}
	if (_charged.alive) {
		drawAnimation(charge_sprite, &_charged.animation, TO_DOTS(_charged.x) - (charge_sprite.width / 2),
		    TO_DOTS(_charged.y) - (charge_sprite.height / 2), FLIP_NONE);
	}
	const bool blink = (_moth.safe > 0) && (((_moth.safe / PLAYER_BLINK) % 2) == 1);

	if ((_moth.dead == 0) && !blink) {
		const int x = TO_DOTS(_moth.x);
		const int y = TO_DOTS(_moth.y);

		drawAnimation(player_sprite, &_moth.flap, x - (player_sprite.width / 2), y - (player_sprite.height / 2),
		    FLIP_NONE);
		// The charge gathering at the lantern, its size the charge's share.
		if (_moth.charge > 0) {
			const int side = (charge_sprite.width * _moth.charge) / CHARGE_FULL;

			drawSpriteScaled(charge_sprite, (_moth.charge == CHARGE_FULL) ? 1 : 0, x + (player_sprite.width / 2) -
			    (side / 2), y - (side / 2), side, side, FLIP_NONE);
		}
	}
	for (int i = 0; i < EXPLOSIONS_MAX; i++) {
		const Explosion * const explosion = &_explosions[i];

		if (!explosion->alive) {
			continue;
		}
		const int frame = getAnimationFrame(&explosion->animation);
		const int x = explosion->x - (explosion_sprite.width / 2);
		const int y = explosion->y - (explosion_sprite.height / 2);

		if (frame >= EXPLOSION_SMOKE) {
			drawSpriteBlend(explosion_sprite, frame, x, y, EXPLOSION_SMOKE_SHARE, FLIP_NONE);
		} else {
			drawSpriteFrame(explosion_sprite, frame, x, y, FLIP_NONE);
		}
	}
	for (int i = 0; i < BULLETS_MAX; i++) {
		if (_bullets[i].alive) {
			drawSpriteFrame(bullet_sprite, (int)((getFrameCount() / BULLET_FRAME_TICKS) %
			    (unsigned int)bullet_sprite.frames), TO_DOTS(_bullets[i].x) - (bullet_sprite.width / 2),
			    TO_DOTS(_bullets[i].y) - (bullet_sprite.height / 2), FLIP_NONE);
		}
	}
}

static void
drawHud(void)
{
	char text[SCORE_DIGITS + 4];

	formatNumber(text, score, SCORE_DIGITS);
	drawText(text, HUD_SCORE_X, HUD_Y, INK_SCORE);
	text[0] = 'H';
	text[1] = 'I';
	text[2] = ' ';
	formatNumber(&text[3], (score > high_score) ? score : high_score, SCORE_DIGITS);
	drawText(text, HUD_HIGH_X, HUD_Y, INK_DIM);
	// The lives left besides the one in play.
	for (int i = 0; i < _moth.lives - 1; i++) {
		drawSpriteScaled(player_sprite, 0, HUD_LIVES_X + (i * HUD_LIFE_STEP), HUD_LIVES_Y, HUD_LIFE_WIDTH,
		    HUD_LIFE_HEIGHT, FLIP_NONE);
	}
	if (_moth.charge > 0) {
		drawRectangle(GAUGE_X, GAUGE_Y, GAUGE_WIDTH, GAUGE_HEIGHT, INK_DIM);
		drawRectangle(GAUGE_X, GAUGE_Y, (GAUGE_WIDTH * _moth.charge) / CHARGE_FULL, GAUGE_HEIGHT,
		    (_moth.charge == CHARGE_FULL) ? COLOR_WHITE : COLOR_ORANGE);
	}
	if ((_boss.state == BOSS_ENTER) || (_boss.state == BOSS_FIGHT)) {
		const int full = BOSS_HP + (_round * BOSS_HP / 2);

		drawRectangle(BOSS_BAR_X, BOSS_BAR_Y, BOSS_BAR_WIDTH, BOSS_BAR_HEIGHT, INK_DIM);
		drawRectangle(BOSS_BAR_X, BOSS_BAR_Y, (BOSS_BAR_WIDTH * _boss.hp) / full, BOSS_BAR_HEIGHT, COLOR_MAGENTA);
	}
	if (_boss.state == BOSS_CLEARED) {
		drawCentered("THE TIDE TURNS", MESSAGE_Y, INK_TITLE);
	}
	if (_paused) {
		drawCentered("PAUSED", MESSAGE_Y, INK_TEXT);
	}
}

static void
playDraw(void)
{
	drawWorld();
	drawActors();
	drawHud();
#ifdef EMBER_CONTROL
	vdp2_tvmd_vblank_in_next_wait(1);
#endif
}

static void
playLeave(void)
{
	stopMusic();
	setMosaic(1);
}

const Scene play_scene = { .enter = playEnter, .update = playUpdate, .draw = playDraw, .leave = playLeave };
