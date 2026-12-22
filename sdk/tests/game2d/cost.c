/**
 *    Name:         cost.c
 *    Description:  What libgame2d's calls cost the master SH-2 (#46): each one timed with the free-running timer, for
 *                  game2d.h. cost.py reads the results. The first row is a loop whose cycles are known, the control.
 *    Version:      0.2.2
 *    Created:      30-11-2026
 *    Modified:     21-12-2026 (0.2.2: drawTriangle and drawQuad, #872), 04-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <game2d.h>

#include "beep.h"
#include "plane.h"
#include "sheet4.h"

// The results in VDP2 VRAM, from bank A1's start, where nothing of the program is (its map's tiles and names go to
// A0 and B1): MAGIC, the rows, and two longwords a row, the timer's counts and the calls. cost.py has the same
// places and the rows' names.
#define RESULTS ((volatile uint32_t *)VDP2_VRAM_ADDR(1, 0x00000))
#define RESULTS_MAGIC 0x434F5354UL	// "COST"
#define RESULTS_ROWS 2

// Each row is the least of this many passes, one a frame, right after endFrame.
#define PASSES 8

// A pass runs with the SH-2's interrupts masked: every pass starts at the same point of the frame, so an interrupt
// that comes there comes in all eight and the least doesn't leave it out. The pad's: Janus continues its INTBACK
// with OPE 1, collected from V-BLANK-OUT (ST-169-R1 p.56), and the console's SMPC interrupted 298-307 us after it
// for an INTBACK of the peripherals alone with OPE 1 (#426), inside a pass; //? the continue's own time isn't
// measured, the native gives it the same (#281). An interrupt held by the mask is taken when the pass ends. 15 is
// SR's highest level (SH7604 Hardware Manual, SR's I3-I0); NMI isn't masked and nothing here raises it.
#define PASS_MASK 15

// The control: a loop of DT and a taken BF, 1 and 3 cycles (SH7604 Hardware Manual, the instructions' execution
// states).
#define CONTROL_TURNS 4000

typedef struct row {
	void (*call)(void);
	unsigned int calls;
} row_t;

static Sprite _ship;
static TileMap _map;
static Sound _beep;
static Animation _walk = { .first = 0, .count = 3, .ticks = 8, .loop = true };
// What the calls return goes here, so none is taken out.
static volatile int _result;

static const SpriteAsset _ship_asset = SPRITE_ASSET(sheet4, SHEET4);
static const TileMapAsset _map_asset = TILE_MAP_ASSET(plane, PLANE);
static const SoundAsset _beep_asset = SOUND_ASSET(beep, BEEP);

//? The native reads the timer 256 low when its low byte carries between the two bytes of a read (#313). A read is
//? taken when the next one is at most this many counts after it, which a wrong one isn't.
#define READ_COUNTS 32

static uint16_t
_counts_get(void)
{
	while (true) {
		const uint16_t first = cpu_frt_count_get();
		const uint16_t second = cpu_frt_count_get();

		if ((uint16_t)(second - first) <= READ_COUNTS) {
			return first;
		}
	}
}

static void
_control(void)
{
	uint32_t turns = CONTROL_TURNS;

	__asm__ volatile (
		"1:\n"
		"\tdt %0\n"
		"\tbf 1b\n"
		: "+r" (turns)
		:
		: "t");
}

static void _nothing(void) { __asm__ volatile (""); }
static void _rectangle(void) { drawRectangle(10, 10, 100, 50, COLOR_RED); }
static void _rectangle_off(void) { drawRectangle(400, 10, 100, 50, COLOR_RED); }
static void _line(void) { drawLine(0, 0, 100, 90, COLOR_RED); }
static void _triangle(void) { drawTriangle(40, 20, 20, 60, 60, 60, COLOR_RED); }
static void _quad(void) { drawQuad(100, 90, 130, 115, 100, 140, 70, 115, COLOR_RED); }
static void _circle_0(void) { drawCircle(160, 112, 0, COLOR_RED); }
static void _circle_4(void) { drawCircle(160, 112, 4, COLOR_RED); }
static void _circle_8(void) { drawCircle(160, 112, 8, COLOR_RED); }
static void _circle_16(void) { drawCircle(160, 112, 16, COLOR_RED); }
static void _circle_30(void) { drawCircle(160, 112, 30, COLOR_RED); }
static void _circle_64(void) { drawCircle(160, 112, 64, COLOR_RED); }
static void _circle_111(void) { drawCircle(160, 112, 111, COLOR_RED); }
static void _text(void) { drawText("0123456789", 10, 10, COLOR_WHITE); }
static void _measure(void) { _result = measureText("0123456789"); }
// #373: the glyphs off the screen, left of it and past its right edge.
static void _text_left(void) { drawText("0123456789", -200, 10, COLOR_WHITE); }
static void _text_right(void) { drawText("0123456789", 400, 10, COLOR_WHITE); }
static void _sprite(void) { drawSprite(_ship, 100, 100); }
static void _sprite_scaled(void) { drawSpriteScaled(_ship, 1, 100, 100, 32, 20, FLIP_HORIZONTAL); }
static void _animation_draw(void) { drawAnimation(_ship, &_walk, 100, 100, FLIP_NONE); }
static void _map_draw(void) { drawTileMap(_map, 0, 0); }
static void _map_draw_moved(void) { drawTileMap(_map, -(int)(getFrameCount() * 8), 0); }
static void _map_front(void) { setTileMapFront(_map, false); }
static void _button(void) { _result = isButtonDown(BUTTON_A); }
static void _button_second(void) { _result = isPlayerButtonDown(2, BUTTON_A); }
static void _connected(void) { _result = isPlayerConnected(1); }
static void _action(void) { _result = isActionDown(0); }
static void _animation_update(void) { updateAnimation(&_walk); }
static void _animation_frame(void) { _result = getAnimationFrame(&_walk); }
static void _tile(void) { _result = getTile(_map, 37, 21); }
static void _sound(void) { playSound(_beep); }
static void _sound_playing(void) { _result = isSoundPlaying(_beep); }

static void
_rectangles(void)
{
	_result = checkCollisionRectangles((Rectangle){ 0, 0, 10, 10 }, (Rectangle){ _result, 5, 10, 10 });
}

static void
_circles(void)
{
	_result = checkCollisionCircles(0, 0, 10, _result, 5, 10);
}

static void
_mixed(void)
{
	_result = checkCollisionCircleRectangle(0, 0, 10, (Rectangle){ _result, 5, 10, 10 });
}

static void
_point(void)
{
	_result = checkCollisionPoint(_result, 3, (Rectangle){ 0, 0, 10, 10 });
}

// cost.py's ROWS has the same order.
static const row_t _rows[] = {
	{ _control, 1 },
	{ _nothing, 64 },
	{ _rectangle, 32 },
	{ _rectangle_off, 32 },
	{ _line, 32 },
	{ _circle_0, 32 },
	{ _circle_4, 8 },
	{ _circle_8, 8 },
	{ _circle_16, 4 },
	{ _circle_30, 4 },
	{ _circle_64, 2 },
	{ _circle_111, 1 },
	{ _text, 8 },
	{ _measure, 16 },
	{ _sprite, 32 },
	{ _sprite_scaled, 32 },
	{ _animation_draw, 32 },
	{ _map_draw, 1 },
	{ _map_draw_moved, 1 },
	{ _map_front, 32 },
	{ _button, 32 },
	{ _button_second, 32 },
	{ _connected, 32 },
	{ _action, 32 },
	{ _animation_update, 32 },
	{ _animation_frame, 32 },
	{ _tile, 32 },
	{ _rectangles, 32 },
	{ _circles, 32 },
	{ _mixed, 32 },
	{ _point, 32 },
	{ _sound, 4 },
	{ _sound_playing, 32 },
	{ _text_left, 8 },
	{ _text_right, 8 },
	{ _triangle, 32 },
	{ _quad, 32 },
};

#define ROWS (sizeof(_rows) / sizeof(_rows[0]))

static uint16_t _least[ROWS];

void
main(void)
{
	initGame();
	_map = loadTileMap(&_map_asset);
	_ship = loadSprite(&_ship_asset);
	_beep = loadSound(&_beep_asset);
	bindAction(0, 1, BUTTON_A);
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);

	for (unsigned int i = 0; i < ROWS; i++) {
		_least[i] = UINT16_MAX;
		for (unsigned int pass = 0; pass < PASSES; pass++) {
			endFrame();

			const uint8_t mask = cpu_intc_mask_get();

			cpu_intc_mask_set(PASS_MASK);
			cpu_frt_count_set(0);
			for (unsigned int call = 0; call < _rows[i].calls; call++) {
				_rows[i].call();
			}

			const uint16_t counts = _counts_get();

			cpu_intc_mask_set(mask);

			if (counts < _least[i]) {
				_least[i] = counts;
			}
		}
	}

	for (unsigned int i = 0; i < ROWS; i++) {
		RESULTS[RESULTS_ROWS + (2 * i)] = _least[i];
		RESULTS[RESULTS_ROWS + (2 * i) + 1] = _rows[i].calls;
	}
	RESULTS[1] = ROWS;
	RESULTS[0] = RESULTS_MAGIC;

	while (true) {
		clearBackground(COLOR_GREEN);
		endFrame();
	}
}
