/**
 *    Name:         cost.c
 *    Description:  What libsgl's list costs the master SH-2 (#579): the calls that put a command in the list, and
 *                  slSynch's two parts of it, its close (the models drawn, each window sorted, the SCU's table
 *                  built) and its send (the tables the frame writes, the SCU's transfer started), each timed with
 *                  the free-running timer. sgl_list_cost.py reads what it prints. The first row is a loop whose
 *                  cycles are known, the control.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The method is game2d's cost.c (#46): each row the least of PASSES passes, with the interrupts masked and the
 *    code in the cache after the first pass. Every pass starts after a slSynch, in a frame of its own.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <sgl.h>

#include "list_internal.h"

#define PASSES 8

/* SR's highest level (SH7604 Hardware Manual, SR's I3-I0): nothing but NMI interrupts a pass. */
#define PASS_MASK 15

/* The control: a loop of DT and a taken BF, 1 and 3 cycles (SH7604 Hardware Manual, the instructions' execution
 * states), as game2d's cost.c. */
#define CONTROL_TURNS 4000

/* //? The native reads the timer 256 low when its low byte carries between the two bytes of a read (#313): a read is
 * taken when the next one is at most this many counts after it, as game2d's cost.c. */
#define READ_COUNTS 32

/* The records' program (event.md: slInitSystem(TV_320x224, NULL, 1)), with a texture table of one entry. */
#define TEST_TV_320X224	0x0000
#define TEST_FRAMES	1
#define TEST_WARM_UP	4

#define TEST_FIXED_SHIFT	16
#define TEST_FIXED(units)	((FIXED)((int32_t)(units) * ((int32_t)1 << TEST_FIXED_SHIFT)))

/* The commands' z: from 100.0 on, 64 different ones in turn, so the sort has work. */
#define TEST_Z_FIRST	100
#define TEST_Z_STEP	37
#define TEST_Z_KINDS	64

/* A frame's calls in the close and send rows: the sprites and one cube of six faces. */
#define TEST_SPRITES		32
#define TEST_SPRITES_MANY	256
#define TEST_CUBE_POINTS	8
#define TEST_CUBE_FACES		6
#define TEST_CUBE_HALF		20
#define TEST_CUBE_Z		300

/* slSetSprite's words: a normal sprite (CMDCTRL 0), the texture's address and size (sgl_cubes' first one). */
#define TEST_SRCA	0x4000
#define TEST_SIZE	0x0210
#define TEST_PMOD	0x0088

static TEXTURE _textures[1] __attribute__((aligned(4))) = { { 16, 16, TEST_SRCA, TEST_SIZE } };

static POINT _cube_points[TEST_CUBE_POINTS] = {
	{ TEST_FIXED(-TEST_CUBE_HALF), TEST_FIXED(-TEST_CUBE_HALF), TEST_FIXED(-TEST_CUBE_HALF) },
	{ TEST_FIXED(TEST_CUBE_HALF), TEST_FIXED(-TEST_CUBE_HALF), TEST_FIXED(-TEST_CUBE_HALF) },
	{ TEST_FIXED(TEST_CUBE_HALF), TEST_FIXED(TEST_CUBE_HALF), TEST_FIXED(-TEST_CUBE_HALF) },
	{ TEST_FIXED(-TEST_CUBE_HALF), TEST_FIXED(TEST_CUBE_HALF), TEST_FIXED(-TEST_CUBE_HALF) },
	{ TEST_FIXED(-TEST_CUBE_HALF), TEST_FIXED(-TEST_CUBE_HALF), TEST_FIXED(TEST_CUBE_HALF) },
	{ TEST_FIXED(TEST_CUBE_HALF), TEST_FIXED(-TEST_CUBE_HALF), TEST_FIXED(TEST_CUBE_HALF) },
	{ TEST_FIXED(TEST_CUBE_HALF), TEST_FIXED(TEST_CUBE_HALF), TEST_FIXED(TEST_CUBE_HALF) },
	{ TEST_FIXED(-TEST_CUBE_HALF), TEST_FIXED(TEST_CUBE_HALF), TEST_FIXED(TEST_CUBE_HALF) }
};

/* Dual_Plane faces: all six drawn, whichever way they turn. */
static POLYGON _cube_faces[TEST_CUBE_FACES] = {
	{ { 0, 0, TEST_FIXED(-1) }, { 0, 1, 2, 3 } },
	{ { 0, 0, TEST_FIXED(1) }, { 5, 4, 7, 6 } },
	{ { TEST_FIXED(-1), 0, 0 }, { 4, 0, 3, 7 } },
	{ { TEST_FIXED(1), 0, 0 }, { 1, 5, 6, 2 } },
	{ { 0, TEST_FIXED(-1), 0 }, { 4, 5, 1, 0 } },
	{ { 0, TEST_FIXED(1), 0 }, { 3, 2, 6, 7 } }
};

/* One attribute for all: Dual_Plane, SORT_CEN, no texture, RGB 32K, a polygon (sl_def.h's values). */
static ATTR _cube_attr[1] = { { Dual_Plane, SORT_CEN, No_Texture, CL32KRGB, 0x7C00, No_Gouraud, sprPolygon } };

static PDATA _cube = { _cube_points, TEST_CUBE_POINTS, _cube_faces, TEST_CUBE_FACES, _cube_attr };

static SPRITE _sprite = { 0, 0, TEST_PMOD, 0, TEST_SRCA, TEST_SIZE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
static SPR_ATTR _sprite_attr = { 0, TEST_PMOD, 0, 0, 0 };

static uint32_t _z_turn;

typedef struct row {
	const char *name;
	/* Untimed: the frame's calls before the timed part. */
	void (*before)(void);
	void (*call)(void);
	unsigned int calls;
} row_t;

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

static FIXED
_z_next(void)
{
	_z_turn = (_z_turn + TEST_Z_STEP) % TEST_Z_KINDS;

	return TEST_FIXED(TEST_Z_FIRST + _z_turn);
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

static void
_set_sprite(void)
{
	_sprite.XA = (int16_t)(_z_turn - 32);
	(void)slSetSprite(&_sprite, _z_next());
}

static void
_sprite_4p(void)
{
	FIXED p[8] = { TEST_FIXED(-20), TEST_FIXED(-10), TEST_FIXED(20), TEST_FIXED(-10), TEST_FIXED(20), TEST_FIXED(10),
	    TEST_FIXED(-20), TEST_FIXED(10) };

	(void)slDispSprite4P(p, _z_next(), &_sprite_attr);
}

static void
_sprite_hv(void)
{
	FIXED pos[5] = { TEST_FIXED(10), TEST_FIXED(-10), _z_next(), TEST_FIXED(1), TEST_FIXED(1) };

	(void)slDispSpriteHV(pos, &_sprite_attr, 0);
}

static void
_put_polygon(void)
{
	slPushMatrix();
	slTranslate(0, 0, TEST_FIXED(TEST_CUBE_Z));
	(void)slPutPolygon(&_cube);
	slPopMatrix();
}

static void
_frame_calls(unsigned int sprites)
{
	for (unsigned int k = 0; k < sprites; k++) {
		_set_sprite();
		if (k == (sprites / 2)) {
			_put_polygon();
		}
	}
}

static void _frame_small(void) { _frame_calls(TEST_SPRITES); }
static void _frame_many(void) { _frame_calls(TEST_SPRITES_MANY); }

static void
_frame_small_closed(void)
{
	_frame_calls(TEST_SPRITES);
	_sgl_list_close();
}

static void _close(void) { _sgl_list_close(); }

static void
_send(void)
{
	_sgl_list_send();
	_sgl_list_upload();
}

/* sgl_list_cost.py's ROWS has the same names, in this order. */
static const row_t _rows[] = {
	{ "control", NULL, _control, 1 },
	{ "nothing", NULL, _nothing, 64 },
	{ "slSetSprite", NULL, _set_sprite, 32 },
	{ "slDispSprite4P", NULL, _sprite_4p, 32 },
	{ "slDispSpriteHV angle 0", NULL, _sprite_hv, 32 },
	{ "slPutPolygon a cube", NULL, _put_polygon, 8 },
	{ "close 32 sprites and a cube", _frame_small, _close, 1 },
	{ "close 256 sprites and a cube", _frame_many, _close, 1 },
	{ "send 32 sprites and a cube", _frame_small_closed, _send, 1 }
};

#define ROWS (sizeof(_rows) / sizeof(_rows[0]))

int
main(void)
{
	static uint16_t least[ROWS];

	slInitSystem(TEST_TV_320X224, _textures, TEST_FRAMES);
	for (uint32_t k = 0; k < TEST_WARM_UP; k++) {
		slSynch();
	}
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);

	for (unsigned int i = 0; i < ROWS; i++) {
		least[i] = UINT16_MAX;
		for (unsigned int pass = 0; pass < PASSES; pass++) {
			slSynch();
			if (_rows[i].before != NULL) {
				_rows[i].before();
			}

			const uint8_t mask = cpu_intc_mask_get();

			cpu_intc_mask_set(PASS_MASK);
			cpu_frt_count_set(0);
			for (unsigned int call = 0; call < _rows[i].calls; call++) {
				_rows[i].call();
			}

			const uint16_t counts = _counts_get();

			cpu_intc_mask_set(mask);
			if (counts < least[i]) {
				least[i] = counts;
			}
		}
	}

	for (unsigned int i = 0; i < ROWS; i++) {
		printf("COST %u %u %u %s\n", i, (unsigned)least[i], _rows[i].calls, _rows[i].name);
	}
	printf("done\n");

	while (true) {
		slSynch();
	}
}
