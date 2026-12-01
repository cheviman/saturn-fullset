/**
 *    Name:         main.c
 *    Description:  The draw_list heap test's program (#356). The layer discs open a draw_list frame, add one
 *                  polygon and submit it; DRAW_LIST_HEAP_FILLED first fills the memory draw_list_init will take
 *                  from malloc. The own discs fill an array of their own and write the preamble into it with
 *                  vdp1_env_preamble_populate. draw_list_heap.py reads the tables from VDP1 VRAM.
 *    Version:      0.1.0
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <janus.h>
#include <draw_list.h>

#include "scene.h"

// hello's back screen, for a person looking at the frame: draw_list_heap.py compares the frames of the two layer
// discs with each other.
#define BACKGROUND_COLOR	RGB1555(1, 0, 0, 16)
// The sprite screen over the back screen (PRISA, ST-058-R2 p. 209): any priority above 0 shows it.
#define SPRITE_PRIORITY		6

#ifndef DRAW_LIST_HEAP_FILLED
#define DRAW_LIST_HEAP_FILLED	0
#endif

#ifndef DRAW_LIST_HEAP_OWN
#define DRAW_LIST_HEAP_OWN	0
#endif

#ifndef DRAW_LIST_HEAP_CONTROL
#define DRAW_LIST_HEAP_CONTROL	0
#endif

// The own discs' array: the preamble and its end (vdp1/env.h).
static vdp1_cmdt_t _own_tables[VDP1_ENV_CMDT_PREAMBLE_COUNT];

// The tables draw_list_init asks malloc for, worked out as it does (draw_list.c): table 0 and the command table
// region after it.
static size_t
_layer_tables_bytes(void)
{
	vdp1_vram_partitions_t partitions;

	vdp1_vram_partitions_get(&partitions);

	return (1 + (partitions.cmdt_size / sizeof(vdp1_cmdt_t))) * sizeof(vdp1_cmdt_t);
}

// A block of the same size as draw_list_init's first, filled and given back before it asks.
//? The fill doesn't reach draw_list's tables. Measured on 63de62c5 (01-12-2026, the native): the filled disc's
//? tables are the plain one's, table 0 holding the heap's own words in both (CTRL 0609H, CMDLINK 77CCH, PMOD 0601H,
//? COLR 77CCH, #356's symptom) and the rest 0. Both layer discs fail on that without the fix; the own discs are
//? where a fill reaches the tables.
static void
_heap_fill(void)
{
	const size_t bytes = _layer_tables_bytes();
	void * const block = malloc(bytes);

	assert(block != NULL);

	(void)memset(block, SCENE_FILL, bytes);
	free(block);
}

static const vdp1_env_coords_t _coords = {
	.system_clip = INT16_VEC2_INITIALIZER(SCENE_WIDTH - 1, SCENE_HEIGHT - 1),
	.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
	.user_clip_lr = INT16_VEC2_INITIALIZER(SCENE_WIDTH - 1, SCENE_HEIGHT - 1),
	.local = INT16_VEC2_INITIALIZER(0, 0)
};

static void
_layer_frame(void)
{
	draw_list_begin(NULL);

	draw_list_shape_t shape = {
		.kind = DRAW_LIST_SHAPE_POLYGON,
		.color = SCENE_POLY_COLOR,
		.draw_mode = { .cc_mode = VDP1_CMDT_CC_REPLACE }
	};

	shape.points[0] = (int16_vec2_t){ .x = SCENE_POLY_LEFT, .y = SCENE_POLY_TOP };
	shape.points[1] = (int16_vec2_t){ .x = SCENE_POLY_RIGHT, .y = SCENE_POLY_TOP };
	shape.points[2] = (int16_vec2_t){ .x = SCENE_POLY_RIGHT, .y = SCENE_POLY_BOTTOM };
	shape.points[3] = (int16_vec2_t){ .x = SCENE_POLY_LEFT, .y = SCENE_POLY_BOTTOM };
	draw_list_shape_add(&shape, 1);

	draw_list_submit();
}

static void
_own_frame(void)
{
	(void)memset(_own_tables, SCENE_FILL, sizeof(_own_tables));

	vdp1_env_preamble_populate(_own_tables, &_coords);

#if DRAW_LIST_HEAP_CONTROL
	vdp1_cmdt_jump_skip_next(&_own_tables[SCENE_CONTROL_TABLE]);
#endif

	vdp1_sync_cmdt_put(_own_tables, VDP1_ENV_CMDT_PREAMBLE_COUNT, 0);
	vdp1_sync_render();
}

void
main(void)
{
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

#if !DRAW_LIST_HEAP_OWN
#if DRAW_LIST_HEAP_FILLED
	_heap_fill();
#endif
	draw_list_init();
#endif

	while (true) {
#if DRAW_LIST_HEAP_OWN
		_own_frame();
#else
		_layer_frame();
#endif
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
