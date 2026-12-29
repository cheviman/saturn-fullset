/**
 *    Name:         instances.c
 *    Description:  The test disc of a list with animated models and fixed lists in it (#1156): plain meshes, frames of the
 *                  walker sample's model, a frame of it with its fixed list and a still model with its own, the frames all
 *                  in the same vectors. Each list is drawn by the four calls on the master and then by
 *                  render_meshes_post and render_meshes_xform, with one CPU and with two, and the command tables and the
 *                  Gouraud tables are compared here word by word. instances.py reads what was counted. The control's lists
 *                  hold the next frame of the animated models, and must differ in every row. MIC3D_INSTANCES_REFUSED posts
 *                  a list with a fixed model the camera is out of the range of, which must stop on the assert.
 *                  The odd lists are posted with memory for the master to take the last plain meshes at the wait (#1158),
 *                  the even ones with none.
 *    Version:      0.2.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include <string.h>
#include "walk.h"
#include "still.h"
#include "instances.h"

#ifdef MIC3D_INSTANCES_CONTROL
#define INSTANCES_TITLE "mic3d_instances 0.2.0 (#1156) CONTROL"
// The control's list is a frame further than the calls'.
#define INSTANCES_LIST_AFTER 1
#else
#define INSTANCES_TITLE "mic3d_instances 0.2.0 (#1156)"
#define INSTANCES_LIST_AFTER 0
#endif

// The back screen's colour word, the last word of bank B1 (main.c's BACK_VRAM).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + INSTANCES_RECORD_OFFSET))
#define SPRITE_PRIORITY 6
#define SORT_LISTS 256
#define TEXTURE_VRAM 0x20000
#define GST_VRAM 0x40000
// The pool's tables and the commands a list is kept in: over what the list's models can take.
#define TABLES 640
#define COMMANDS 640
#define CMDT_WORDS (sizeof(vdp1_cmdt_t) / sizeof(uint16_t))
static_assert(INSTANCES_LISTS == WALK_FRAMES);
// walk.view's range: the distance, a height inside it, and the middle of the turns the camera is at.
#define CAMERA_DISTANCE 120
#define CAMERA_HEIGHT 56
#define CAMERA_TURN 30
#define TARGET_HEIGHT 30

static workarea_mic3d_depth_values_t _depth_values;
static workarea_mic3d_screen_points_t _screen_points;
static workarea_mic3d_sort_singles_t _sort_singles;
static workarea_mic3d_cmdts_t _cmdts;
static workarea_mic3d_render_matrices_t _render_matrices;
static workarea_mic3d_light_matrices_t _light_matrices;
static workarea_mic3d_colors_t _colors;
static workarea_mic3d_work_t _work;

static workarea_mic3d_t _workarea = {
	.depth_values = &_depth_values,
	.screen_points = &_screen_points,
	.sort_singles = &_sort_singles,
	.cmdts = &_cmdts,
	.render_matrices = &_render_matrices,
	.light_matrices = &_light_matrices,
	.colors = &_colors,
	.work = &_work
};

static sort_list_t _sort_lists[SORT_LISTS];
static fix16_vec3_t _vectors[WALK_VECTORS];
static vdp1_gouraud_table_t _gourauds[TABLES];
#ifndef MIC3D_INSTANCES_REFUSED
static vdp1_gouraud_table_t _calls_gourauds[TABLES];
static uint16_t _calls_list[COMMANDS * CMDT_WORDS];
static uint8_t _taken[RENDER_MESHES_MEMORY_SIZE(256)];
#endif

// Where a model stands: on the circle of CAMERA_DISTANCE round the camera, so the camera is at that distance from each, the
// place's turn in degrees; and how far up. The camera is then within walk.view's range of every one of them.
typedef struct {
	int16_t turn;
	int16_t height;
} spot_t;

// Which instance is what, in the list's order: the plain ones two in a row, so render_meshes_xform has a run to deal.
typedef enum {
	KIND_MESH,
	KIND_FRAME,
	KIND_FIXED,
	KIND_FRAME_FIXED
} kind_t;

typedef struct {
	kind_t kind;
	// Frames after the list's: two animated models aren't in step.
	uint32_t ahead;
	spot_t spot;
} placed_t;

static const placed_t _models[] = {
	{ KIND_MESH,        0, { 30, -12 } },
	{ KIND_MESH,        0, { 18, 4 } },
	{ KIND_FRAME,       0, { 42, 0 } },
	{ KIND_FIXED,       0, { 22, 8 } },
	{ KIND_FRAME_FIXED, 3, { 30, 0 } },
	{ KIND_FRAME,       5, { 24, -4 } },
	// The last ones plain, for the master to take at the wait
	{ KIND_MESH,        0, { 40, 12 } },
	{ KIND_MESH,        0, { 36, -8 } }
};

#define MODELS (sizeof(_models) / sizeof(_models[0]))
// The model the refused disc moves out of the range.
#define MODEL_FRAME_FIXED 4
#define OUT_OF_RANGE 40

static fix16_mat43_t _worlds[MODELS];
static render_mesh_instance_t _instances[MODELS];

// The refused disc compares nothing
#ifndef MIC3D_INSTANCES_REFUSED
typedef struct {
	render_flags_t flags;
	render_cpus_t cpus;
	bool posted;
} way_t;

static const way_t _ways[INSTANCES_ROWS] = {
	{ RENDER_FLAGS_FLAT_LIGHTING, RENDER_CPUS_SPLIT, true },
	{ RENDER_FLAGS_FLAT_LIGHTING, RENDER_CPUS_MASTER, true },
	{ RENDER_FLAGS_FLAT_LIGHTING, RENDER_CPUS_MASTER, false },
	{ RENDER_FLAGS_FLAT_LIGHTING, RENDER_CPUS_SPLIT, false },
	{ RENDER_FLAGS_LIGHTING, RENDER_CPUS_SPLIT, true },
	{ RENDER_FLAGS_LIGHTING, RENDER_CPUS_MASTER, true },
	{ RENDER_FLAGS_LIGHTING, RENDER_CPUS_MASTER, false },
	{ RENDER_FLAGS_LIGHTING, RENDER_CPUS_SPLIT, false }
};

static const char * const _names[INSTANCES_ROWS] = INSTANCES_ROW_NAMES;
static uint32_t _counts[INSTANCES_ROWS][INSTANCES_ROW_WORDS];
#endif

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 4, 6, 10));
	vdp2_tvmd_display_set();
}

#ifndef MIC3D_INSTANCES_REFUSED
static void
_list_show(void)
{
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();
}

#endif

static angle_t
_angle(int32_t degrees)
{
	return (angle_t)((degrees * 65536) / 360);
}

// The model's matrix: moved to its spot and turned by the spot's turn less the camera's, so it is seen from a turn within
// the range whichever way fix16_mat33_y_rotate turns.
static void
_world_place(const spot_t *spot, fix16_mat43_t *world)
{
	fix16_mat43_identity(world);
	fix16_mat33_y_rotate(&world->rotation, _angle(spot->turn - CAMERA_TURN), &world->rotation);
	world->translation.x = (fix16_sin(_angle(CAMERA_TURN)) * CAMERA_DISTANCE) -
		(fix16_sin(_angle(spot->turn)) * CAMERA_DISTANCE);
	world->translation.y = fix16_int32_from(spot->height);
	world->translation.z = (fix16_cos(_angle(CAMERA_TURN)) * CAMERA_DISTANCE) -
		(fix16_cos(_angle(spot->turn)) * CAMERA_DISTANCE);
}

// The list at frame f.
static void
_instances_make(uint32_t f)
{
	for (uint32_t m = 0; m < MODELS; m++) {
		const placed_t * const model = &_models[m];
		render_mesh_instance_t * const instance = &_instances[m];
		const uint32_t frame = (f + model->ahead) % WALK_FRAMES;

		_world_place(&model->spot, &_worlds[m]);

		switch (model->kind) {
		case KIND_MESH:
			*instance = (render_mesh_instance_t){ .mesh = &still, .world_matrix = &_worlds[m] };
			break;
		case KIND_FRAME:
			*instance = (render_mesh_instance_t){ .frames = &walk, .vectors = _vectors, .frame = frame,
				.world_matrix = &_worlds[m] };
			break;
		case KIND_FIXED:
			*instance = (render_mesh_instance_t){ .mesh = &still, .fixed = &still_fixed,
				.world_matrix = &_worlds[m] };
			break;
		default:
			*instance = (render_mesh_instance_t){ .frames = &walk, .fixed = &walk_fixed, .vectors = _vectors,
				.frame = frame, .world_matrix = &_worlds[m] };
			break;
		}
	}
}

#ifndef MIC3D_INSTANCES_REFUSED
// The list's models, each by its own call.
static void
_calls_draw(void)
{
	for (uint32_t m = 0; m < MODELS; m++) {
		const render_mesh_instance_t * const instance = &_instances[m];

		switch (_models[m].kind) {
		case KIND_MESH:
			render_mesh_xform(instance->mesh, instance->world_matrix);
			break;
		case KIND_FRAME:
			render_frame_xform(instance->frames, instance->frame, _vectors, instance->world_matrix);
			break;
		case KIND_FIXED:
			render_fixed_xform(instance->mesh, instance->fixed, instance->frame, instance->world_matrix);
			break;
		default:
			render_frame_fixed_xform(instance->frames, instance->fixed, instance->frame, _vectors,
				instance->world_matrix);
			break;
		}
	}
}

// The control's: the animated models a frame on.
static void
_list_change(void)
{
	for (uint32_t m = 0; m < MODELS; m++) {
		if (_instances[m].frames != NULL) {
			_instances[m].frame = (_instances[m].frame + INSTANCES_LIST_AFTER) % WALK_FRAMES;
		}
	}
}

static void
_words_compare(const void *mine, const void *calls, uint32_t words, uint32_t *count)
{
	const uint16_t * const a = mine;
	const uint16_t * const b = calls;

	for (uint32_t w = 0; w < words; w++) {
		if (a[w] != b[w]) {
			(*count)++;
		}
	}
}

static void
_way_compare(const way_t *way, uint32_t *counts)
{
	render_flags_set(way->flags);

	for (uint32_t f = 0; f < INSTANCES_LISTS; f++) {
		_instances_make(f);
		render_cpus_set(RENDER_CPUS_MASTER);
		memset(_gourauds, 0, sizeof(_gourauds));

		_calls_draw();
		render_end();

		const uint32_t commands = render_cmdt_count_get();

		assert(commands <= COMMANDS);

		memcpy(_calls_list, &_cmdts, commands * sizeof(vdp1_cmdt_t));
		memcpy(_calls_gourauds, _gourauds, sizeof(_gourauds));
		_list_show();

		memset(_gourauds, 0, sizeof(_gourauds));
		_list_change();
		render_cpus_set(way->cpus);

		if (way->posted) {
			render_meshes_memory_set(((f & 1) != 0) ? _taken : NULL, sizeof(_taken));
			render_meshes_post(_instances, MODELS);
			render_meshes_wait();
		} else {
			render_meshes_xform(_instances, MODELS);
		}

		render_end();

		const uint32_t mine = render_cmdt_count_get();

		counts[0]++;
		counts[1] += commands;

		if (mine != commands) {
			counts[2]++;
		} else {
			_words_compare(&_cmdts, _calls_list, commands * CMDT_WORDS, &counts[3]);
		}

		_words_compare(_gourauds, _calls_gourauds, (TABLES * sizeof(vdp1_gouraud_table_t)) / sizeof(uint16_t), &counts[4]);
		_list_show();
	}
}
#endif

int
main(void)
{
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	vdp1_env_set(&env);
	vdp1_sync_interval_set(-1);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H" INSTANCES_TITLE);
	vdp2_sync();
	vdp2_sync_wait();

	cpu_jobs_init();

	mic3d_init(&_workarea);
	render_perspective_set(DEG2ANGLE(90.0f));
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	gst_set(VDP1_VRAM(GST_VRAM - 0x1000));
	light_gst_set(_gourauds, TABLES, VDP1_VRAM(GST_VRAM));

	const camera_t camera = {
		.position = {
			.x = fix16_sin(_angle(CAMERA_TURN)) * CAMERA_DISTANCE,
			.y = fix16_int32_from(CAMERA_HEIGHT),
			.z = fix16_cos(_angle(CAMERA_TURN)) * CAMERA_DISTANCE
		},
		.target = { .x = FIX16(0), .y = fix16_int32_from(TARGET_HEIGHT), .z = FIX16(0) },
		.up = { .x = FIX16(0), .y = FIX16(-1), .z = FIX16(0) }
	};
	camera_lookat(&camera);
	camera_moveto(&camera);

	const fix16_vec3_t down = { .x = FIX16(-0.48), .y = FIX16(-0.6), .z = FIX16(-0.64) };
	light_dir_set(0, &down);
	light_color_set(0, RGB1555(1, 24, 23, 20));
	light_toggle(0, true);

	// Every model has the same picture: its characters once, for all
	const vdp1_vram_t vram = VDP1_VRAM(TEXTURE_VRAM);

	for (uint32_t w = 0; w < (WALK_CHARACTERS_SIZE / sizeof(uint16_t)); w++) {
		((volatile uint16_t *)vram)[w] = walk_characters[w];
	}
	tlist_mesh_place(walk_textures, WALK_TEXTURES, NULL, 0, vram, 0);
	tlist_set(walk_textures, WALK_TEXTURES);

#ifdef MIC3D_INSTANCES_REFUSED
	_instances_make(0);
	// Further from the camera than the range goes
	_worlds[MODEL_FRAME_FIXED].translation.x -= fix16_int32_from(OUT_OF_RANGE);
	render_cpus_set(RENDER_CPUS_SPLIT);
	render_meshes_post(_instances, MODELS);
	render_meshes_wait();
	dbgio_printf("mic3d_instances: a camera out of the range was taken\n");
	dbgio_flush();
	vdp2_sync();
#else
	RECORD[0] = 0;

	for (uint32_t r = 0; r < INSTANCES_ROWS; r++) {
		_way_compare(&_ways[r], _counts[r]);
	}

	for (uint32_t r = 0; r < INSTANCES_ROWS; r++) {
		dbgio_printf("\x1b[%lu;1H%-16s", (unsigned long)(3 + r), _names[r]);
		for (uint32_t w = 0; w < INSTANCES_ROW_WORDS; w++) {
			RECORD[1 + (r * INSTANCES_ROW_WORDS) + w] = _counts[r][w];
			dbgio_printf(" %4lu", (unsigned long)_counts[r][w]);
		}
	}
	dbgio_flush();
	vdp2_sync();
	RECORD[0] = INSTANCES_DONE;
#endif

	while (true) {
	}
}
