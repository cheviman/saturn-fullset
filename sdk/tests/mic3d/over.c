/**
 *    Name:         over.c
 *    Description:  The test disc of the program's commands over the scene and under it (#1145): render_cmdts_under_insert
 *                  and render_cmdts_over_insert with two faces, one in the last sort list and one in the nearest, with
 *                  no mesh, and in a portal. over.h has the scene and the cases; over.py checks the list and the frame.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <cpu/perf.h>
#include <janus.h>
#include <mic3d.h>
#include "over.h"

// The back screen's colour word, the last word of bank B1, as main.c's.
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)
// libmic3d's polygons are RGB pixels, whose priority is sprite register 0's.
#define SPRITE_PRIORITY	6

#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(2, OVER_RECORD_OFFSET - 0x40000))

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

static sort_list_t _sort_lists[OVER_SORT_LISTS];

static fix16_vec3_t _points[FACE_COUNT][VERTEX_COUNT];
static polygon_t _polygons[FACE_COUNT];
static attribute_t _attributes[FACE_COUNT];
static mesh_t _faces[FACE_COUNT];
static fix16_mat43_t _world;

// The background's commands, and the HUD's with a user clipping command among them, which the call leaves out.
static vdp1_cmdt_t _under[OVER_UNDER_COUNT];
static vdp1_cmdt_t _hud[OVER_HUD_COUNT + 1];

#if (MIC3D_OVER_CASE == OVER_CASE_PORTAL)
static fix16_vec3_t _opening[VERTEX_COUNT];
#endif

#if (MIC3D_OVER_CASE == OVER_CASE_ALONE)
static vdp1_cmdt_t _cost[OVER_COST_COUNT];
static vdp1_cmdt_t _copy[OVER_COST_COUNT];
#endif

static void _rect_make(vdp1_cmdt_t *cmdt, const int32_t *row);
static void _face_make(uint32_t face, int32_t half_x, int32_t half_y, int32_t depth, uint16_t color);
static void _frame_draw(void);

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
	RECORD[OVER_W_DONE] = 0;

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
	render_sort_depth_set(_sort_lists, OVER_SORT_LISTS);
	render_cull_set(RENDER_CULL_ALL);

	const camera_t camera = {
		.position = { .x = 0, .y = 0, .z = 0 },
		.target = { .x = 0, .y = 0, .z = FIX16(-16.0f) },
		.up = { .x = 0, .y = FIX16(-1.0f), .z = 0 }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);
	fix16_mat43_identity(&_world);

	_face_make(0, OVER_FAR_X, OVER_FAR_Y, OVER_FAR_DEPTH, OVER_FAR_COLOR);
	_face_make(1, OVER_NEAR_X, OVER_NEAR_Y, OVER_NEAR_DEPTH, OVER_NEAR_COLOR);

	for (uint32_t i = 0; i < OVER_UNDER_COUNT; i++) {
		_rect_make(&_under[i], &scene_under[i * OVER_RECT_FIELDS]);
	}
	for (uint32_t i = 0; i < OVER_HUD_FIRST; i++) {
		_rect_make(&_hud[i], &scene_hud[i * OVER_RECT_FIELDS]);
	}
	_hud[OVER_HUD_FIRST].cmd_ctrl = VDP1_CMDT_USER_CLIP_COORD;
	for (uint32_t i = OVER_HUD_FIRST; i < OVER_HUD_COUNT; i++) {
		_rect_make(&_hud[i + 1], &scene_hud[i * OVER_RECT_FIELDS]);
	}

#if (MIC3D_OVER_CASE == OVER_CASE_PORTAL)
	// At 0.75 units, past the near plane and before the near face: OVER_PORTAL_X dots are x * 0.75 / 160 units.
	for (uint32_t i = 0; i < VERTEX_COUNT; i++) {
		_opening[i].x = (((i == 0) || (i == 3)) ? -OVER_PORTAL_X : OVER_PORTAL_X) *
		    (FIX16(0.75f) / OVER_VIEW_DISTANCE);
		_opening[i].y = ((i < 2) ? -OVER_PORTAL_Y : OVER_PORTAL_Y) * (FIX16(0.75f) / OVER_VIEW_DISTANCE);
		_opening[i].z = -FIX16(0.75f);
	}
#endif

#if (MIC3D_OVER_CASE == OVER_CASE_ALONE)
	for (uint32_t i = 0; i < OVER_COST_COUNT; i++) {
		_rect_make(&_cost[i], &scene_under[0]);
	}

	cpu_perf_t perf;

	// The first frame's command works out the limit; the ticks are of the frame after it
	render_cmdts_over_insert(_cost, 1);
	render_end();
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();

	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	render_cmdts_over_insert(_cost, OVER_COST_COUNT);
	cpu_perf_stop(&perf);
	RECORD[OVER_W_INSERT_TICKS] = cpu_perf_ticks_get(&perf);
	render_end();
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();

	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	for (uint32_t i = 0; i < OVER_COST_COUNT; i++) {
		_copy[i] = _cost[i];
		// Or the copy, never read, is left out
		__asm__ __volatile__ ("" : : "r" (&_copy[i]) : "memory");
	}
	cpu_perf_stop(&perf);
	RECORD[OVER_W_COPY_TICKS] = cpu_perf_ticks_get(&perf);
#endif

	while (true) {
		_frame_draw();

		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}
}

static void
_frame_draw(void)
{
#if (MIC3D_OVER_CASE == OVER_CASE_CALLS)
	render_cmdts_over_insert(_hud, OVER_HUD_FIRST + 1);
	render_cmdts_over_insert(&_hud[OVER_HUD_FIRST + 1], OVER_HUD_COUNT - OVER_HUD_FIRST);
	render_mesh_xform(&_faces[0], &_world);
	render_mesh_xform(&_faces[1], &_world);
	render_cmdts_under_insert(&_under[0], 1);
	render_cmdts_under_insert(&_under[1], 1);
#elif (MIC3D_OVER_CASE == OVER_CASE_CONTROL)
	render_mesh_xform(&_faces[0], &_world);
	render_mesh_xform(&_faces[1], &_world);
	// Within a list the last inserted is drawn first, so the HUD's last goes in first and its own order is the calls':
	// only the faces differ
	for (int32_t i = OVER_HUD_COUNT; i >= 0; i--) {
		render_cmdt_nocheck_insert(&_hud[i], -fix16_int32_from(OVER_NEAR_DEPTH));
	}
	render_cmdts_under_insert(_under, OVER_UNDER_COUNT);
#elif (MIC3D_OVER_CASE == OVER_CASE_ALONE)
	render_cmdts_over_insert(_hud, OVER_HUD_COUNT + 1);
	render_cmdts_under_insert(_under, OVER_UNDER_COUNT);
#else
	if (render_portal_enter(_opening)) {
		render_cmdts_over_insert(_hud, OVER_HUD_FIRST + 1);
		render_mesh_xform(&_faces[0], &_world);
		render_cmdts_under_insert(_under, OVER_UNDER_COUNT);
		render_mesh_xform(&_faces[1], &_world);
		render_cmdts_over_insert(&_hud[OVER_HUD_FIRST + 1], OVER_HUD_COUNT - OVER_HUD_FIRST);
	}
	render_portal_leave();
#endif

	uint32_t lists = 0;
	for (uint32_t i = 0; i < OVER_SORT_LISTS; i++) {
		lists |= (_sort_lists[i].head != 0) << i;
	}
	RECORD[OVER_W_LISTS] = lists;

	render_end();

	RECORD[OVER_W_COMMANDS] = render_cmdt_count_get();
	RECORD[OVER_W_DONE] = OVER_DONE;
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
	const fix16_t x = (fix16_int32_from(half_x * depth)) / OVER_VIEW_DISTANCE;
	const fix16_t y = (fix16_int32_from(half_y * depth)) / OVER_VIEW_DISTANCE;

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
