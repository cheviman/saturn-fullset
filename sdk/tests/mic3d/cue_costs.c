/**
 *    Name:         cue_costs.c
 *    Description:  What a face costs the master with libmic3d's depth cue from a table of colours (#1141): four meshes
 *                  of 210 untextured faces each on one CPU, drawn with no render flag, the Gouraud cue (spread evenly
 *                  and by a shift), lit flat by one light's level, and the table of colours (both ways); each mode's
 *                  master cycles a frame, over COST_FRAMES frames, go to VDP1 VRAM, which cue_colors.py --costs
 *                  prints. With CUE_COSTS_NO_COLORS the modes of the table aren't there, so the program builds against
 *                  a libmic3d without it.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>

#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define SPRITE_PRIORITY 6

#define COLUMNS 16
#define ROWS 15
#define POINTS (COLUMNS * ROWS)
#define QUADS ((COLUMNS - 1) * (ROWS - 1))
#define MESHES 4
#define SCREEN_DISTANCE 160
#define SORT_LISTS 256
#define LEVELS 256
#define COLORS 4
#define COST_FRAMES 8
#define COST_MODES 6
// The cue's distances, the faces' depths between 100 and 400 units in front of the eye
#define CUE_NEAR 100
#define CUE_FAR 400
#define SHIFT_RANGE_LOG2 7
#define GOURAUD_VRAM 0x18000
#define GOURAUD_TABLES 8
// The report: COST_MAGIC, then each mode's cycles a frame, two words each
#define REPORT_VRAM 0x1A000
#define COST_MAGIC 0x1141

enum {
	MODE_NONE,
	MODE_CUE_EVEN,
	MODE_CUE_SHIFT,
	MODE_FLAT,
	MODE_COLORS_EVEN,
	MODE_COLORS_SHIFT
};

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
static rgb1555_t _table[COLORS][LEVELS];
static fix16_vec3_t _points[MESHES][POINTS];
static fix16_vec3_t _normals[MESHES][POINTS];
static fix16_vec3_t _polygon_normals[QUADS];
static polygon_t _polygons[QUADS];
static attribute_t _attributes[QUADS];
static mesh_t _meshes[MESHES];
static fix16_mat43_t _world;

static void _scene_make(void);
static void _mode_set(uint32_t mode);

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, (rgb1555_t){ .raw = 0x8000 });
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);

	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	cpu_perf_init();

	mic3d_init(&_workarea);
	vdp1_sync_interval_set(-1);

	render_perspective_set(0x4000);
	render_near_level_set(7);
	render_far_level_set(2);
	render_sort_depth_set(_sort_lists, SORT_LISTS);

	_scene_make();

	light_dir_set(0, &(fix16_vec3_t){ .x = 0, .y = 0, .z = FIX16(1.0f) });
	light_color_set(0, RGB1555(1, 31, 31, 31));
	light_toggle(0, true);
	light_flat_rule_set(LIGHT_FLAT_RULE_ONE_LEVEL, 0);

	uint32_t cycles[COST_MODES] = {};

	for (uint32_t mode = 0; mode < COST_MODES; mode++) {
#ifdef CUE_COSTS_NO_COLORS
		if (mode >= MODE_COLORS_EVEN) {
			break;
		}
#endif
		cpu_perf_t perf;

		_mode_set(mode);

		// The first frame fills the cache with the mode's code and isn't counted
		for (uint32_t frame = 0; frame <= COST_FRAMES; frame++) {
			if (frame == 1) {
				cpu_perf_clear(&perf);
			}
			cpu_perf_start(&perf);

			for (uint32_t m = 0; m < MESHES; m++) {
				render_mesh_xform(&_meshes[m], &_world);
			}

			cpu_perf_stop(&perf);

			render_end();
			vdp1_sync_render();
			vdp1_sync();
			vdp1_sync_wait();
		}

		// The FRT's divisor is 8, 32 or 128 (CKS, SH7604 hardware manual 11.2.5)
		cycles[mode] = (cpu_perf_ticks_get(&perf) << (3 + (2 * perf.clock_div))) / COST_FRAMES;
	}

	volatile uint16_t * const report = (volatile uint16_t *)VDP1_VRAM(REPORT_VRAM);

	for (uint32_t mode = 0; mode < COST_MODES; mode++) {
		report[1 + (2 * mode)] = cycles[mode] >> 16;
		report[2 + (2 * mode)] = cycles[mode];
	}
	report[0] = COST_MAGIC;

	while (true) {
	}
}

static void
_mode_set(uint32_t mode)
{
	render_flags_t flags;
	flags = RENDER_FLAGS_DEPTH_CUE;

	switch (mode) {
	case MODE_NONE:
		flags = RENDER_FLAGS_NONE;
		break;
	case MODE_CUE_EVEN:
		render_depth_cue_set(VDP1_VRAM(GOURAUD_VRAM), GOURAUD_TABLES, FIX16(CUE_NEAR), FIX16(CUE_FAR));
		break;
	case MODE_CUE_SHIFT:
		render_depth_cue_shift_set(VDP1_VRAM(GOURAUD_VRAM), FIX16(CUE_NEAR), SHIFT_RANGE_LOG2, 3);
		break;
	case MODE_FLAT:
		flags = RENDER_FLAGS_FLAT_LIGHTING;
		break;
#ifndef CUE_COSTS_NO_COLORS
	case MODE_COLORS_EVEN:
		render_depth_cue_colors_set(&_table[0][0], LEVELS, FIX16(CUE_NEAR), FIX16(CUE_FAR));
		break;
	case MODE_COLORS_SHIFT:
		render_depth_cue_colors_shift_set(&_table[0][0], FIX16(CUE_NEAR), SHIFT_RANGE_LOG2, 8);
		break;
#endif
	default:
		break;
	}

	render_flags_set(flags);
}

static void
_scene_make(void)
{
	fix16_mat43_identity(&_world);

	for (uint32_t row = 0; row < COLORS; row++) {
		for (uint32_t level = 0; level < LEVELS; level++) {
			_table[row][level].raw = 0x8000 | (row << 8) | level;
		}
	}

	// A plane tipped away from the eye: each row of points deeper, and the screen's place whatever the depth
	for (uint32_t m = 0; m < MESHES; m++) {
		for (uint32_t r = 0; r < ROWS; r++) {
			const int32_t depth = CUE_NEAR + (int32_t)((r * (CUE_FAR - CUE_NEAR)) / (ROWS - 1));
			const int32_t sy = -90 + (int32_t)((r * 180) / (ROWS - 1));

			for (uint32_t c = 0; c < COLUMNS; c++) {
				const int32_t sx = -140 + (int32_t)((c * 280) / (COLUMNS - 1)) + (int32_t)(3 * m);
				fix16_vec3_t * const point = &_points[m][(r * COLUMNS) + c];

				point->x = -(((int64_t)sx * depth * 65536) / SCREEN_DISTANCE);
				point->y = ((int64_t)sy * depth * 65536) / SCREEN_DISTANCE;
				point->z = fix16_int32_from(-depth);
				_normals[m][(r * COLUMNS) + c] = (fix16_vec3_t){ .x = 0, .y = 0, .z = FIX16(1.0f) };
			}
		}
	}

	for (uint32_t q = 0; q < QUADS; q++) {
		const uint32_t first = ((q / (COLUMNS - 1)) * COLUMNS) + (q % (COLUMNS - 1));

		_polygons[q].indices.p0 = first;
		_polygons[q].indices.p1 = first + 1;
		_polygons[q].indices.p2 = first + COLUMNS + 1;
		_polygons[q].indices.p3 = first + COLUMNS;
		_polygons[q].flags.sort_type = SORT_TYPE_CENTER;
		_polygons[q].flags.plane_type = PLANE_TYPE_DOUBLE;
		_polygons[q].flags.use_texture = false;
		_polygon_normals[q] = (fix16_vec3_t){ .x = 0, .y = 0, .z = FIX16(1.0f) };

		_attributes[q].control.raw = 0x1004;
		_attributes[q].draw_mode.raw = 0x00C0;
		_attributes[q].palette_data.raw = 0xFC00;
		_attributes[q].texture_slot = q % COLORS;
		_attributes[q].shading_slot = 0;
	}

	for (uint32_t m = 0; m < MESHES; m++) {
		_meshes[m].points = _points[m];
		_meshes[m].points_count = POINTS;
		_meshes[m].normals = _normals[m];
		_meshes[m].polygons = _polygons;
		_meshes[m].attributes = _attributes;
		_meshes[m].polygons_count = QUADS;
		_meshes[m].polygon_normals = _polygon_normals;
	}
}
