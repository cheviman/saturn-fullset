/**
 *    Name:         dsp_points.c
 *    Description:  libmic3d's points on the SCU DSP against the SH-2's (#701), by the points of a mesh, for a console:
 *                  what render_mesh_xform takes each way with one CPU and with both, what the DSP's program takes by
 *                  itself, and whether both ways leave the same points. One page, for one photo.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>
#include <mic3d.h>
#include <mic3d/points_dsp.h>

#include "dsp_points.h"
#include "points_dsp_program.h"

#define TITLE			"mic3d_dsp_points 0.1.0 (#701)"
#define ROW_AT			"\x1b[%lu;1H"
// The last word of VDP2 VRAM: the back screen's colour.
#define BACK_COLOR_VRAM		VDP2_VRAM_ADDR(3, 0x1FFFE)

#define RECORD			((volatile uint32_t *)VDP2_VRAM_ADDR(0, DP_RECORD_OFFSET))

#define FOV_ANGLE		0x4000
#define NEAR_LEVEL		7
#define FAR_LEVEL		1
#define SORT_LIST_COUNT		64
#define CAMERA_Y		40
#define CAMERA_Z		150
#define MESH_TURN		20.0f
// A polygon's CMDCTRL and CMDPMOD: ECD and SPD, RGB (VDP1 User's Manual, tables 6.2 and 6.3).
#define FACE_CTRL		0x0004
#define FACE_PMOD		0x00C0

// points_dsp.dsp's parameters and what a block holds (points_dsp.c).
#define PARAMS_ADDRESS		(DSP_RAM_PAGE_3 << 6)
#define BLOCK_POINTS		15
#define BLOCK_WORDS		64
#define DSP_ADDRESS(p)		((uint32_t)(uintptr_t)(p) >> 2)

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

static sort_list_t _sort_lists[SORT_LIST_COUNT];

static fix16_vec3_t _points[DP_POINTS] __aligned(16);
static fix16_vec3_t _points_wide[DP_POINTS] __aligned(16);
static polygon_t _polygon;
static attribute_t _attribute;
static fix16_mat43_t _world;

static const uint32_t _sizes[DP_SIZES] = { 15, 30, 45, 60, 90, 120, 240, 480 };

// What one way leaves of a mesh: the points' coordinates and depths, as libmic3d's pools have them.
static uint32_t _kept[2][DP_POINTS];

// The DSP's own run: the matrix and where its blocks go.
static fix16_mat43_t _own_matrix __aligned(16);
static uint32_t _own_blocks[DP_POINTS / BLOCK_POINTS][BLOCK_WORDS] __aligned(16);

// The FRT's divider, as the last run had it (cpu_perf_ticks_us).
static uint8_t _clock_div;

static uint32_t
_mesh_run(const fix16_vec3_t *points, uint32_t count, render_cpus_t cpus, bool dsp)
{
	const mesh_t mesh = {
		.points = points,
		.points_count = count,
		.polygons = &_polygon,
		.polygons_count = 1,
		.attributes = &_attribute
	};
	cpu_perf_t perf;

	render_cpus_set(cpus);
	render_points_dsp_set(dsp);
	// The DSP's program is loaded with the first mesh, which isn't timed
	render_mesh_xform(&mesh, &_world);
	render_end();

	cpu_cache_purge();
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	render_mesh_xform(&mesh, &_world);
	cpu_perf_stop(&perf);
	render_end();
	_clock_div = perf.clock_div;

	return cpu_perf_ticks_get(&perf);
}

static bool
_equal(const fix16_vec3_t *points, uint32_t count, render_cpus_t cpus)
{
	(void)_mesh_run(points, count, cpus, false);
	memcpy(_kept[0], _screen_points.pool, count * sizeof(uint32_t));
	memcpy(_kept[1], _depth_values.pool, count * sizeof(uint32_t));

	(void)_mesh_run(points, count, cpus, true);

	return (memcmp(_kept[0], _screen_points.pool, count * sizeof(uint32_t)) == 0) &&
	    (memcmp(_kept[1], _depth_values.pool, count * sizeof(uint32_t)) == 0);
}

// The program from its start to its END, while the SH-2 only asks the SCU whether it has ended: its commands and its
// DMA with work RAM-H to itself. The program is already in the DSP.
static uint32_t
_own_run(uint32_t count)
{
	cpu_perf_t perf;

	scu_dsp_program_end_wait();
	scu_dsp_program_pc_set(POINTS_DSP_PROGRAM_START);
	MEMORY_WRITE(32, SCU(PDA), PARAMS_ADDRESS);
	MEMORY_WRITE(32, SCU(PDD), DSP_ADDRESS(_points));
	MEMORY_WRITE(32, SCU(PDD), DSP_ADDRESS(_own_blocks));
	MEMORY_WRITE(32, SCU(PDD), count / BLOCK_POINTS);
	MEMORY_WRITE(32, SCU(PDD), DSP_ADDRESS(&_own_matrix));
	// The depth's scale, the sort lists' scale and the depth's offset: any do for the time
	MEMORY_WRITE(32, SCU(PDD), 1);
	MEMORY_WRITE(32, SCU(PDD), 1);
	MEMORY_WRITE(32, SCU(PDD), 0);

	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	scu_dsp_program_start();
	scu_dsp_program_end_wait();
	cpu_perf_stop(&perf);

	return cpu_perf_ticks_get(&perf);
}

static void
_size_run(uint32_t s)
{
	static const bool order[DP_ORDER] = { false, true, true, false };
	volatile uint32_t * const record = &RECORD[DP_W_SIZES + (s * DP_SIZE_WORDS)];
	const uint32_t count = _sizes[s];
	uint32_t alone[2] = { 0, 0 };
	uint32_t split[2] = { 0, 0 };
	uint32_t wins = 0;
	uint32_t own = 0;

	for (uint32_t r = 0; r < DP_REPS; r++) {
		uint32_t rep[2] = { 0, 0 };

		for (uint32_t i = 0; i < DP_ORDER; i++) {
			rep[order[i]] += _mesh_run(_points, count, RENDER_CPUS_MASTER, order[i]);
		}
		for (uint32_t i = 0; i < DP_ORDER; i++) {
			split[order[i]] += _mesh_run(_points, count, RENDER_CPUS_SPLIT, order[i]);
		}
		alone[0] += rep[0];
		alone[1] += rep[1];
		wins += (rep[1] < rep[0]) ? 1 : 0;
		own += 2 * _own_run(count);
	}

	record[DP_S_POINTS] = count;
	record[DP_S_ALONE] = alone[0];
	record[DP_S_ALONE + 1] = alone[1];
	record[DP_S_SPLIT] = split[0];
	record[DP_S_SPLIT + 1] = split[1];
	record[DP_S_WINS] = wins;
	record[DP_S_OWN] = own;
}

static void
_grid_make(fix16_vec3_t *points, int32_t spread)
{
	for (uint32_t i = 0; i < DP_POINTS; i++) {
		const int32_t column = (int32_t)(i % DP_COLUMNS) - (DP_COLUMNS / 2);
		const int32_t row = (int32_t)(i / DP_COLUMNS) - (DP_ROWS / 2);

		// A fraction of their own each, so the products' low bits count
		points[i].x = fix16_int32_from(column * spread) + (fix16_t)(i * 77);
		points[i].y = fix16_int32_from(row * spread) + (fix16_t)(i * 31);
		points[i].z = fix16_int32_from((int32_t)(i % 8) * spread) - (fix16_t)(i * 13);
	}
}

static unsigned long
_us(uint32_t ticks)
{
	return cpu_perf_ticks_us(ticks / (2 * DP_REPS), _clock_div, cpu_perf_clock_get());
}

static void
_page_show(void)
{
	dbgio_printf("\x1b[2J" ROW_AT TITLE, 2UL);
	dbgio_printf(ROW_AT "render_mesh_xform, us a mesh", 4UL);
	dbgio_printf(ROW_AT "        one CPU     both CPUs   DSP dsp", 6UL);
	dbgio_printf(ROW_AT "points  sh2   dsp   sh2   dsp  own wins", 7UL);
	for (uint32_t s = 0; s < DP_SIZES; s++) {
		const volatile uint32_t * const r = &RECORD[DP_W_SIZES + (s * DP_SIZE_WORDS)];

		dbgio_printf(ROW_AT "%5lu %5lu %5lu %5lu %5lu %4lu %lu/%lu", (unsigned long)(8 + s),
		    (unsigned long)r[DP_S_POINTS], _us(r[DP_S_ALONE]), _us(r[DP_S_ALONE + 1]), _us(r[DP_S_SPLIT]),
		    _us(r[DP_S_SPLIT + 1]), _us(r[DP_S_OWN]), (unsigned long)r[DP_S_WINS], (unsigned long)DP_REPS);
	}
	dbgio_printf(ROW_AT "the same points: %lu of %lu", 18UL, (unsigned long)RECORD[DP_W_EQUAL],
	    (unsigned long)DP_COMPARED);
	dbgio_printf(ROW_AT "meshes the DSP did: %lu", 19UL, (unsigned long)RECORD[DP_W_MESHES]);
	dbgio_printf(ROW_AT "complete!", 22UL);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_VRAM, RGB1555(1, 0, 0, 0));
	// libmic3d's commands are never drawn: the sprite layer stays off
	vdp2_sprite_priority_set(0, 0);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_perf_init();

	dbgio_printf("\x1b[2J" ROW_AT TITLE, 2UL);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	render_perspective_set(FOV_ANGLE);
	render_near_level_set(NEAR_LEVEL);
	render_far_level_set(FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SORT_LIST_COUNT);

	const camera_t camera = {
		.position = { .x = FIX16(0), .y = fix16_int32_from(CAMERA_Y), .z = fix16_int32_from(CAMERA_Z) },
		.target = { .x = FIX16(0), .y = FIX16(0), .z = FIX16(0) },
		.up = { .x = FIX16(0), .y = FIX16(-1), .z = FIX16(0) }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);

	fix16_mat43_identity(&_world);
	fix16_mat33_y_rotate(&_world.rotation, DEG2ANGLE(MESH_TURN), &_world.rotation);
	_own_matrix = _world;
	_grid_make(_points, DP_SPREAD);
	_grid_make(_points_wide, DP_SPREAD_WIDE);

	// One face, the grid's first: the faces take the same both ways
	_polygon.flags.plane_type = PLANE_TYPE_DOUBLE;
	_polygon.indices.p[0] = 0;
	_polygon.indices.p[1] = 1;
	_polygon.indices.p[2] = 3;
	_polygon.indices.p[3] = 2;
	_attribute.control.raw = FACE_CTRL;
	_attribute.draw_mode.raw = FACE_PMOD;
	_attribute.palette_data.base_color = RGB1555(1, 31, 31, 31);

	// Every size on the DSP, those it doesn't pay for too
	render_points_dsp_min_set(1);
	(void)render_points_dsp_count_get();

	uint32_t equal = 0;

	for (uint32_t s = 0; s < DP_SIZES; s++) {
		for (uint32_t c = 0; c < 2; c++) {
			const render_cpus_t cpus = (c == 0) ? RENDER_CPUS_MASTER : RENDER_CPUS_SPLIT;

			equal += _equal(_points, _sizes[s], cpus) ? 1 : 0;
			equal += _equal(_points_wide, _sizes[s], cpus) ? 1 : 0;
		}
		_size_run(s);
	}

	RECORD[DP_W_VERSION] = DP_VERSION;
	RECORD[DP_W_EQUAL] = equal;
	RECORD[DP_W_MESHES] = render_points_dsp_count_get();
	const cpu_perf_clock_t clock = cpu_perf_clock_get();

	RECORD[DP_W_CLOCK] = clock;
	RECORD[DP_W_MAGIC] = DP_MAGIC;
	RECORD[DP_W_DONE] = DP_DONE;

	_page_show();
	printf("dsp_points: done\n");

	while (true) {
	}
}
