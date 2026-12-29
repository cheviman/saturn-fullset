/**
 *    Name:         main.c
 *    Description:  The kept run test's program (#1144). Every frame: two windows; in each, the run of
 *                  scene.h's plane among sprites farther and nearer than it. With KEPT_ONE_BY_ONE (the other disc)
 *                  the run's tables are added one by one with draw_list_sprite_add and draw_list_shape_add at the
 *                  run's depth, so both discs must show the same picture. draw_list_kept.py compares them.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     29-12-2026 (sprite_vram_init before its first alloc)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdint.h>

#include <janus.h>
#include <draw_list.h>
#include <sprite_vram.h>

#include "scene.h"

// The sprite screen over the back screen (PRISA, ST-058-R2 p. 209): any priority above 0 shows it.
#define SPRITE_PRIORITY		6

#define PLANE_BYTES		(SCENE_PLANE_WIDTH * SCENE_LINES * 2)
// The other characters: a block of one colour each, for the frame's sprites.
#define BLOCK_SIZE		64
#define BLOCK_BYTES		(BLOCK_SIZE * BLOCK_SIZE * 2)
#define BLOCK_COUNT		4

// The results' words, in scene.h's order.
#define RESULT_MAGIC		0
#define RESULT_PLACE0		1
#define RESULT_PLACE1		2
#define RESULT_COUNT		3
#define RESULT_REFUSED		4
#define RESULT_TICKS_FRAME	5
#define RESULT_TICKS_WRITE	6

static_assert(SCENE_KEPT_TABLES == ((SCENE_LINES * SCENE_PIECES) + 1));

static const uint16_t _block_colors[BLOCK_COUNT] = { 0x801F, 0x83E0, 0xFC00, 0x83FF };

static vdp1_vram_t _plane;
static vdp1_vram_t _blocks;
static draw_list_kept_t _kept;
// Where the run lies now, and the refused calls of its last writing.
static int16_vec2_t _origin;
static uint16_t _refused;
static uint16_t _ticks_write;

// The plane's dots: a colour that changes along and down, and a column of 0000H every SCENE_HOLE.
static void
_plane_write(void)
{
	volatile uint16_t * const dots = (volatile uint16_t *)_plane;

	for (uint32_t y = 0; y < SCENE_LINES; y++) {
		for (uint32_t x = 0; x < SCENE_PLANE_WIDTH; x++) {
			dots[(y * SCENE_PLANE_WIDTH) + x] = ((x % SCENE_HOLE) == 0) ? 0 :
			    (uint16_t)(0x8000U | ((y & 31U) << 10) | (((x >> 2) & 31U) << 5) | ((x + y) & 31U));
		}
	}

	for (uint32_t i = 0; i < BLOCK_COUNT; i++) {
		volatile uint16_t * const block = (volatile uint16_t *)(_blocks + (i * BLOCK_BYTES));

		for (uint32_t d = 0; d < (BLOCK_BYTES / 2); d++) {
			block[d] = _block_colors[i];
		}
	}
}

// Piece p of line y of the plane, at the run's origin.
static draw_list_sprite_t
_piece_make(uint32_t y, uint32_t p)
{
	draw_list_sprite_t sprite = {
		.form = DRAW_LIST_FORM_NORMAL,
		.char_base = _plane + (((y * SCENE_PLANE_WIDTH) + (p * SCENE_PIECE_WIDTH)) * 2),
		.width = SCENE_PIECE_WIDTH,
		.height = 1,
		.draw_mode = { .raw = SCENE_PMOD }
	};

	sprite.points[0] = (int16_vec2_t){
		.x = (int16_t)(_origin.x + (int16_t)(p * SCENE_PIECE_WIDTH)),
		.y = (int16_t)(_origin.y + (int16_t)y)
	};

	return sprite;
}

// The polyline around the pieces.
static draw_list_shape_t
_edge_make(void)
{
	const int16_t right = (int16_t)(_origin.x + SCENE_PLANE_WIDTH - 1);
	const int16_t bottom = (int16_t)(_origin.y + SCENE_LINES - 1);
	draw_list_shape_t shape = {
		.kind = DRAW_LIST_SHAPE_POLYLINE,
		.color = SCENE_EDGE_COLOR
	};

	shape.points[0] = _origin;
	shape.points[1] = (int16_vec2_t){ .x = right, .y = _origin.y };
	shape.points[2] = (int16_vec2_t){ .x = right, .y = bottom };
	shape.points[3] = (int16_vec2_t){ .x = _origin.x, .y = bottom };

	return shape;
}

static void
_run_write(int16_t x, int16_t y)
{
	_origin = (int16_vec2_t){ .x = x, .y = y };

#ifndef KEPT_ONE_BY_ONE
	cpu_frt_count_set(0);
	draw_list_kept_begin(&_kept);

	for (uint32_t line = 0; line < SCENE_LINES; line++) {
		for (uint32_t p = 0; p < SCENE_PIECES; p++) {
			const draw_list_sprite_t sprite = _piece_make(line, p);

			(void)draw_list_kept_sprite_add(&_kept, &sprite);
		}
	}

	const draw_list_shape_t edge = _edge_make();

	(void)draw_list_kept_shape_add(&_kept, &edge);
	draw_list_kept_end(&_kept);
	_ticks_write = cpu_frt_count_get();
#endif /* !KEPT_ONE_BY_ONE */
}

// The run, at its depth in the window open now.
static void
_run_add(void)
{
#ifdef KEPT_ONE_BY_ONE
	for (uint32_t line = 0; line < SCENE_LINES; line++) {
		for (uint32_t p = 0; p < SCENE_PIECES; p++) {
			const draw_list_sprite_t sprite = _piece_make(line, p);

			(void)draw_list_sprite_add(&sprite, SCENE_DEPTH_RUN);
		}
	}

	const draw_list_shape_t edge = _edge_make();

	(void)draw_list_shape_add(&edge, SCENE_DEPTH_RUN);
#else
	(void)draw_list_kept_add(&_kept, SCENE_DEPTH_RUN);
#endif /* KEPT_ONE_BY_ONE */
}

static void
_block_add(uint32_t color, int16_t x, int16_t y, uint16_t depth)
{
	draw_list_sprite_t sprite = {
		.form = DRAW_LIST_FORM_NORMAL,
		.char_base = _blocks + (color * BLOCK_BYTES),
		.width = BLOCK_SIZE,
		.height = BLOCK_SIZE,
		.draw_mode = { .raw = 0x04E8 }
	};

	sprite.points[0] = (int16_vec2_t){ .x = x, .y = y };

	(void)draw_list_sprite_add(&sprite, depth);
}

// A window's sprites around the run: depths in no order, so the sort moves the run's table among them.
static void
_window_fill(void)
{
	_block_add(3, 96, 80, 2);                       // over the run
	_block_add(0, 16, 16, 30);                      // under it
	_block_add(1, 60, 130, SCENE_DEPTH_RUN);        // as deep, added before: under it
	_run_add();
	_block_add(2, 150, 100, SCENE_DEPTH_RUN);       // as deep, added after: over it
	_block_add(1, 120, 20, 20);                     // under
	_block_add(2, 20, 90, 1);                       // over

	// More tables than the sort by insertion takes, so the sort by digits moves the call too.
	for (uint32_t i = 0; i < 30; i++) {
		const uint16_t depth = (uint16_t)((i * 37U) % 41U);

		_block_add(i % BLOCK_COUNT, (int16_t)((i * 53U) % 260U) - 20, (int16_t)((i * 29U) % 200U) - 20,
		    (depth == SCENE_DEPTH_RUN) ? (uint16_t)(depth + 1) : (uint16_t)(depth + 200));
	}
}

static void
_frame(void)
{
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);
	const draw_list_window_t whole = {
		.clip_ul = { .x = 0, .y = 0 },
		.clip_lr = { .x = SCENE_WIDTH - 1, .y = SCENE_HEIGHT - 1 },
		.local = { .x = 0, .y = 0 },
		.far = DRAW_LIST_FAR_NONE
	};
	const draw_list_window_t part = {
		.clip_ul = { .x = SCENE_CLIP_ULX, .y = SCENE_CLIP_ULY },
		.clip_lr = { .x = SCENE_CLIP_LRX, .y = SCENE_CLIP_LRY },
		.local = { .x = SCENE_LOCAL_X, .y = SCENE_LOCAL_Y },
		.far = DRAW_LIST_FAR_NONE
	};

	cpu_frt_count_set(0);
	draw_list_begin(NULL);
	draw_list_window_open(&whole);
	_window_fill();
	draw_list_window_open(&part);
	_run_add();
	_block_add(0, 10, 10, 2);
	draw_list_submit();

	const uint16_t ticks = cpu_frt_count_get();

	results[RESULT_MAGIC] = SCENE_RESULT_MAGIC;
	results[RESULT_PLACE0] = (uint16_t)((_kept.vram - VDP1_VRAM(0)) >> 3);
	results[RESULT_PLACE1] = (uint16_t)((_kept.vram - VDP1_VRAM(0) +
	    DRAW_LIST_KEPT_SIZE(SCENE_KEPT_TABLES, 1)) >> 3);
	results[RESULT_COUNT] = _kept.count;
	results[RESULT_REFUSED] = _refused;
	results[RESULT_TICKS_FRAME] = ticks;
	results[RESULT_TICKS_WRITE] = _ticks_write;
}

void
main(void)
{
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);
	draw_list_init();
	draw_list_mode_set(DRAW_LIST_MODE_REFUSE);
	(void)sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);

	// The same allocations on both discs, so the characters are at the same addresses.
	void * const plane = sprite_vram_alloc(SPRITE_VRAM_CHAR, PLANE_BYTES, NULL);
	void * const blocks = sprite_vram_alloc(SPRITE_VRAM_CHAR, BLOCK_COUNT * BLOCK_BYTES, NULL);
	void * const kept = sprite_vram_alloc(SPRITE_VRAM_CHAR, DRAW_LIST_KEPT_SIZE(SCENE_KEPT_TABLES, 2), NULL);

	assert((plane != NULL) && (blocks != NULL) && (kept != NULL));
	_plane = (vdp1_vram_t)plane;
	_blocks = (vdp1_vram_t)blocks;
	draw_list_kept_init(&_kept, (vdp1_vram_t)kept, SCENE_KEPT_TABLES, 2);
	_plane_write();

	_run_write(SCENE_X0, SCENE_Y0);

	for (uint32_t frame = 0; ; frame++) {
		if (frame == SCENE_MOVE_1) {
			_run_write(SCENE_X1, SCENE_Y1);
		} else if (frame == SCENE_MOVE_2) {
			_run_write(SCENE_X2, SCENE_Y2);

#ifndef KEPT_ONE_BY_ONE
			// A full run takes no more: refused and counted.
			draw_list_kept_t full = _kept;

			full.writing = true;

			const draw_list_shape_t edge = _edge_make();

			_refused = draw_list_kept_shape_add(&full, &edge) ? 0 : 1;
#endif /* !KEPT_ONE_BY_ONE */
		}

		_frame();
		vdp1_sync();
		vdp1_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), (rgb1555_t){ .raw = SCENE_BACK_COLOR });
	vdp2_tvmd_display_set();
}
