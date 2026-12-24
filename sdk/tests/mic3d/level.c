/**
 *    Name:         level.c
 *    Description:  The test disc of libmic3d's levels of detail (#705): level.h's model, at known distances, drawn by
 *                  render_levels_xform and then by the mesh of the level it took. level.py works out from the projection
 *                  which level each distance takes, and checks the record this leaves in VDP2 VRAM; the page shows a
 *                  part of it for a console.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "level.h"

#ifdef MIC3D_LEVEL_CONTROL
#define LEVEL_TITLE "mic3d_level 0.1.0 (#705) CONTROL"
#else
#define LEVEL_TITLE "mic3d_level 0.1.0 (#705)"
#endif

// The back screen's colour word, the last word of bank B1 (main.c's BACK_VRAM).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + LEVEL_RECORD_OFFSET))

#define SPRITE_PRIORITY 6
#define SPRITE_HIDDEN 0

// An untextured polygon that calls the next command, transparent codes and end codes off, replaced (cull.c's).
#define FACE_CTRL 0x1004
#define FACE_PMOD 0x00C0

// The finest grid's: 8 squares a side.
#define SIDES_MAX 8
#define POINTS_MAX ((SIDES_MAX + 1) * (SIDES_MAX + 1))
#define FACES_MAX (SIDES_MAX * SIDES_MAX)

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

static sort_list_t _sort_lists[LEVEL_SORT_LISTS];

static fix16_vec3_t _points[LEVEL_COUNT][POINTS_MAX];
static polygon_t _polygons[LEVEL_COUNT][FACES_MAX];
static attribute_t _attributes[LEVEL_COUNT][FACES_MAX];
static mesh_t _meshes[LEVEL_COUNT];
static fix16_mat43_t _world;

static const uint16_t _sides[LEVEL_COUNT] = { LEVEL_SIDES };
static const uint16_t _dots[LEVEL_COUNT] = { LEVEL_DOTS };
static const rgb1555_t _level_colors[LEVEL_COUNT] = {
	RGB1555_INITIALIZER(1, 31, 8, 8),
	RGB1555_INITIALIZER(1, 8, 31, 8),
	RGB1555_INITIALIZER(1, 8, 8, 31)
};

static mesh_level_t _level_steps[LEVEL_COUNT];
static const mesh_levels_t _levels = {
	.levels = _level_steps,
	.count = LEVEL_COUNT,
	.margin = LEVEL_MARGIN
};

static void
_mesh_make(uint32_t l)
{
	const uint32_t sides = _sides[l];

	mesh_t * const mesh = &_meshes[l];
	uint32_t f;
	f = 0;

	for (uint32_t row = 0; row <= sides; row++) {
		for (uint32_t column = 0; column <= sides; column++) {
			fix16_vec3_t * const point = &_points[l][(row * (sides + 1)) + column];

			// A whole number of steps to the last point, which is the grid's side exactly in every level
			point->x = fix16_int32_from(-LEVEL_HALF) + (fix16_t)((fix16_int32_from(2 * LEVEL_HALF) / (int32_t)sides) * column);
			point->y = fix16_int32_from(-LEVEL_HALF) + (fix16_t)((fix16_int32_from(2 * LEVEL_HALF) / (int32_t)sides) * row);
			point->z = 0;

			if ((row == sides) || (column == sides)) {
				continue;
			}

			polygon_t * const polygon = &_polygons[l][f];
			const uint32_t corner = (row * (sides + 1)) + column;

			polygon->flags.sort_type = SORT_TYPE_CENTER;
			polygon->flags.plane_type = PLANE_TYPE_DOUBLE;
			polygon->flags.use_texture = false;
			polygon->indices.p0 = corner;
			polygon->indices.p1 = corner + 1;
			polygon->indices.p2 = corner + sides + 2;
			polygon->indices.p3 = corner + sides + 1;
			_attributes[l][f].control.raw = FACE_CTRL;
			_attributes[l][f].draw_mode.raw = FACE_PMOD;
			// A shade a face, so that each square is seen
			_attributes[l][f].palette_data.raw = _level_colors[l].raw - (((row + column) & 1) * RGB1555(0, 6, 6, 6).raw);
			f++;
		}
	}

	mesh->points = _points[l];
	mesh->points_count = (sides + 1) * (sides + 1);
	mesh->polygons = _polygons[l];
	mesh->attributes = _attributes[l];
	mesh->polygons_count = f;
	mesh_bound_make(mesh);
}

static uint32_t
_word_hash(uint32_t h, uint32_t word)
{
	for (int32_t shift = 24; shift >= 0; shift -= 8) {
		h ^= (word >> shift) & 0xFF;
		h *= LEVEL_FNV_PRIME;
	}

	return h;
}

static uint32_t
_list_hash(uint32_t commands)
{
	const volatile uint32_t * const src = (const volatile uint32_t *)VDP1_VRAM(0);
	const uint32_t first = LEVEL_FIXED_TABLES * LEVEL_CMDT_WORDS;

	uint32_t h;
	h = _word_hash(LEVEL_FNV_OFFSET, src[LEVEL_SUBR_TABLE * LEVEL_CMDT_WORDS]);

	for (uint32_t w = 0; w < (commands * LEVEL_CMDT_WORDS); w++) {
		h = _word_hash(h, src[first + w]);
	}

	return h;
}

static uint32_t
_frame_end(void)
{
	render_end();
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();

	return _list_hash(render_cmdt_count_get());
}

// The model's matrix and the camera of a frame.
static void
_frame_place(uint32_t pass, uint32_t step)
{
	fix16_t distance;
	distance = fix16_int32_from(LEVEL_NEAR + (step * LEVEL_STRIDE));

	fix16_mat43_identity(&_world);

	if (pass == 1) {
		fix16_mat33_t turned;

		_world.rotation.row[0].x = fix16_int32_from(LEVEL_SCALE);
		_world.rotation.row[1].y = fix16_int32_from(LEVEL_SCALE);
		_world.rotation.row[2].z = fix16_int32_from(LEVEL_SCALE);
		fix16_mat33_y_rotate(&_world.rotation, DEG2ANGLE(30.0f), &turned);
		_world.rotation = turned;
	}

	if (pass == 2) {
		camera_type_set(CAMERA_TYPE_ORTHOGRAPHIC);
		render_orthographic_set(fix16_int32_from(LEVEL_ORTHO_FIRST + (step * LEVEL_ORTHO_STRIDE)));
		distance = fix16_int32_from(LEVEL_NEAR);
	} else {
		camera_type_set(CAMERA_TYPE_PERSPECTIVE);
	}

	_world.translation.z = -distance;
}

void
user_init(void)
{
#ifdef MIC3D_LEVEL_HIRES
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
#ifdef MIC3D_LEVEL_HIRES
	env.bpp = VDP1_ENV_BPP_8;
#endif
	vdp1_env_set(&env);
	// Each list is hashed in VDP1 VRAM before the next one goes there.
	vdp1_sync_interval_set(-1);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t w = 0; w < (LEVEL_W_ROWS + (LEVEL_FRAMES * LEVEL_ROW_WORDS)); w++) {
		RECORD[w] = 0;
	}

	uint16_t width;
	uint16_t height;

	vdp2_tvmd_display_res_get(&width, &height);
	RECORD[LEVEL_W_WIDTH] = width;

	mic3d_init(&_workarea);
	render_perspective_set(DEG2ANGLE((float)LEVEL_FOV_DEGREES));
	render_far_level_set(LEVEL_FAR);
	render_sort_depth_set(_sort_lists, LEVEL_SORT_LISTS);

	for (uint32_t l = 0; l < LEVEL_COUNT; l++) {
		_mesh_make(l);
#ifdef MIC3D_LEVEL_HIRES
		// The colour RAM's code in an 8-bit frame buffer: libmic3d takes no RGB there
		for (uint32_t f = 0; f < _meshes[l].polygons_count; f++) {
			_attributes[l][f].palette_data.raw = 0x10 + (l * 2) + (f & 1);
		}
#endif
		_level_steps[l].mesh = &_meshes[l];
		_level_steps[l].dots = _dots[l];
	}

	uint8_t level;
	level = 0;

	const render_mesh_stats_t * const stats = render_mesh_stats_get();

	for (uint32_t frame = 0; frame < LEVEL_FRAMES; frame++) {
		const uint32_t pass = frame / (LEVEL_STEPS * 2);
		const uint32_t at = frame % (LEVEL_STEPS * 2);
		volatile uint32_t * const row = &RECORD[LEVEL_W_ROWS + (frame * LEVEL_ROW_WORDS)];

		_frame_place(pass, (at < LEVEL_STEPS) ? at : ((LEVEL_STEPS * 2) - 1 - at));

#ifdef MIC3D_LEVEL_CONTROL
		// No margin: the level is the distance's alone, the same going and coming back.
		const mesh_t * const mesh = render_levels_pick(&_levels, &_world, NULL);

		for (level = 0; (level < LEVEL_COUNT) && (mesh != &_meshes[level]); level++) {
		}
		if (mesh != NULL) {
			render_mesh_xform(mesh, &_world);
		}
#else
		render_levels_xform(&_levels, &_world, &level);
#endif
		row[2] = _frame_end();
		row[0] = level;
		row[1] = render_cmdt_count_get();
		RECORD[LEVEL_W_POINTS] += stats->points;

		if (level < LEVEL_COUNT) {
			render_mesh_xform(&_meshes[level], &_world);
		}
		row[3] = _frame_end();

		render_mesh_xform(&_meshes[0], &_world);
		(void)_frame_end();
		RECORD[LEVEL_W_POINTS_FINEST] += stats->points;

		RECORD[LEVEL_W_FRAMES]++;
	}

	RECORD[LEVEL_W_DONE] = LEVEL_DONE;

	vdp2_sprite_priority_set(0, SPRITE_HIDDEN);
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H" LEVEL_TITLE);
	dbgio_printf("\x1b[3;1Hframes: %lu", (unsigned long)RECORD[LEVEL_W_FRAMES]);
	dbgio_printf("\x1b[4;1Hpoints: %lu, the finest alone %lu", (unsigned long)RECORD[LEVEL_W_POINTS],
	    (unsigned long)RECORD[LEVEL_W_POINTS_FINEST]);
	// Where each pass changes level, its step and the level it takes
	for (uint32_t frame = 1, line = 6; (frame < LEVEL_FRAMES) && (line < 26); frame++) {
		const uint32_t now = RECORD[LEVEL_W_ROWS + (frame * LEVEL_ROW_WORDS)];

		if (now != RECORD[LEVEL_W_ROWS + ((frame - 1) * LEVEL_ROW_WORDS)]) {
			dbgio_printf("\x1b[%lu;1Hframe %3lu: level %lu, %lu commands", (unsigned long)line, (unsigned long)frame,
			    (unsigned long)now, (unsigned long)RECORD[LEVEL_W_ROWS + (frame * LEVEL_ROW_WORDS) + 1]);
			line++;
		}
	}
	dbgio_printf("\x1b[27;1Hcomplete!");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}
