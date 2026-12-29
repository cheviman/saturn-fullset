/**
 *    Name:         runs.c
 *    Description:  The test disc of a run of the program's commands at one depth (#1145): render_cmdts_take and
 *                  render_cmdts_insert with two faces, one in the last sort list and one in the nearest, with no mesh,
 *                  and in a portal. runs.h has the scene and the cases; runs.py checks the list and the frame.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <cpu/perf.h>
#include <janus.h>
#include <mic3d.h>
#include "runs.h"

// The back screen's colour word, the last word of bank B1, as main.c's.
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)
// libmic3d's polygons are RGB pixels, whose priority is sprite register 0's.
#define SPRITE_PRIORITY	6

#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(2, RUNS_RECORD_OFFSET - 0x40000))

// A polygon of one colour: RGB, end codes off, transparent dots drawn (VDP1 User's Manual ST-013-R3, 6.3).
#define PLAIN_PMOD	0x00C0
// A face's control word: the link assigned, the command a polygon.
#define FACE_CTRL	0x1004

#define VERTEX_COUNT	4
// The near and far faces.
#define FACE_COUNT	2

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

static sort_list_t _sort_lists[RUNS_SORT_LISTS];

static fix16_vec3_t _points[FACE_COUNT][VERTEX_COUNT];
static polygon_t _polygons[FACE_COUNT];
static attribute_t _attributes[FACE_COUNT];
static mesh_t _faces[FACE_COUNT];
static fix16_mat43_t _world;

// Each run's commands.
static vdp1_cmdt_t _back[RUNS_BACK_COUNT];
static vdp1_cmdt_t _figure[RUNS_FIGURE_COUNT];
static vdp1_cmdt_t _hud[RUNS_HUD_COUNT];

#if (MIC3D_RUNS_CASE == RUNS_CASE_PORTAL)
static fix16_vec3_t _opening[VERTEX_COUNT];
#endif

#if (MIC3D_RUNS_CASE == RUNS_CASE_ALONE)
static vdp1_cmdt_t _cost[RUNS_COST_COUNT];
#endif

static void _rect_make(vdp1_cmdt_t *cmdt, const int32_t *row);
static void _face_make(uint32_t face, int32_t half_x, int32_t half_y, int32_t depth, uint16_t color);
static void _hud_take(void);
static void _frame_draw(void);
static void _frame_end(void);

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	const rgb1555_t back_color = { .raw = 0x8000 };
	vdp2_scrn_back_color_set(BACK_VRAM, back_color);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	RECORD[RUNS_W_DONE] = 0;

	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	env.erase_color.raw = 0;
	vdp1_env_set(&env);

	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	// One drawing a list (#890).
	vdp1_sync_interval_set(-1);

	render_perspective_set(DEG2ANGLE(90.0f));
	render_near_level_set(7);
	render_far_level_set(1);
	render_sort_depth_set(_sort_lists, RUNS_SORT_LISTS);
	render_cull_set(RENDER_CULL_ALL);

	const camera_t camera = {
		.position = { .x = 0, .y = 0, .z = 0 },
		.target = { .x = 0, .y = 0, .z = FIX16(-16.0f) },
		.up = { .x = 0, .y = FIX16(-1.0f), .z = 0 }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);
	fix16_mat43_identity(&_world);

	_face_make(0, RUNS_FAR_X, RUNS_FAR_Y, RUNS_FAR_DEPTH, RUNS_FAR_COLOR);
	_face_make(1, RUNS_NEAR_X, RUNS_NEAR_Y, RUNS_NEAR_DEPTH, RUNS_NEAR_COLOR);

	for (uint32_t i = 0; i < RUNS_BACK_COUNT; i++) {
		_rect_make(&_back[i], &scene_back[i * RUNS_RECT_FIELDS]);
	}
	for (uint32_t i = 0; i < RUNS_FIGURE_COUNT; i++) {
		_rect_make(&_figure[i], &scene_figure[i * RUNS_RECT_FIELDS]);
	}
	for (uint32_t i = 0; i < RUNS_HUD_COUNT; i++) {
		_rect_make(&_hud[i], &scene_hud[i * RUNS_RECT_FIELDS]);
	}

#if (MIC3D_RUNS_CASE == RUNS_CASE_PORTAL)
	// At 0.75 units, past the near plane and before the near face: RUNS_PORTAL_X dots are x * 0.75 / 160 units.
	for (uint32_t i = 0; i < VERTEX_COUNT; i++) {
		_opening[i].x = (((i == 0) || (i == 3)) ? -RUNS_PORTAL_X : RUNS_PORTAL_X) *
		    (FIX16(0.75f) / RUNS_VIEW_DISTANCE);
		_opening[i].y = ((i < 2) ? -RUNS_PORTAL_Y : RUNS_PORTAL_Y) * (FIX16(0.75f) / RUNS_VIEW_DISTANCE);
		_opening[i].z = -FIX16(0.75f);
	}
#endif

#if (MIC3D_RUNS_CASE == RUNS_CASE_ALONE)
	for (uint32_t i = 0; i < RUNS_COST_COUNT; i++) {
		_rect_make(&_cost[i], &scene_back[0]);
	}

	cpu_perf_t perf;

	// A frame before, so that no timed one is the first
	render_cmdts_insert(_cost, 1, -fix16_int32_from(RUNS_FIGURE_DEPTH));
	_frame_end();

	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	for (uint32_t i = 0; i < RUNS_COST_COUNT; i++) {
		render_cmdt_nocheck_insert(&_cost[i], -fix16_int32_from(RUNS_FIGURE_DEPTH));
	}
	cpu_perf_stop(&perf);
	RECORD[RUNS_W_SINGLE_TICKS] = cpu_perf_ticks_get(&perf);
	_frame_end();

	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	render_cmdts_insert(_cost, RUNS_COST_COUNT, -fix16_int32_from(RUNS_FIGURE_DEPTH));
	cpu_perf_stop(&perf);
	RECORD[RUNS_W_INSERT_TICKS] = cpu_perf_ticks_get(&perf);
	_frame_end();

	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	vdp1_cmdt_t * const taken = render_cmdts_take(RUNS_COST_COUNT, -fix16_int32_from(RUNS_FIGURE_DEPTH));
	for (uint32_t i = 0; i < RUNS_COST_COUNT; i++) {
		taken[i] = _cost[i];
	}
	cpu_perf_stop(&perf);
	RECORD[RUNS_W_TAKE_TICKS] = cpu_perf_ticks_get(&perf);
	_frame_end();
#endif

	while (true) {
		_frame_draw();
	}
}

static void
_frame_end(void)
{
	render_end();

	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();
}

// The HUD written into tables of libmic3d's. Each is written with END and every jump bit set and a link to nowhere,
// which render_end must write over.
static void
_hud_take(void)
{
	vdp1_cmdt_t * const cmdts = render_cmdts_take(RUNS_HUD_COUNT, -fix16_int32_from(RUNS_NEAR_DEPTH));

	for (uint32_t i = 0; i < RUNS_HUD_COUNT; i++) {
		cmdts[i] = _hud[i];
		cmdts[i].cmd_ctrl |= 0xF000;
		cmdts[i].cmd_link = 0xFFFF;
	}
}

static void
_frame_draw(void)
{
	const fix16_t figure_z = -fix16_int32_from(RUNS_FIGURE_DEPTH);
	const fix16_t back_z = -fix16_int32_from(RUNS_FAR_DEPTH);

#if (MIC3D_RUNS_CASE == RUNS_CASE_ORDER)
	_hud_take();
	render_mesh_xform(&_faces[0], &_world);
	render_mesh_xform(&_faces[1], &_world);
	render_cmdts_insert(_figure, RUNS_FIGURE_COUNT, figure_z);
	render_cmdts_insert(_back, RUNS_BACK_COUNT, back_z);
#elif (MIC3D_RUNS_CASE == RUNS_CASE_CONTROL)
	render_cmdts_insert(_back, RUNS_BACK_COUNT, back_z);
	render_mesh_xform(&_faces[0], &_world);
	render_mesh_xform(&_faces[1], &_world);
	render_cmdts_insert(_figure, RUNS_FIGURE_COUNT, figure_z);
	_hud_take();
#elif (MIC3D_RUNS_CASE == RUNS_CASE_ALONE)
	_hud_take();
	render_cmdts_insert(_figure, RUNS_FIGURE_COUNT, figure_z);
	render_cmdts_insert(_back, RUNS_BACK_COUNT, back_z);
#else
	if (render_portal_enter(_opening)) {
		_hud_take();
		render_mesh_xform(&_faces[0], &_world);
		render_mesh_xform(&_faces[1], &_world);
		render_cmdts_insert(_figure, RUNS_FIGURE_COUNT, figure_z);
		render_cmdts_insert(_back, RUNS_BACK_COUNT, back_z);
	}
	render_portal_leave();
#endif

	uint32_t lists = 0;
	for (uint32_t i = 0; i < RUNS_SORT_LISTS; i++) {
		lists |= (_sort_lists[i].head != 0) << i;
	}
	RECORD[RUNS_W_LISTS] = lists;

	_frame_end();

	RECORD[RUNS_W_COMMANDS] = render_cmdt_count_get();
	RECORD[RUNS_W_DONE] = RUNS_DONE;
}

// A polygon of row's colour over the dots from its left and top to its right and bottom, both drawn.
static void
_rect_make(vdp1_cmdt_t *cmdt, const int32_t *row)
{
	cmdt->cmd_ctrl = VDP1_CMDT_POLYGON;
	cmdt->cmd_pmod = PLAIN_PMOD;
	cmdt->cmd_colr = row[4];

	for (uint32_t k = 0; k < VERTEX_COUNT; k++) {
		cmdt->cmd_vertices[k].x = row[((k == 0) || (k == 3)) ? 0 : 2];
		cmdt->cmd_vertices[k].y = row[(k < 2) ? 1 : 3];
	}
}

// A face square to the view at depth units, half_x by half_y dots each way from the middle on the screen.
static void
_face_make(uint32_t face, int32_t half_x, int32_t half_y, int32_t depth, uint16_t color)
{
	const fix16_t x = (fix16_int32_from(half_x * depth)) / RUNS_VIEW_DISTANCE;
	const fix16_t y = (fix16_int32_from(half_y * depth)) / RUNS_VIEW_DISTANCE;

	for (uint32_t k = 0; k < VERTEX_COUNT; k++) {
		_points[face][k].x = ((k == 0) || (k == 3)) ? -x : x;
		_points[face][k].y = (k < 2) ? -y : y;
		_points[face][k].z = -fix16_int32_from(depth);
		_polygons[face].indices.p[k] = k;
	}

	_polygons[face].flags.sort_type = SORT_TYPE_CENTER;
	_polygons[face].flags.plane_type = PLANE_TYPE_DOUBLE;
	_polygons[face].flags.use_texture = false;

	_attributes[face].control.raw = FACE_CTRL;
	_attributes[face].draw_mode.raw = PLAIN_PMOD;
	_attributes[face].palette_data.raw = color;

	_faces[face].points = _points[face];
	_faces[face].points_count = VERTEX_COUNT;
	_faces[face].polygons = &_polygons[face];
	_faces[face].attributes = &_attributes[face];
	_faces[face].polygons_count = 1;
	mesh_bound_make(&_faces[face]);
}
