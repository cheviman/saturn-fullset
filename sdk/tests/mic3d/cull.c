/**
 *    Name:         cull.c
 *    Description:  The test disc of libmic3d's cull of a whole mesh (#870): cull.h's steps, each drawn without the cull
 *                  (RENDER_CULL_NONE) and with it, whose command lists in VDP1 VRAM must be the same, with the counts
 *                  of what it left out. cull.py runs it and checks the record it leaves in VDP2 VRAM; the page shows
 *                  the same for a console.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "cull.h"

#ifndef MIC3D_CULL_MODE
#define MIC3D_CULL_MODE CULL_MODE_NORMAL
#endif

#if defined(MIC3D_CULL_CONTROL)
#define CULL_TITLE "mic3d_cull 0.1.0 (#870) CONTROL: small spheres"
#elif defined(MIC3D_CULL_UNSTRETCHED)
#define CULL_TITLE "mic3d_cull 0.1.0 (#870) CONTROL: unstretched"
#else
#define CULL_TITLE "mic3d_cull 0.1.0 (#870)"
#endif

// The back screen's colour word, the last word of bank B1 (main.c's BACK_VRAM).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + CULL_RECORD_OFFSET))

// main.c's: above the back screen, the only other layer until the page.
#define SPRITE_PRIORITY 6
#define SPRITE_HIDDEN 0

// An untextured polygon that calls the next command, transparent codes and end codes off, replaced, in a colour bank
// code: what every frame buffer draws (main.c's faces).
#define FACE_CTRL 0x1004
#define FACE_PMOD 0x00C0
#define FACE_COLOR 0x0010

// How far a step's places go: a mesh's middle up to this many quarters of the view's half width out at its depth, and
// a depth of up to this many quarters of the far plane's, from as far behind the eye as CULL_BEHIND units.
#define PLACE_SIDE_QUARTERS 7
#define PLACE_DEPTH_QUARTERS 5
#define CULL_BEHIND 60

// The view distance in units at 90 degrees, half of 352: the scale the depths are drawn at random in.
#define VIEW_UNITS 176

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

static sort_list_t _sort_lists[CULL_SORT_LISTS];

static fix16_vec3_t _points[CULL_MESHES][CULL_POINTS];
static polygon_t _polygons[CULL_FACES];
static attribute_t _attributes[CULL_FACES];
static mesh_t _meshes[CULL_MESHES];
static fix16_mat43_t _worlds[CULL_MESHES];

static uint32_t _random_state = CULL_SEED;

static uint32_t
_random(void)
{
	uint32_t x = _random_state;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	_random_state = x;

	return x;
}

// A fix16 from least to most, in fix16: 256 steps of a unit are enough, and the product fits 32 bits.
static fix16_t
_random_fix16(int32_t least, int32_t most)
{
	const uint32_t span = (uint32_t)(most - least) >> 8;

	return least + (fix16_t)((uint32_t)(((uint64_t)_random() * span) >> 32) << 8);
}

static fix16_t
_units(int32_t units)
{
	return fix16_int32_from(units);
}

// A mesh's points at random, and its sphere, which must hold them all: tested in whole numbers, apart from
// mesh_bound_make's own arithmetic.
static void
_mesh_fill(uint32_t m)
{
	fix16_vec3_t extent;
	fix16_vec3_t middle;

	extent.x = _random_fix16(_units(1), _units(CULL_EXTENT_MAX));
	extent.y = _random_fix16(_units(1), _units(CULL_EXTENT_MAX));
	extent.z = _random_fix16(_units(1), _units(CULL_EXTENT_MAX));
	middle.x = _random_fix16(_units(-CULL_OFFSET_MAX), _units(CULL_OFFSET_MAX));
	middle.y = _random_fix16(_units(-CULL_OFFSET_MAX), _units(CULL_OFFSET_MAX));
	middle.z = _random_fix16(_units(-CULL_OFFSET_MAX), _units(CULL_OFFSET_MAX));

	for (uint32_t i = 0; i < CULL_POINTS; i++) {
		_points[m][i].x = middle.x + _random_fix16(-extent.x, extent.x);
		_points[m][i].y = middle.y + _random_fix16(-extent.y, extent.y);
		_points[m][i].z = middle.z + _random_fix16(-extent.z, extent.z);
	}

	mesh_bound_make(&_meshes[m]);

	const mesh_bound_t * const bound = &_meshes[m].bound;
	const uint64_t reach = (uint64_t)bound->radius * (uint32_t)bound->radius;

	for (uint32_t i = 0; i < CULL_POINTS; i++) {
		const int64_t x = (int64_t)_points[m][i].x - bound->center.x;
		const int64_t y = (int64_t)_points[m][i].y - bound->center.y;
		const int64_t z = (int64_t)_points[m][i].z - bound->center.z;

		if ((uint64_t)((x * x) + (y * y) + (z * z)) > reach) {
			RECORD[CULL_W_BOUND_WRONG]++;
			break;
		}
	}

#ifdef MIC3D_CULL_CONTROL
	_meshes[m].bound.radius = (_meshes[m].bound.radius / 8) * CULL_CONTROL_EIGHTHS;
#endif
}

// A mesh's matrix: a rotation, after a scale, a stretch along two axes or a shear, by the step's kind, and its place in
// the view, turned back through the camera's rotation, which is all the camera has.
static void
_world_fill(uint32_t m, uint32_t kind, const fix16_mat33_t *camera, uint32_t far_level, bool orthographic,
    fix16_t ortho_scale)
{
	fix16_mat33_t shape;
	fix16_mat33_t turned;
	fix16_mat33_t back;
	fix16_vec3_t view;

	fix16_mat33_identity(&shape);
	switch (kind) {
	case 1: {
		const fix16_t scale = _random_fix16(FIX16(0.25), FIX16(4.0));

		shape.row[0].x = scale;
		shape.row[1].y = scale;
		shape.row[2].z = scale;
		break;
	}
	case 2:
		shape.row[0].x = _random_fix16(FIX16(0.5), FIX16(4.0));
		shape.row[1].y = _random_fix16(FIX16(0.5), FIX16(4.0));
		break;
	case 3:
		shape.row[0].y = _random_fix16(FIX16(-2.0), FIX16(2.0));
		shape.row[1].z = _random_fix16(FIX16(-2.0), FIX16(2.0));
		break;
	default:
		break;
	}

	fix16_mat33_x_rotate(&shape, (angle_t)_random(), &turned);
	fix16_mat33_y_rotate(&turned, (angle_t)_random(), &shape);
	fix16_mat33_z_rotate(&shape, (angle_t)_random(), &turned);
	_worlds[m].rotation = turned;

	const fix16_t far = _units(VIEW_UNITS << far_level);
	const fix16_t depth = _random_fix16(_units(-CULL_BEHIND), (far / 4) * PLACE_DEPTH_QUARTERS);
	const fix16_t across = orthographic ? (ortho_scale / 2) : ((depth < 0) ? -depth : depth);
	const fix16_t side = ((across / 4) * PLACE_SIDE_QUARTERS) + _units(CULL_EXTENT_MAX);

	view.x = _random_fix16(-side, side);
	view.y = _random_fix16(-side, side);
	view.z = -depth;

	fix16_mat33_transpose(camera, &back);
	fix16_mat33_vec3_mul(&back, &view, &_worlds[m].translation);
}

static uint32_t
_word_hash(uint32_t h, uint32_t word)
{
	for (int32_t shift = 24; shift >= 0; shift -= 8) {
		h ^= (word >> shift) & 0xFF;
		h *= CULL_FNV_PRIME;
	}

	return h;
}

static uint32_t
_list_hash(uint32_t commands)
{
	const volatile uint32_t * const src = (const volatile uint32_t *)VDP1_VRAM(0);
	const uint32_t first = CULL_FIXED_TABLES * CULL_CMDT_WORDS;

	uint32_t h = _word_hash(CULL_FNV_OFFSET, src[CULL_SUBR_TABLE * CULL_CMDT_WORDS]);

	for (uint32_t w = 0; w < (commands * CULL_CMDT_WORDS); w++) {
		h = _word_hash(h, src[first + w]);
	}

	return h;
}

static uint32_t
_frame_draw(render_cull_t culls)
{
	render_cull_set(culls);

	for (uint32_t m = 0; m < CULL_MESHES; m++) {
		render_mesh_xform(&_meshes[m], &_worlds[m]);
	}
	render_end();

	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();

	return _list_hash(render_cmdt_count_get());
}

void
user_init(void)
{
#if MIC3D_CULL_MODE == CULL_MODE_INTERLACE
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_DOUBLE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
#elif MIC3D_CULL_MODE == CULL_MODE_HIRES
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_HIRESO_A, VDP2_TVMD_VERT_224);
#else
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
#endif
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp1_env_t env;
	vdp1_env_default_init(&env);
#if MIC3D_CULL_MODE == CULL_MODE_HIRES
	env.bpp = VDP1_ENV_BPP_8;
#endif
	vdp1_env_set(&env);
#if MIC3D_CULL_MODE != CULL_MODE_INTERLACE
	// The frame buffers change when the list is drawn: these lists take more than a field. Double-density interlace
	// needs one every field (clear_rows.c), so its lists are cut short, which doesn't change them.
	vdp1_sync_interval_set(-1);
#endif
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t w = 0; w < CULL_RECORD_WORDS; w++) {
		RECORD[w] = 0;
	}
	RECORD[CULL_W_FIRST] = CULL_STEPS;

	mic3d_init(&_workarea);

	for (uint32_t f = 0; f < CULL_FACES; f++) {
		_polygons[f].flags.sort_type = SORT_TYPE_CENTER;
		_polygons[f].flags.plane_type = PLANE_TYPE_DOUBLE;
		_polygons[f].flags.use_texture = false;
		for (uint32_t k = 0; k < 4; k++) {
			_polygons[f].indices.p[k] = (f + (k * k) + k) % CULL_POINTS;
		}
		_attributes[f].control.raw = FACE_CTRL;
		_attributes[f].draw_mode.raw = FACE_PMOD;
		_attributes[f].palette_data.raw = FACE_COLOR + f;
	}
	for (uint32_t m = 0; m < CULL_MESHES; m++) {
		_meshes[m].points = _points[m];
		_meshes[m].points_count = CULL_POINTS;
		_meshes[m].polygons = _polygons;
		_meshes[m].attributes = _attributes;
		_meshes[m].polygons_count = CULL_FACES;
	}

	for (uint32_t step = 0; step < CULL_STEPS; step++) {
		const bool orthographic = ((_random() & 3) == 0);
		const uint32_t far_level = _random() % 3;
		const fix16_t ortho_scale = _random_fix16(_units(50), _units(400));
		fix16_mat43_t * const camera = camera_matrix_get();

		fix16_mat43_identity(camera);
		fix16_mat33_y_rotate(&camera->rotation, (angle_t)_random(), &camera->rotation);

		camera_type_set(orthographic ? CAMERA_TYPE_ORTHOGRAPHIC : CAMERA_TYPE_PERSPECTIVE);
		render_perspective_set((angle_t)(DEG2ANGLE(40.0f) + (_random() % DEG2ANGLE(70.0f))));
		render_orthographic_set(ortho_scale);
		render_near_level_set(_random() % 8);
		render_far_level_set(far_level);
		render_sort_depth_set(_sort_lists, CULL_SORT_LISTS);
		// The near plane moved after the sort lists were worked out from the last one: both tell a point then.
		if ((_random() & 7) == 0) {
			render_near_level_set(_random() % 8);
		}

		for (uint32_t m = 0; m < CULL_MESHES; m++) {
			_mesh_fill(m);
			_world_fill(m, step % CULL_KINDS, &camera->rotation, far_level, orthographic, ortho_scale);
		}

		const uint32_t whole = _frame_draw(RENDER_CULL_NONE);

		RECORD[CULL_W_COMMANDS] += render_cmdt_count_get();
		RECORD[CULL_W_CULLED_NONE] += render_mesh_stats_get()->frustum;
		RECORD[CULL_W_POINTS_NONE] += render_mesh_stats_get()->points;

		const uint32_t culled = _frame_draw(RENDER_CULL_FRUSTUM);
		const render_mesh_stats_t * const stats = render_mesh_stats_get();

		RECORD[CULL_W_MESHES] += stats->meshes;
		RECORD[CULL_W_CULLED] += stats->frustum;
		RECORD[CULL_W_POINTS] += stats->points;
		RECORD[CULL_W_KIND_CULLED + (step % CULL_KINDS)] += stats->frustum;

		if (whole != culled) {
			RECORD[CULL_W_DIFFERENT]++;
			if (RECORD[CULL_W_FIRST] == CULL_STEPS) {
				RECORD[CULL_W_FIRST] = step;
			}
		}
		RECORD[CULL_W_STEPS]++;
	}

	RECORD[CULL_W_DONE] = CULL_DONE;

	vdp2_sprite_priority_set(0, SPRITE_HIDDEN);
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H" CULL_TITLE);
	dbgio_printf("\x1b[3;1Hsteps:      %lu", (unsigned long)RECORD[CULL_W_STEPS]);
	dbgio_printf("\x1b[4;1Hdifferent:  %lu, first %lu", (unsigned long)RECORD[CULL_W_DIFFERENT],
	    (unsigned long)RECORD[CULL_W_FIRST]);
	dbgio_printf("\x1b[5;1Hleft out:   %lu of %lu meshes", (unsigned long)RECORD[CULL_W_CULLED],
	    (unsigned long)RECORD[CULL_W_MESHES]);
	dbgio_printf("\x1b[6;1Hpoints:     %lu of %lu", (unsigned long)RECORD[CULL_W_POINTS],
	    (unsigned long)RECORD[CULL_W_POINTS_NONE]);
	dbgio_printf("\x1b[7;1Hcommands:   %lu", (unsigned long)RECORD[CULL_W_COMMANDS]);
	dbgio_printf("\x1b[8;1Hbad bounds: %lu", (unsigned long)RECORD[CULL_W_BOUND_WRONG]);
	dbgio_printf("\x1b[27;1Hcomplete!");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}
