/**
 *    Name:         main.c
 *    Description:  The program's tables test's program (#1180). Two windows, each with a model of
 *                  SCENE_MODEL_TABLES polygons between a farther polygon and a nearer one, and a few tables over the
 *                  first: the second SH-2 makes the second model, linked by CMDLINK. Three discs draw the same: with
 *                  CMDTS_HAND the program writes its whole list itself; with CMDTS_COPY the models go through
 *                  draw_list_cmdts_add and draw_list_cmdts_linked_add; with CMDTS_RUN through two called runs, the
 *                  first sent before its add and the second after it. CMDTS_CONTROL puts CMDTS_RUN's first model at
 *                  another depth.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdint.h>

#include <janus.h>
#include <draw_list.h>
#include <sprite_vram.h>

#include "scene.h"

#define SPRITE_PRIORITY		6

#define RESULT_MAGIC		0
#define RESULT_REFUSED		1
#define RESULT_TICKS_MODEL1	2
#define RESULT_TICKS_MODEL2	3
#define RESULT_TICKS_LIST	4

// The polygons' draw mode: ECD and SPD 1 (ST-013-R3 §7.7, p. 126), and Clip for every seventh of the second model
// (§6.3, p. 84).
#define PMOD_POLYGON		0x00C0
#define PMOD_CLIP		0x0400

#define MODEL_ELEMENT(k)	(((k) * SCENE_LINK_STRIDE) % SCENE_MODEL_TABLES)

#if defined(CMDTS_CONTROL)
#define DEPTH_MODEL_1		SCENE_DEPTH_CONTROL
#else
#define DEPTH_MODEL_1		SCENE_DEPTH_MODEL
#endif

static vdp1_cmdt_t _models[2][SCENE_MODEL_TABLES] __aligned(32);
static vdp1_cmdt_t _counter[SCENE_COUNTER_TABLES];

// What the second SH-2 is asked: read and written past the cache.
static volatile uint32_t _slave_frame __section(".uncached");
static volatile uint32_t _slave_place __section(".uncached");
static volatile uint32_t _slave_done __section(".uncached");

#if defined(CMDTS_RUN)
static draw_list_run_t _runs[2];
static draw_list_run_t _short_run;
static draw_list_run_t _empty_run;
#endif

static void
_offset(uint32_t frame, int16_t *x, int16_t *y)
{
	*x = 0;
	*y = 0;

	if (frame >= SCENE_MOVE_2) {
		*x = 6;
		*y = -2;
	} else if (frame >= SCENE_MOVE_1) {
		*x = 12;
		*y = 4;
	}
}

static void
_square(vdp1_cmdt_t *cmdt, int16_t x, int16_t y, int16_t size, uint16_t color, uint16_t pmod)
{
	const int16_t right = (int16_t)(x + size - 1);
	const int16_t bottom = (int16_t)(y + size - 1);

	*cmdt = (vdp1_cmdt_t){
		.cmd_ctrl = VDP1_CMDT_POLYGON,
		.cmd_pmod = pmod,
		.cmd_colr = color
	};
	cmdt->cmd_vertices[0] = (int16_vec2_t){ .x = x, .y = y };
	cmdt->cmd_vertices[1] = (int16_vec2_t){ .x = right, .y = y };
	cmdt->cmd_vertices[2] = (int16_vec2_t){ .x = right, .y = bottom };
	cmdt->cmd_vertices[3] = (int16_vec2_t){ .x = x, .y = bottom };
}

// The table drawn k-th of a model, whose window's local coordinates are local_x and local_y.
static void
_model_table(vdp1_cmdt_t *cmdt, uint32_t model, uint32_t k, uint32_t frame, int16_t local_x, int16_t local_y)
{
	int16_t dx;
	int16_t dy;

	_offset(frame, &dx, &dy);

	if (k == SCENE_MODEL_LOCAL) {
		*cmdt = (vdp1_cmdt_t){ .cmd_ctrl = VDP1_CMDT_LOCAL_COORD };
		cmdt->cmd_xa = (int16_t)(local_x + SCENE_LOCAL_SHIFT);
		cmdt->cmd_ya = local_y;

		return;
	}

	const int16_t x = (int16_t)(20 + (model * 100) + ((k % SCENE_MODEL_COLUMNS) * SCENE_MODEL_STEP) + dx);
	const int16_t y = (int16_t)(20 + ((k / SCENE_MODEL_COLUMNS) * SCENE_MODEL_STEP) + dy);
	const uint16_t color = (uint16_t)(0x8000U | ((k * 3) & 31U) | (((k / 7) & 31U) << 5) | ((31U - (k & 31U)) << 10));
	const uint16_t pmod = (uint16_t)(PMOD_POLYGON | (((model == 1) && ((k % 7) == 0)) ? PMOD_CLIP : 0));

	_square(cmdt, x, y, SCENE_MODEL_SIZE, color, pmod);
}

// The first model, in order.
static void
_model_make(uint32_t frame)
{
	for (uint32_t k = 0; k < SCENE_MODEL_TABLES; k++) {
		_model_table(&_models[0][k], 0, k, frame, 0, 0);
	}
}

// The second model, linked as for table place of VDP1 VRAM, as bones_model_linked_build leaves one: every table
// assigns the next one's place, the last one's link unset.
static void
_model_linked_make(uint32_t frame, uint32_t place)
{
	for (uint32_t k = 0; k < SCENE_MODEL_TABLES; k++) {
		vdp1_cmdt_t * const cmdt = &_models[1][MODEL_ELEMENT(k)];

		_model_table(cmdt, 1, k, frame, SCENE_LOCAL_X, SCENE_LOCAL_Y);
		cmdt->cmd_ctrl |= VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN;
		cmdt->cmd_link = (uint16_t)((place + MODEL_ELEMENT((k + 1) % SCENE_MODEL_TABLES)) << 2);
	}
}

static void
_slave_entry(void)
{
	cpu_cache_purge();
	_model_linked_make(_slave_frame, _slave_place);
	_slave_done = 1;
}

static void
_slave_start(uint32_t frame, uint32_t place)
{
	_slave_frame = frame;
	_slave_place = place;
	_slave_done = 0;
	cpu_dual_slave_notify();
}

static void
_slave_wait(void)
{
	while (_slave_done == 0) {
	}
}

static void
_counter_make(void)
{
	for (uint32_t i = 0; i < SCENE_COUNTER_TABLES; i++) {
		_square(&_counter[i], (int16_t)(40 + (i * 7)), 40, 11, (uint16_t)(0x801FU + (i * 0x0420U)), PMOD_POLYGON);
	}
}

#if defined(CMDTS_HAND)
#define HAND_TABLES		((SCENE_MODEL_TABLES * 2) + SCENE_COUNTER_TABLES + 16)

static vdp1_cmdt_t _list[HAND_TABLES] __aligned(32);

static void
_frame(uint32_t frame)
{
	const vdp1_env_coords_t coords = {
		.system_clip = { .x = SCENE_WIDTH - 1, .y = SCENE_HEIGHT - 1 },
		.user_clip_ul = { .x = 0, .y = 0 },
		.user_clip_lr = { .x = SCENE_WIDTH - 1, .y = SCENE_HEIGHT - 1 },
		.local = { .x = 0, .y = 0 }
	};
	uint32_t n = 3;

	_model_make(frame);
	_slave_start(frame, SCENE_LINK_PLACE);
	_slave_wait();
	// The second model is the other CPU's.
	cpu_cache_purge();

	vdp1_env_preamble_populate(_list, &coords);

	_square(&_list[n++], 50, 30, 90, 0x83E0, PMOD_POLYGON);

	for (uint32_t k = 0; k < SCENE_MODEL_TABLES; k++) {
		_list[n++] = _models[0][k];
	}

	// The window's local coordinates again, after the model's.
	_list[n] = (vdp1_cmdt_t){ .cmd_ctrl = VDP1_CMDT_LOCAL_COORD };
	n++;
	_square(&_list[n++], 60, 70, 50, 0xFC1F, PMOD_POLYGON);

	for (uint32_t i = 0; i < SCENE_COUNTER_TABLES; i++) {
		_list[n++] = _counter[i];
	}

	const int16_vec2_t clip_ul = { .x = SCENE_CLIP_ULX, .y = SCENE_CLIP_ULY };
	const int16_vec2_t clip_lr = { .x = SCENE_CLIP_LRX, .y = SCENE_CLIP_LRY };
	const int16_vec2_t local = { .x = SCENE_LOCAL_X, .y = SCENE_LOCAL_Y };

	_list[n] = (vdp1_cmdt_t){ 0 };
	vdp1_cmdt_user_clip_coord_set(&_list[n]);
	vdp1_cmdt_vtx_user_clip_coord_set(&_list[n], clip_ul, clip_lr);
	n++;
	_list[n] = (vdp1_cmdt_t){ 0 };
	vdp1_cmdt_local_coord_set(&_list[n]);
	vdp1_cmdt_vtx_local_coord_set(&_list[n], local);
	n++;

	_square(&_list[n++], 150, 30, 90, 0xFFE0, PMOD_POLYGON);

	for (uint32_t k = 0; k < SCENE_MODEL_TABLES; k++) {
		_list[n] = _models[1][MODEL_ELEMENT(k)];
		_list[n].cmd_ctrl &= (uint16_t)~0x3000U;
		n++;
	}

	_list[n] = (vdp1_cmdt_t){ .cmd_ctrl = VDP1_CMDT_LOCAL_COORD };
	_list[n].cmd_xa = SCENE_LOCAL_X;
	_list[n].cmd_ya = SCENE_LOCAL_Y;
	n++;
	_square(&_list[n++], 160, 70, 50, 0x801F, PMOD_POLYGON);

	_list[n] = (vdp1_cmdt_t){ 0 };
	vdp1_cmdt_end_set(&_list[n]);
	n++;

	assert(n <= HAND_TABLES);

	vdp1_sync_cmdt_put(_list, (uint16_t)n, 0);
	vdp1_sync_render();
}
#else
static void
_add(int16_t x, int16_t y, int16_t size, uint16_t color, uint16_t depth)
{
	draw_list_shape_t shape = {
		.kind = DRAW_LIST_SHAPE_POLYGON,
		.color = color
	};
	const int16_t right = (int16_t)(x + size - 1);
	const int16_t bottom = (int16_t)(y + size - 1);

	shape.points[0] = (int16_vec2_t){ .x = x, .y = y };
	shape.points[1] = (int16_vec2_t){ .x = right, .y = y };
	shape.points[2] = (int16_vec2_t){ .x = right, .y = bottom };
	shape.points[3] = (int16_vec2_t){ .x = x, .y = bottom };

	(void)draw_list_shape_add(&shape, depth);
}

static void
_frame(uint32_t frame)
{
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);
	const draw_list_window_t part = {
		.clip_ul = { .x = SCENE_CLIP_ULX, .y = SCENE_CLIP_ULY },
		.clip_lr = { .x = SCENE_CLIP_LRX, .y = SCENE_CLIP_LRY },
		.local = { .x = SCENE_LOCAL_X, .y = SCENE_LOCAL_Y },
		.far = DRAW_LIST_FAR_NONE
	};
	uint16_t model1;
	uint16_t model2;
	// The wait for the second SH-2 is not the list's cost.
	uint16_t waiting = 0;

	_model_make(frame);
#if defined(CMDTS_RUN)
	_slave_start(frame, draw_list_run_place_get(&_runs[1]));
#else
	_slave_start(frame, SCENE_LINK_PLACE);
	_slave_wait();
#endif

	cpu_frt_count_set(0);
	draw_list_begin(NULL);

	// Added out of depth order, so the sort moves them.
	_add(60, 70, 50, 0xFC1F, SCENE_DEPTH_NEAR);

	const uint16_t before1 = cpu_frt_count_get();

#if defined(CMDTS_RUN)
	// Sent before its add.
	(void)draw_list_run_put(&_runs[0], _models[0], SCENE_MODEL_TABLES);
	(void)draw_list_run_add(&_runs[0], DEPTH_MODEL_1);
#else
	(void)draw_list_cmdts_add(_models[0], SCENE_MODEL_TABLES, DEPTH_MODEL_1);
#endif

	model1 = (uint16_t)(cpu_frt_count_get() - before1);

	_add(50, 30, 90, 0x83E0, SCENE_DEPTH_FAR);
	(void)draw_list_cmdts_add(_counter, SCENE_COUNTER_TABLES, SCENE_DEPTH_COUNTER);

#if defined(CMDTS_RUN)
	// A run that holds too few draws nothing, and one sent no tables neither: at the nearest depth, where they would
	// show.
	(void)draw_list_run_add(&_short_run, 0);
	const bool fitted = draw_list_run_put(&_short_run, _counter, SCENE_COUNTER_TABLES);
	const uint16_t refused = draw_list_refused_get();

	(void)draw_list_run_put(&_empty_run, NULL, 0);
	(void)draw_list_run_add(&_empty_run, 0);
#endif

	draw_list_window_open(&part);
	_add(160, 70, 50, 0x801F, SCENE_DEPTH_NEAR);

	const uint16_t before2 = cpu_frt_count_get();

#if defined(CMDTS_RUN)
	// Added before the second SH-2 has made it.
	(void)draw_list_run_add(&_runs[1], SCENE_DEPTH_MODEL);

	const uint16_t added2 = cpu_frt_count_get();

	_slave_wait();

	const uint16_t waited2 = cpu_frt_count_get();

	(void)draw_list_run_linked_put(&_runs[1], _models[1], SCENE_MODEL_TABLES, MODEL_ELEMENT(0),
	    MODEL_ELEMENT(SCENE_MODEL_TABLES - 1));
	model2 = (uint16_t)((added2 - before2) + (cpu_frt_count_get() - waited2));
	waiting = (uint16_t)(waited2 - added2);
#else
	(void)draw_list_cmdts_linked_add(_models[1], SCENE_LINK_PLACE, MODEL_ELEMENT(0), SCENE_MODEL_TABLES,
	    SCENE_DEPTH_MODEL);
	model2 = (uint16_t)(cpu_frt_count_get() - before2);
#endif

	_add(150, 30, 90, 0xFFE0, SCENE_DEPTH_FAR);
	draw_list_submit();

	results[RESULT_TICKS_LIST] = (uint16_t)(cpu_frt_count_get() - waiting);
	results[RESULT_TICKS_MODEL1] = model1;
	results[RESULT_TICKS_MODEL2] = model2;
#if defined(CMDTS_RUN)
	results[RESULT_REFUSED] = (uint16_t)(fitted ? 0 : refused);
#endif
}
#endif /* CMDTS_HAND */

void
main(void)
{
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);

	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_dual_comm_mode_set(CPU_DUAL_ENTRY_ICI);
	cpu_dual_slave_set(_slave_entry);

#if !defined(CMDTS_HAND)
	draw_list_init();
	draw_list_mode_set(DRAW_LIST_MODE_REFUSE);
#endif
#if defined(CMDTS_RUN)
	(void)sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);

	for (uint32_t i = 0; i < 2; i++) {
		void * const vram = sprite_vram_alloc(SPRITE_VRAM_CHAR, DRAW_LIST_RUN_SIZE(SCENE_MODEL_TABLES, 2), NULL);

		assert(vram != NULL);
		draw_list_run_init(&_runs[i], (vdp1_vram_t)vram, SCENE_MODEL_TABLES, 2);
	}

	void * const short_vram = sprite_vram_alloc(SPRITE_VRAM_CHAR, DRAW_LIST_RUN_SIZE(2, 2), NULL);
	void * const empty_vram = sprite_vram_alloc(SPRITE_VRAM_CHAR, DRAW_LIST_RUN_SIZE(2, 1), NULL);

	assert((short_vram != NULL) && (empty_vram != NULL));
	draw_list_run_init(&_short_run, (vdp1_vram_t)short_vram, 2, 2);
	draw_list_run_init(&_empty_run, (vdp1_vram_t)empty_vram, 2, 1);
#endif

	_counter_make();
	results[RESULT_REFUSED] = 0;

	for (uint32_t frame = 0; ; frame++) {
		_frame(frame);
		results[RESULT_MAGIC] = SCENE_RESULT_MAGIC;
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
