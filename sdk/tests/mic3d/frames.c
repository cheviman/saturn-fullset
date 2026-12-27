/**
 *    Name:         frames.c
 *    Description:  The test disc of a model animated by its points (#1047): the walker sample's eight files as one model of
 *                  eight frames, in 16 bits and in 8, and each file as a still model of its own. Every frame is drawn from
 *                  both, unlit, lit flat, lit a point and on both CPUs, and their command lists and Gouraud tables are
 *                  compared here word by word; half way between two frames, the points are compared with the still models'.
 *                  Then the animation runs, the frames beside a still model of each. frames.py reads what was counted.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include <string.h>
#include "walk.h"
#include "walk_bytes.h"
#include "still_0.h"
#include "still_1.h"
#include "still_2.h"
#include "still_3.h"
#include "still_4.h"
#include "still_5.h"
#include "still_6.h"
#include "still_7.h"
#include "frames.h"

#ifdef MIC3D_FRAMES_CONTROL
#define FRAMES_TITLE "mic3d_frames 0.1.0 (#1047) CONTROL"
// The control compares a frame with the next one's still model.
#define FRAMES_STILL_AFTER 1
#else
#define FRAMES_TITLE "mic3d_frames 0.1.0 (#1047)"
#define FRAMES_STILL_AFTER 0
#endif

// The back screen's colour word, the last word of bank B1 (main.c's BACK_VRAM).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + FRAMES_RECORD_OFFSET))
#define SPRITE_PRIORITY 6
#define SORT_LISTS 256
#define FACES WALK_POLYGONS
#define TEXTURE_VRAM 0x20000
#define GST_VRAM 0x40000
#define CMDT_WORDS (sizeof(vdp1_cmdt_t) / sizeof(uint16_t))
// CMDXA to CMDYD of a command table (ST-013-R3, chapter 6): words 6 to 13.
#define CMDT_FIRST_COORDINATE 6
#define CMDT_LAST_COORDINATE 13
#define CHANNEL_BITS 5
#define CHANNEL_MASK 0x1F
#define CAMERA_DISTANCE 130
#define CAMERA_HEIGHT 70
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
static fix16_mat43_t _world;
static fix16_vec3_t _vectors[WALK_VECTORS];
static vdp1_gouraud_table_t _gourauds[FACES];
static vdp1_gouraud_table_t _still_gourauds[FACES];
static uint16_t _still_list[FACES * CMDT_WORDS];

static const mesh_t * const _stills[WALK_FRAMES] = {
	&still_0, &still_1, &still_2, &still_3, &still_4, &still_5, &still_6, &still_7
};

typedef struct {
	const mesh_frames_t *frames;
	render_flags_t flags;
	render_cpus_t cpus;
} frames_row_t;

// The last row, between two frames, has no lists.
static const frames_row_t _rows[FRAMES_ROWS - 1] = {
	{ &walk, RENDER_FLAGS_NONE, RENDER_CPUS_MASTER },
	{ &walk, RENDER_FLAGS_FLAT_LIGHTING, RENDER_CPUS_MASTER },
	{ &walk, RENDER_FLAGS_LIGHTING, RENDER_CPUS_MASTER },
	{ &walk, RENDER_FLAGS_FLAT_LIGHTING, RENDER_CPUS_SPLIT },
	{ &walk_bytes, RENDER_FLAGS_NONE, RENDER_CPUS_MASTER },
	{ &walk_bytes, RENDER_FLAGS_FLAT_LIGHTING, RENDER_CPUS_MASTER },
	{ &walk_bytes, RENDER_FLAGS_LIGHTING, RENDER_CPUS_MASTER }
};

static const char * const _names[FRAMES_ROWS] = FRAMES_ROW_NAMES;
static uint32_t _counts[FRAMES_ROWS][FRAMES_ROW_WORDS];

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 4, 6, 10));
	vdp2_tvmd_display_set();
}

static void
_list_show(void)
{
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();
}

static void
_world_place(uint32_t eighths, fix16_t x)
{
	fix16_mat43_identity(&_world);
	fix16_mat33_y_rotate(&_world.rotation, (angle_t)(eighths * 0x2000 + 0x0C00), &_world.rotation);
	_world.translation.x = x;
}

static uint32_t
_apart(int32_t a, int32_t b)
{
	return (uint32_t)((a > b) ? (a - b) : (b - a));
}

static void
_lists_compare(uint32_t commands, uint32_t *counts)
{
	const uint16_t * const list = (const uint16_t *)&_cmdts;

	for (uint32_t w = 0; w < (commands * CMDT_WORDS); w++) {
		if (list[w] == _still_list[w]) {
			continue;
		}

		const uint32_t field = w % CMDT_WORDS;

		if ((field >= CMDT_FIRST_COORDINATE) && (field <= CMDT_LAST_COORDINATE)) {
			counts[3]++;
			counts[4] = max(counts[4], _apart((int16_t)list[w], (int16_t)_still_list[w]));
		} else {
			counts[5]++;
		}
	}
}

static void
_gourauds_compare(uint32_t *counts)
{
	const uint16_t * const mine = (const uint16_t *)_gourauds;
	const uint16_t * const still = (const uint16_t *)_still_gourauds;

	for (uint32_t w = 0; w < (sizeof(_gourauds) / sizeof(uint16_t)); w++) {
		if (mine[w] == still[w]) {
			continue;
		}
		counts[6]++;
		for (uint32_t shift = 0; shift < (3 * CHANNEL_BITS); shift += CHANNEL_BITS) {
			counts[7] = max(counts[7], _apart((mine[w] >> shift) & CHANNEL_MASK, (still[w] >> shift) & CHANNEL_MASK));
		}
	}
}

static void
_row_compare(const frames_row_t *row, uint32_t *counts)
{
	render_flags_set(row->flags);
	render_cpus_set(row->cpus);

	for (uint32_t f = 0; f < WALK_FRAMES; f++) {
		_world_place(f, FIX16(0));
		memset(_gourauds, 0, sizeof(_gourauds));

		render_mesh_xform(_stills[(f + FRAMES_STILL_AFTER) % WALK_FRAMES], &_world);

		render_end();

		const uint32_t commands = render_cmdt_count_get();

		memcpy(_still_list, &_cmdts, commands * sizeof(vdp1_cmdt_t));
		memcpy(_still_gourauds, _gourauds, sizeof(_gourauds));
		_list_show();

		memset(_gourauds, 0, sizeof(_gourauds));
		render_frame_xform(row->frames, f, _vectors, &_world);
		render_end();

		const uint32_t mine = render_cmdt_count_get();

		counts[0]++;
		counts[1] += commands;
		if (mine != commands) {
			counts[2]++;
		} else {
			_lists_compare(commands, counts);
			_gourauds_compare(counts);
		}
		_list_show();
	}
}

// Half way between a frame and the next, and at both ends of the way: each point against the middle of the still models',
// in the steps of a fix16, and out of the sphere by any.
static void
_between_compare(uint32_t *counts)
{
	mesh_t mesh;

	for (uint32_t f = 0; f < WALK_FRAMES; f++) {
		const uint32_t next = (f + 1) % WALK_FRAMES;
		const mesh_t * const a = _stills[f];
		const mesh_t * const b = _stills[(next + FRAMES_STILL_AFTER) % WALK_FRAMES];

		for (uint32_t part = 0; part <= 2; part++) {
			mesh_between_make(&walk, f, next, (fix16_t)(part * 0x8000), _vectors, &mesh);
			counts[0]++;
			counts[1] += mesh.points_count;

			for (uint32_t c = 0; c < (mesh.points_count * 3); c++) {
				const int32_t pa = ((const fix16_t *)a->points)[c];
				const int32_t pb = ((const fix16_t *)b->points)[c];
				const uint32_t off = _apart(((const fix16_t *)mesh.points)[c], pa + (((pb - pa) / 2) * (int32_t)part));

				counts[3] += (off > 1) ? 1 : 0;
				counts[4] = max(counts[4], off);
			}
			for (uint32_t p = 0; p < mesh.points_count; p++) {
				const int64_t x = mesh.points[p].x - mesh.bound.center.x;
				const int64_t y = mesh.points[p].y - mesh.bound.center.y;
				const int64_t z = mesh.points[p].z - mesh.bound.center.z;

				counts[5] += (((x * x) + (y * y) + (z * z)) > ((int64_t)mesh.bound.radius * mesh.bound.radius)) ? 1 : 0;
			}
		}
	}
}

// What the frame costs the master before it is drawn as any mesh, and what drawing a still one does, the least of some.
static void
_costs_measure(uint32_t *costs)
{
	mesh_t mesh;

	render_flags_set(RENDER_FLAGS_NONE);
	render_cpus_set(RENDER_CPUS_MASTER);
	memset(costs, 0xFF, FRAMES_COSTS * sizeof(uint32_t));

	for (uint32_t i = 0; i < FRAMES_TIMES; i++) {
		uint16_t at[FRAMES_COSTS + 1];

		_world_place(i, FIX16(0));
		at[0] = cpu_frt_count_get();
		mesh_frame_make(&walk, i % WALK_FRAMES, _vectors, &mesh);
		at[1] = cpu_frt_count_get();
		mesh_frame_make(&walk_bytes, i % WALK_FRAMES, _vectors, &mesh);
		at[2] = cpu_frt_count_get();
		mesh_between_make(&walk, i % WALK_FRAMES, 0, 0x5555, _vectors, &mesh);
		at[3] = cpu_frt_count_get();
		render_mesh_xform(_stills[i % WALK_FRAMES], &_world);
		at[4] = cpu_frt_count_get();
		render_end();
		_list_show();

		for (uint32_t c = 0; c < FRAMES_COSTS; c++) {
			costs[c] = min(costs[c], (uint32_t)(uint16_t)(at[c + 1] - at[c]));
		}
	}
}

void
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
	dbgio_printf("\x1b[2J\x1b[1;1H" FRAMES_TITLE);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	render_perspective_set(DEG2ANGLE(90.0f));
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	gst_set(VDP1_VRAM(GST_VRAM - 0x1000));
	light_gst_set(_gourauds, FACES, VDP1_VRAM(GST_VRAM));

	const camera_t camera = {
		.position = { .x = FIX16(0), .y = fix16_int32_from(CAMERA_HEIGHT), .z = fix16_int32_from(CAMERA_DISTANCE) },
		.target = { .x = FIX16(0), .y = fix16_int32_from(TARGET_HEIGHT), .z = FIX16(0) },
		.up = { .x = FIX16(0), .y = FIX16(-1), .z = FIX16(0) }
	};
	camera_lookat(&camera);
	camera_moveto(&camera);

	const fix16_vec3_t down = { .x = FIX16(-0.48), .y = FIX16(-0.6), .z = FIX16(-0.64) };
	const fix16_vec3_t across = { .x = FIX16(0.8), .y = FIX16(0), .z = FIX16(-0.6) };
	light_dir_set(0, &down);
	light_color_set(0, RGB1555(1, 24, 23, 20));
	light_toggle(0, true);
	light_dir_set(1, &across);
	light_color_set(1, RGB1555(1, 5, 7, 11));
	light_toggle(1, true);

	// Every model has the same picture: its characters once, for all
	const vdp1_vram_t vram = VDP1_VRAM(TEXTURE_VRAM);

	for (uint32_t w = 0; w < (WALK_CHARACTERS_SIZE / sizeof(uint16_t)); w++) {
		((volatile uint16_t *)vram)[w] = walk_characters[w];
	}
	tlist_mesh_place(walk_textures, WALK_TEXTURES, NULL, 0, vram, 0);
	tlist_set(walk_textures, WALK_TEXTURES);

	uint32_t costs[FRAMES_COSTS];

	for (uint32_t r = 0; r < (FRAMES_ROWS - 1); r++) {
		_row_compare(&_rows[r], _counts[r]);
	}
	_between_compare(_counts[FRAMES_ROWS - 1]);
	_costs_measure(costs);

	for (uint32_t r = 0; r < FRAMES_ROWS; r++) {
		dbgio_printf("\x1b[%lu;1H%-13s", (unsigned long)(2 + r), _names[r]);
		for (uint32_t w = 0; w < FRAMES_ROW_WORDS; w++) {
			RECORD[1 + (r * FRAMES_ROW_WORDS) + w] = _counts[r][w];
			if (w >= 2) {
				dbgio_printf(" %3lu", (unsigned long)_counts[r][w]);
			}
		}
	}
	for (uint32_t c = 0; c < FRAMES_COSTS; c++) {
		RECORD[1 + (FRAMES_ROWS * FRAMES_ROW_WORDS) + c] = costs[c];
	}
	dbgio_flush();
	RECORD[0] = FRAMES_DONE;

	// The animation, the still models on the left
	render_flags_set(RENDER_FLAGS_FLAT_LIGHTING);
	for (uint32_t t = 0; true; t = (t + 1) % (WALK_FRAMES * 8)) {
		_world_place(0, FIX16(-45));
		render_mesh_xform(_stills[t / 8], &_world);

		_world_place(0, FIX16(45));
		render_frame_xform(&walk, t / 8, _vectors, &_world);
		render_end();
		_list_show();
		vdp2_sync();
		vdp2_sync_wait();
	}
}
