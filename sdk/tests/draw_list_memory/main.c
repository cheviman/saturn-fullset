/**
 *    Name:         main.c
 *    Description:  The draw_list memory test's program (#1152). Every frame: polygons at mixed depths and a sprite in
 *                  the first window, then in a second one polygons, a sprite and a kept run, and the calls' results in
 *                  VDP1 VRAM. The list comes from the heap, or, by the disc's definition, from the program's memory, in
 *                  one part (MEMORY_OWN), in two (MEMORY_SPLIT) or a table short (MEMORY_SHORT); MEMORY_NOHEAP leaves
 *                  draw_list_init() room for the tables and not for the rest. MEMORY_DEINIT gives the list back time
 *                  after time (#1153) and then draws with none (1) or takes it once more (2); MEMORY_LEAK, its control,
 *                  keeps as much of the heap each time. draw_list_memory.py reads VDP1 VRAM.
 *    Version:      0.2.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026 (0.2.0: draw_list_deinit(), #1153)
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <janus.h>
#include <draw_list.h>

#include "scene.h"

#ifndef MEMORY_OWN
#define MEMORY_OWN	0
#endif
#ifndef MEMORY_SPLIT
#define MEMORY_SPLIT	0
#endif
#ifndef MEMORY_SHORT
#define MEMORY_SHORT	0
#endif
#ifndef MEMORY_NOHEAP
#define MEMORY_NOHEAP	0
#endif
#ifndef MEMORY_DEINIT
#define MEMORY_DEINIT	0
#endif
#ifndef MEMORY_LEAK
#define MEMORY_LEAK	0
#endif

// The sprite screen over the back screen (PRISA, ST-058-R2 p. 209): any priority above 0 shows it.
#define SPRITE_PRIORITY		6
// Blue 16 with the MSB set.
#define BACKGROUND_COLOR	RGB1555(1, 0, 0, 16)

// The results' words at SCENE_RESULT_VRAM, in draw_list_memory.py's order.
enum {
	RESULT_MAGIC,
	RESULT_INIT,
	RESULT_CAPACITY,
	RESULT_ADDED,
	RESULT_WINDOW,
	RESULT_KEPT,
	RESULT_REFUSED,
	RESULT_COUNT,
	RESULT_ROOM,
	RESULT_GUARD
};

// The bytes after each of the program's arrays, which nothing may write.
#define GUARD_SIZE		32
#define GUARD_BYTE		0xA5

// The polygons' corners and colours: step i apart, so that they overlap and the order shows.
#define SHAPE_STEP_X		29
#define SHAPE_STEP_Y		17
#define SHAPE_SPAN_X		270
#define SHAPE_SPAN_Y		180
#define SHAPE_WIDTH		48
#define SHAPE_HEIGHT		40
// Depths that differ in both bytes, so every pass of the sort runs.
#define SHAPE_DEPTH_STEP	2477
#define SHAPE_DEPTH_SPAN	4096

// A character of 8x8 dots in RGB (colour mode 5), end codes and transparent dots off (CMDPMOD, ST-013-R3 §6.3).
#define CHAR_SIZE		8
#define CHAR_COLOR		0x83FF
#define CHAR_PMOD		0x00E8

// Where the noheap program looks for the heap's room from: more than high work RAM, halved down to TLSF's least.
#define HEAP_SEARCH_MAX		0x100000
#define HEAP_SEARCH_MIN		4
// The room left for draw_list_init(): its first block, the tables, and nothing for the sort's arrays.
#define HEAP_ROOM		((SCENE_CMDT_COUNT + 1) * sizeof(vdp1_cmdt_t))

// The times the list is taken from the heap and given back: SCENE_CMDT_COUNT's list, 2,432 bytes, this many times is
// more than high work RAM, so a list that isn't freed leaves no room before the last one.
#define DEINIT_ROUNDS		512

#if MEMORY_OWN || MEMORY_SHORT || MEMORY_DEINIT
static struct {
	uint8_t memory[DRAW_LIST_MEMORY_SIZE(SCENE_LIST_TABLES)];
	uint8_t guard[GUARD_SIZE];
} _own __aligned(DRAW_LIST_MEMORY_ALIGN);
#endif

#if MEMORY_SPLIT
static struct {
	uint8_t memory[DRAW_LIST_TABLES_SIZE(SCENE_LIST_TABLES)];
	uint8_t guard[GUARD_SIZE];
} _own __aligned(DRAW_LIST_MEMORY_ALIGN);

// The sort's arrays at the start of low work RAM, where this program places nothing else.
#define SPLIT_SORT		((uint8_t *)LWRAM(0))
#define SPLIT_SORT_GUARD	(SPLIT_SORT + DRAW_LIST_SORT_SIZE(SCENE_LIST_TABLES))
#endif

static draw_list_kept_t _kept;
static uint16_t _init;
static uint16_t _room = 1;

#if MEMORY_NOHEAP || MEMORY_LEAK
// Kept so that the compiler can't drop a malloc() whose block nothing reads.
static void * volatile _taken;
#endif

static bool
_guard_intact(const uint8_t *guard)
{
	for (uint32_t i = 0; i < GUARD_SIZE; i++) {
		if (guard[i] != GUARD_BYTE) {
			return false;
		}
	}

	return true;
}

static bool
_list_init(void)
{
#if MEMORY_OWN || MEMORY_SHORT
	(void)memset(_own.guard, GUARD_BYTE, GUARD_SIZE);

	// Given back and taken again, in a program that must link no free() for it (#1153).
	(void)draw_list_memory_init(_own.memory, SCENE_LIST_TABLES - MEMORY_SHORT);
	draw_list_deinit();

	return draw_list_memory_init(_own.memory, SCENE_LIST_TABLES - MEMORY_SHORT);
#elif MEMORY_SPLIT
	(void)memset(_own.guard, GUARD_BYTE, GUARD_SIZE);
	(void)memset(SPLIT_SORT_GUARD, GUARD_BYTE, GUARD_SIZE);

	return draw_list_memory_split_init(_own.memory, SPLIT_SORT, SCENE_LIST_TABLES);
#elif MEMORY_NOHEAP
	void * const room = malloc(HEAP_ROOM);

	for (size_t size = HEAP_SEARCH_MAX; size >= HEAP_SEARCH_MIN; size /= 2) {
		while ((_taken = malloc(size)) != NULL) {
		}
	}

	free(room);

	const bool listed = draw_list_init();

	// The block it could take was given back.
	_taken = malloc(HEAP_ROOM);
	_room = ((room != NULL) && (_taken != NULL)) ? 1 : 0;

	return listed;
#elif MEMORY_DEINIT
	bool given = true;

	(void)memset(_own.guard, GUARD_BYTE, GUARD_SIZE);

	for (uint32_t i = 0; i < DEINIT_ROUNDS; i++) {
		given = draw_list_init() && given;
		draw_list_deinit();
		given = (draw_list_capacity_get() == 0) && given;
#if MEMORY_LEAK
		_taken = malloc(DRAW_LIST_MEMORY_SIZE(SCENE_CMDT_COUNT + 1));
#endif
	}

	given = draw_list_memory_init(_own.memory, SCENE_LIST_TABLES) && given;
	draw_list_deinit();
	// With no list, nothing.
	draw_list_deinit();
	given = (draw_list_capacity_get() == 0) && given;
	_room = given ? 1 : 0;

#if MEMORY_DEINIT == 2
	return draw_list_init();
#else
	return draw_list_capacity_get() != 0;
#endif
#else
	return draw_list_init();
#endif
}

static bool
_guards_intact(void)
{
#if MEMORY_OWN || MEMORY_SHORT || MEMORY_DEINIT
	return _guard_intact(_own.guard);
#elif MEMORY_SPLIT
	return _guard_intact(_own.guard) && _guard_intact(SPLIT_SORT_GUARD);
#else
	(void)_guard_intact;

	return true;
#endif
}

static draw_list_shape_t
_shape_make(uint32_t i)
{
	const int16_t x = (int16_t)((i * SHAPE_STEP_X) % SHAPE_SPAN_X);
	const int16_t y = (int16_t)((i * SHAPE_STEP_Y) % SHAPE_SPAN_Y);

	draw_list_shape_t shape = {
		.kind = DRAW_LIST_SHAPE_POLYGON,
		// An RGB word whose channels change from one polygon to the next.
		.color = (uint16_t)(0x8000U | ((i * 1103U) & 0x7FFFU)),
		.draw_mode = { .cc_mode = VDP1_CMDT_CC_REPLACE }
	};

	shape.points[0] = (int16_vec2_t){ .x = x, .y = y };
	shape.points[1] = (int16_vec2_t){ .x = (int16_t)(x + SHAPE_WIDTH), .y = y };
	shape.points[2] = (int16_vec2_t){ .x = (int16_t)(x + SHAPE_WIDTH), .y = (int16_t)(y + SHAPE_HEIGHT) };
	shape.points[3] = (int16_vec2_t){ .x = x, .y = (int16_t)(y + SHAPE_HEIGHT) };

	return shape;
}

// Count polygons from the first one and a sprite; returns how many of them the list took.
static uint16_t
_adds(uint32_t first, uint32_t count)
{
	uint16_t added = 0;

	for (uint32_t i = first; i < (first + count); i++) {
		const draw_list_shape_t shape = _shape_make(i);

		added += draw_list_shape_add(&shape, (uint16_t)((i * SHAPE_DEPTH_STEP) % SHAPE_DEPTH_SPAN)) ? 1 : 0;
	}

	draw_list_sprite_t sprite = {
		.form = DRAW_LIST_FORM_NORMAL,
		.char_base = VDP1_VRAM(SCENE_CHAR_VRAM),
		.width = CHAR_SIZE,
		.height = CHAR_SIZE,
		.draw_mode = { .raw = CHAR_PMOD }
	};

	sprite.points[0] = (int16_vec2_t){ .x = (int16_t)(100 + first), .y = 100 };
	added += draw_list_sprite_add(&sprite, (uint16_t)(SHAPE_DEPTH_SPAN / 2)) ? 1 : 0;

	return added;
}

static void
_frame(void)
{
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);
	static const draw_list_window_t second = {
		.clip_ul = { .x = 20, .y = 20 },
		.clip_lr = { .x = 299, .y = 203 },
		.local = { .x = 8, .y = 8 },
		.far = DRAW_LIST_FAR_NONE
	};

	draw_list_begin(NULL);

	uint16_t added = _adds(0, SCENE_SHAPES_FIRST);
	const bool window = draw_list_window_open(&second);

	added += _adds(SCENE_SHAPES_FIRST, SCENE_SHAPES_SECOND);

	// The last table of the frame, the one a list a table short refuses.
	const bool kept = draw_list_kept_add(&_kept, 1);

	results[RESULT_MAGIC] = SCENE_RESULT_MAGIC;
	results[RESULT_INIT] = _init;
	results[RESULT_CAPACITY] = draw_list_capacity_get();
	results[RESULT_ADDED] = added;
	results[RESULT_WINDOW] = window ? 1 : 0;
	results[RESULT_KEPT] = kept ? 1 : 0;
	results[RESULT_REFUSED] = draw_list_refused_get();
	results[RESULT_COUNT] = draw_list_count_get();
	results[RESULT_ROOM] = _room;

	draw_list_submit();

	// After the submit, which sorts: the sort's arrays are the ones it writes.
	results[RESULT_GUARD] = _guards_intact() ? 1 : 0;
}

// Table 0 an end, so that a list of no tables draws nothing, every word of the others SCENE_TABLE_FILL, and the
// character's dots, written by the CPU before the first list is drawn.
static void
_vram_write(void)
{
	volatile uint16_t * const tables = (volatile uint16_t *)VDP1_VRAM(0);
	volatile uint16_t * const dots = (volatile uint16_t *)VDP1_VRAM(SCENE_CHAR_VRAM);
	const uint32_t words = sizeof(vdp1_cmdt_t) / sizeof(uint16_t);

	tables[0] = 0x8000;

	for (uint32_t i = words; i < ((SCENE_CMDT_COUNT + 1) * words); i++) {
		tables[i] = SCENE_TABLE_FILL;
	}

	for (uint32_t i = 0; i < (CHAR_SIZE * CHAR_SIZE); i++) {
		dots[i] = CHAR_COLOR;
	}
}

void
main(void)
{
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	vdp1_vram_partitions_set(SCENE_CMDT_COUNT, VDP1_VRAM_DEFAULT_TEXTURE_SIZE,
	    VDP1_VRAM_DEFAULT_GOURAUD_COUNT, VDP1_VRAM_DEFAULT_CLUT_COUNT);
	_vram_write();

	_init = _list_init() ? 1 : 0;

	// The other discs keep the default mode, which stops at a full list: the program's memory holds the frame exactly,
	// and a list of no tables refuses without stopping.
#if MEMORY_SHORT
	draw_list_mode_set(DRAW_LIST_MODE_REFUSE);
#endif

	draw_list_shape_t edge = _shape_make(3);

	edge.color = 0xFFFF;
	draw_list_kept_init(&_kept, VDP1_VRAM(SCENE_KEPT_VRAM), 1, 1);
	draw_list_kept_begin(&_kept);
	(void)draw_list_kept_shape_add(&_kept, &edge);
	draw_list_kept_end(&_kept);

	while (true) {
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
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), BACKGROUND_COLOR);
	vdp2_tvmd_display_set();
}
