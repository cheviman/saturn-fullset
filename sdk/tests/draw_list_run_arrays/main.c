/**
 *    Name:         main.c
 *    Description:  The called runs' test's program (#1181): a bones_scene_t made by both SH-2s, sent as one chain, a
 *                  run of three arrays in order, one model cut in two parts and two models in one run of parts, one
 *                  model made by each SH-2, each with a polygon through them, and a run that refuses an array past its
 *                  capacity. With ARRAYS_HAND the program writes its whole list itself; with ARRAYS_RUN they are called
 *                  runs; ARRAYS_CONTROL puts the polygon that goes through the first model over it. The meshes are
 *                  mic3d_bones' (figure.c).
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdint.h>

#include <janus.h>
#include <cpu/cache.h>
#include <cpu/job.h>
#include <draw_list.h>
#include <sprite_vram.h>

// Whole, for its scene and its arrays, which it keeps to itself.
#include "../mic3d_bones/figure.c"
#include "scene.h"

#define SPRITE_PRIORITY		6

enum { SLAVE, MASTER };

#define MODELS			2
// The room of the scene's run, which bones_scene_link cuts the scene to.
#define SCENE_TABLES		1200
// Where the hand-written list's scene is linked for: figure.c's.
#define HAND_TABLES		3000
#define SHORT_TABLES		4
#define SHORT_PUT		2
// The characters of the faces: every texture's place (figure.c) and size fits.
#define CHARACTER_BYTES		0x2000
#define CHARACTER_PATTERN	0x21
#define CODE_RGB		0x8000U

#define RESULT_MAGIC		0
#define RESULT_REFUSED		1
// FRT ticks of each way of sending, with the DMA idle before each.
#define RESULT_TICKS_CHAIN	2
#define RESULT_TICKS_PUT	3
#define RESULT_TICKS_PUT3	4
#define RESULT_TICKS_CUT	5
#define RESULT_TICKS_PARTS	6
#define RESULT_TICKS_LIST	7
#define RESULT_TABLES_SCENE	8
#define RESULT_TABLES_MODEL	9

static uint32_t _model_rooms[MODELS][BONES_ROOM_SIZE(FIGURE_BONES, FIGURE_POINTS, FIGURE_FACES) / sizeof(uint32_t)];
static vdp1_cmdt_t _models[MODELS][FIGURE_FACES] __aligned(32);
static bones_pose_t _model_poses[MODELS];
static uint32_t _model_counts[MODELS], _model_behind[MODELS];
static vdp1_cmdt_t _short_tables[SHORT_TABLES] __aligned(32);

#if !defined(ARRAYS_HAND)
static draw_list_run_t _scene_run;
static draw_list_run_t _appended_run;
static draw_list_run_t _cut_run;
static draw_list_run_t _parts_run;
static draw_list_run_t _short_run;
#endif

static void
_model_make(uint32_t model)
{
	const bones_room_t room = { .memory = _model_rooms[model], .size = sizeof(_model_rooms[model]) };

	_model_counts[model] = bones_model_build(&room, _models[model], &figure_camera, &_model_poses[model],
	    &_model_behind[model]);
}

static void
_slave_run(void *arg __unused)
{
	cpu_cache_purge();
	_model_make(SLAVE);
	figure_scene_work_begin(SLAVE);
	figure_scene_work(SLAVE);
}

// The scene and the two models, each CPU its own. The counts of the slave's model are read past the cache after it.
static void
_make(void)
{
	const cpu_job_t job = { .run = _slave_run, .where = CPU_JOB_SLAVE };

	figure_scene_begin(RUN_SCENE);

	const cpu_job_id_t id = cpu_jobs_post(&job);

	figure_scene_work_begin(MASTER);
	figure_scene_work(MASTER);
	_model_make(MASTER);
	cpu_jobs_job_wait(id);
	cpu_cache_purge();
}

static void
_polygon(vdp1_cmdt_t *cmdt, int16_t x, int16_t y, int16_t width, int16_t height, uint16_t color)
{
	*cmdt = (vdp1_cmdt_t){ .cmd_ctrl = VDP1_CMDT_POLYGON, .cmd_pmod = 0x00C0, .cmd_colr = color };
	cmdt->cmd_vertices[0] = (int16_vec2_t){ .x = x, .y = y };
	cmdt->cmd_vertices[1] = (int16_vec2_t){ .x = (int16_t)(x + width), .y = y };
	cmdt->cmd_vertices[2] = (int16_vec2_t){ .x = (int16_t)(x + width), .y = (int16_t)(y + height) };
	cmdt->cmd_vertices[3] = (int16_vec2_t){ .x = x, .y = (int16_t)(y + height) };
}

// The polygons that are not in a run, the same in every disc.
static const struct {
	int16_t x, y, width, height;
	uint16_t color;
} _back = { 20, 20, 280, 180, 0x8010 },
  _between_1 = { 90, 60, 130, 90, 0x83E0 },
  _between_2 = { 100, 100, 140, 60, 0xFC1F };

#if defined(ARRAYS_HAND)
static vdp1_cmdt_t _hand_list[HAND_TABLES] __aligned(32);
static uint32_t _n;

static void
_copy(const vdp1_cmdt_t *cmdts, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		_hand_list[_n] = cmdts[i];
		_hand_list[_n].cmd_ctrl &= (uint16_t)~0x7000U;
		_n++;
	}
}

static void
_frame(void)
{
	const vdp1_env_coords_t coords = {
		.system_clip = { .x = SCENE_WIDTH - 1, .y = SCENE_HEIGHT - 1 },
		.user_clip_ul = { .x = 0, .y = 0 },
		.user_clip_lr = { .x = SCENE_WIDTH - 1, .y = SCENE_HEIGHT - 1 },
		.local = { .x = 0, .y = 0 }
	};
	static figure_drawn_t drawn;

	_make();
	(void)figure_scene_link();
	figure_drawn_get(RUN_SCENE, &drawn);

	vdp1_env_preamble_populate(_hand_list, &coords);
	_n = 3;

	_polygon(&_hand_list[_n++], _back.x, _back.y, _back.width, _back.height, _back.color);

	for (uint32_t i = 0; i < drawn.count; i++) {
		_copy(drawn.cmdts[i], 1);
	}

	// The appended run's three arrays are the first model's tables.
	_copy(_models[SLAVE], _model_counts[SLAVE]);

	// The first model, cut where its behind count says, with a polygon through it.
	_copy(_models[MASTER], _model_behind[MASTER]);
	_polygon(&_hand_list[_n++], _between_1.x, _between_1.y, _between_1.width, _between_1.height, _between_1.color);
	_copy(&_models[MASTER][_model_behind[MASTER]], _model_counts[MASTER] - _model_behind[MASTER]);

	const int16_vec2_t clip_ul = { .x = 0, .y = 0 };
	const int16_vec2_t clip_lr = { .x = SCENE_WIDTH - 1, .y = SCENE_HEIGHT - 1 };
	const int16_vec2_t local = { .x = SCENE_LOCAL_X, .y = SCENE_LOCAL_Y };

	_hand_list[_n] = (vdp1_cmdt_t){ 0 };
	vdp1_cmdt_user_clip_coord_set(&_hand_list[_n]);
	vdp1_cmdt_vtx_user_clip_coord_set(&_hand_list[_n], clip_ul, clip_lr);
	_n++;
	_hand_list[_n] = (vdp1_cmdt_t){ 0 };
	vdp1_cmdt_local_coord_set(&_hand_list[_n]);
	vdp1_cmdt_vtx_local_coord_set(&_hand_list[_n], local);
	_n++;

	for (uint32_t model = 0; model < MODELS; model++) {
		_copy(_models[model], _model_behind[model]);
	}

	_polygon(&_hand_list[_n++], _between_2.x, _between_2.y, _between_2.width, _between_2.height, _between_2.color);

	for (uint32_t model = 0; model < MODELS; model++) {
		_copy(&_models[model][_model_behind[model]], _model_counts[model] - _model_behind[model]);
	}

	_copy(_short_tables, SHORT_PUT);

	_hand_list[_n] = (vdp1_cmdt_t){ 0 };
	vdp1_cmdt_end_set(&_hand_list[_n]);
	_n++;

	assert(_n <= HAND_TABLES);

	vdp1_sync_cmdt_put(_hand_list, (uint16_t)_n, 0);
	vdp1_sync_render();
}
#else
#if defined(ARRAYS_CONTROL)
#define DEPTH_BETWEEN_1		SCENE_DEPTH_CONTROL
#else
#define DEPTH_BETWEEN_1		SCENE_DEPTH_BETWEEN
#endif

static void
_add(int16_t x, int16_t y, int16_t width, int16_t height, uint16_t color, uint16_t depth)
{
	draw_list_shape_t shape = { .kind = DRAW_LIST_SHAPE_POLYGON, .color = color };

	shape.points[0] = (int16_vec2_t){ .x = x, .y = y };
	shape.points[1] = (int16_vec2_t){ .x = (int16_t)(x + width), .y = y };
	shape.points[2] = (int16_vec2_t){ .x = (int16_t)(x + width), .y = (int16_t)(y + height) };
	shape.points[3] = (int16_vec2_t){ .x = x, .y = (int16_t)(y + height) };

	(void)draw_list_shape_add(&shape, depth);
}

static uint16_t
_start(void)
{
	vdp1_sync_put_wait();

	return cpu_frt_count_get();
}

static uint16_t
_ticks(uint16_t from)
{
	return (uint16_t)(cpu_frt_count_get() - from);
}

static void
_frame(void)
{
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);
	const draw_list_window_t part = {
		.clip_ul = { .x = 0, .y = 0 },
		.clip_lr = { .x = SCENE_WIDTH - 1, .y = SCENE_HEIGHT - 1 },
		.local = { .x = SCENE_LOCAL_X, .y = SCENE_LOCAL_Y },
		.far = DRAW_LIST_FAR_NONE
	};

	cpu_frt_count_set(0);
	draw_list_begin(NULL);

	const uint16_t began = cpu_frt_count_get();

	// Added before anything is made, the cut run's parts too.
	(void)draw_list_run_add(&_scene_run, SCENE_DEPTH_SCENE);
	(void)draw_list_run_part_add(&_cut_run, 0, SCENE_DEPTH_PART_FAR);
	_add(_between_1.x, _between_1.y, _between_1.width, _between_1.height, _between_1.color, DEPTH_BETWEEN_1);
	(void)draw_list_run_part_add(&_cut_run, 1, SCENE_DEPTH_PART_NEAR);
	_add(_back.x, _back.y, _back.width, _back.height, _back.color, SCENE_DEPTH_BACK);

	const uint16_t before = _ticks(began);

	_make();

	const uint32_t count = _model_counts[SLAVE];
	const uint32_t third = count / 3;
	uint16_t from;

	// The scene.
	const uint32_t place = draw_list_run_place_get(&_scene_run);
	uint32_t counts[BONES_SCENE_WORKERS];

	(void)bones_scene_link(&_scene, place, SCENE_TABLES, counts);
	from = _start();
	(void)draw_list_run_chain_put(&_scene_run, (vdp1_cmdt_t *[]){ _cmdts[0], _cmdts[1] }, counts, BONES_SCENE_WORKERS);
	results[RESULT_TICKS_CHAIN] = _ticks(from);
	results[RESULT_TABLES_SCENE] = (uint16_t)(counts[0] + counts[1]);

	// The same array whole and in three.
	from = _start();
	(void)draw_list_run_put(&_appended_run, _models[SLAVE], (uint16_t)count);
	results[RESULT_TICKS_PUT] = _ticks(from);
	from = _start();
	(void)draw_list_run_put(&_appended_run, _models[SLAVE], (uint16_t)third);
	(void)draw_list_run_append(&_appended_run, &_models[SLAVE][third], (uint16_t)third);
	(void)draw_list_run_append(&_appended_run, &_models[SLAVE][2 * third], (uint16_t)(count - (2 * third)));
	results[RESULT_TICKS_PUT3] = _ticks(from);
	results[RESULT_TABLES_MODEL] = (uint16_t)count;
	(void)draw_list_run_add(&_appended_run, SCENE_DEPTH_APPENDED);

	from = _start();
	(void)draw_list_run_cut_put(&_cut_run, _models[MASTER], (uint16_t)_model_counts[MASTER],
	    (uint16_t)_model_behind[MASTER]);
	results[RESULT_TICKS_CUT] = _ticks(from);

	draw_list_window_open(&part);
	_add(_between_2.x, _between_2.y, _between_2.width, _between_2.height, _between_2.color, SCENE_DEPTH_BETWEEN);

	// Two models in one run of two parts, its parts added one before the sends and one after.
	(void)draw_list_run_part_add(&_parts_run, 1, SCENE_DEPTH_PART_NEAR);
	from = _start();

	for (uint32_t model = 0; model < MODELS; model++) {
		(void)draw_list_run_part_append(&_parts_run, 0, _models[model], (uint16_t)_model_behind[model]);
	}

	for (uint32_t model = 0; model < MODELS; model++) {
		(void)draw_list_run_part_append(&_parts_run, 1, &_models[model][_model_behind[model]],
		    (uint16_t)(_model_counts[model] - _model_behind[model]));
	}

	results[RESULT_TICKS_PARTS] = _ticks(from);
	(void)draw_list_run_part_add(&_parts_run, 0, SCENE_DEPTH_PART_FAR);

	// An array past the capacity is refused and the run keeps what it had. A part with no tables draws nothing.
	(void)draw_list_run_part_add(&_short_run, 0, 0);
	(void)draw_list_run_part_add(&_short_run, 1, SCENE_DEPTH_SHORT);
	(void)draw_list_run_part_append(&_short_run, 1, _short_tables, SHORT_PUT);

	const bool fitted = draw_list_run_append(&_short_run, _short_tables, SHORT_TABLES);

	results[RESULT_REFUSED] = (uint16_t)(fitted ? 0 : draw_list_refused_get());

	draw_list_submit();

	results[RESULT_TICKS_LIST] = before;
}
#endif /* ARRAYS_HAND */

static void
_setup(void)
{
	(void)sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);

	// The faces' characters, and palette codes made RGB, so that the picture tells the faces apart.
	uint8_t * const character = sprite_vram_alloc(SPRITE_VRAM_CHAR, CHARACTER_BYTES, NULL);

	assert(character != NULL);

	for (uint32_t i = 0; i < CHARACTER_BYTES; i++) {
		((volatile uint8_t *)character)[i] = CHARACTER_PATTERN;
	}

	figure_make();

	const uint16_t at = (uint16_t)(((uintptr_t)character - VDP1_VRAM(0)) / 8);

	for (uint32_t i = 0; i < ALL_POSES; i++) {
		scene_poses[i].code |= CODE_RGB;
		scene_poses[i].bank |= CODE_RGB;
		scene_poses[i].character = at;
	}

	for (uint32_t model = 0; model < MODELS; model++) {
		_model_poses[model] = figure_poses[RUN_SPLIT];
		_model_poses[model].code |= CODE_RGB | (model << 10);
		_model_poses[model].bank |= CODE_RGB | (model << 11);
		_model_poses[model].character = at;
		_model_poses[model].x = ((int32_t)model * 2 - 1) * 60 * DOT;
		_model_poses[model].split = 320;
	}

	for (uint32_t i = 0; i < SHORT_TABLES; i++) {
		_polygon(&_short_tables[i], (int16_t)(30 + (i * 40)), 190, 30, 20, (uint16_t)(0x801FU + (i * 0x0420U)));
	}

#if !defined(ARRAYS_HAND)
	draw_list_init();
	draw_list_mode_set(DRAW_LIST_MODE_REFUSE);

#define RUN_VRAM(run, capacity, parts) do {								\
	void * const vram = sprite_vram_alloc(SPRITE_VRAM_CHAR,						\
	    DRAW_LIST_RUN_PARTS_SIZE(capacity, 2, parts), NULL);						\
														\
	assert(vram != NULL);											\
	draw_list_run_parts_init(&run, (vdp1_vram_t)vram, capacity, 2, parts);				\
} while (false)

	RUN_VRAM(_scene_run, SCENE_TABLES, 1);
	RUN_VRAM(_appended_run, FIGURE_FACES, 1);
	RUN_VRAM(_cut_run, FIGURE_FACES, 2);
	RUN_VRAM(_parts_run, MODELS * FIGURE_FACES, 2);
	RUN_VRAM(_short_run, SHORT_TABLES, 2);
#endif
}

void
main(void)
{
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);

	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	// The list takes the VDP1 more than a field, and the automatic interval would cut it at the change.
	vdp1_sync_interval_set(-1);

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_jobs_init();
	_setup();
	results[RESULT_REFUSED] = 0;

	while (true) {
		_frame();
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
