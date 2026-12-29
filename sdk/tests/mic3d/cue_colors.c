/**
 *    Name:         cue_colors.c
 *    Description:  libmic3d's depth cue from a table of colours, test program (#1141): draws cue_colors.h's scene every
 *                  frame, one of the three ways CUE_WAY picks: render_mesh_xform on one CPU (0), split (1), or
 *                  render_meshes_xform (2); with CUE_PIECES, with a texture's pieces set, which the faces take another loop for;
 *                  and writes the slave's ticks to VDP1 VRAM. cue_colors.py checks that the
 *                  three lists are the same and each face's words. The control is this program linked with a copy of
 *                  libmic3d's shade.c with one line changed (CMakeLists.txt).
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "cue_colors.h"

#ifndef CUE_WAY
#define CUE_WAY 0
#endif

#define WAY_ALONE 0
#define WAY_SPLIT 1
#define WAY_BATCH 2

// The back screen's colour word, the last word of bank B1, as main.c's.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
// As main.c's: libmic3d's polygons are RGB pixels, whose priority is sprite register 0's.
#define SPRITE_PRIORITY 6

#define CORNERS 4
#define FACES (SCENE_MESHES * SCENE_MESH_FACES)
#define LEVELS (1 << SCENE_LEVELS_LOG2)
#define FLOORS 2
#define CUTS 2
#define CUT_FIRST (SCENE_MESHES + FLOORS)
#define MESH_COUNT (CUT_FIRST + CUTS)
#define TEXTURES (1 + CUTS)
#define TEXTURE_SIDE 8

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

static sort_list_t _sort_lists[SCENE_SORT_LIST_COUNT];
static texture_t _textures[TEXTURES];
static vdp1_gouraud_table_t _pool[SCENE_POOL_COUNT];
static fix16_vec3_t _cut_points[CUTS][CORNERS];
static fix16_vec3_t _cut_normals[CUTS][CORNERS];
static fix16_vec3_t _cut_polygon_normals[CUTS];
static polygon_t _cut_polygons[CUTS];
static attribute_t _cut_attributes[CUTS];

static rgb1555_t _table[SCENE_ROWS][LEVELS];

static fix16_vec3_t _points[FACES * CORNERS];
static fix16_vec3_t _normals[FACES * CORNERS];
static fix16_vec3_t _polygon_normals[FACES];
static polygon_t _polygons[FACES];
static attribute_t _attributes[FACES];
static fix16_vec3_t _floor_points[FLOORS][CORNERS];
static fix16_vec3_t _floor_normals[FLOORS][CORNERS];
static fix16_vec3_t _floor_polygon_normals[FLOORS];
static polygon_t _floor_polygons[FLOORS];
static attribute_t _floor_attributes[FLOORS];
static mesh_t _meshes[MESH_COUNT];
static fix16_mat43_t _world;

static void _table_make(void);
static void _meshes_make(void);
static void _cue_tables_put(void);
static void _cuts_make(void);
static void _group_draw(const uint32_t *list, uint32_t count);

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	const rgb1555_t back_color = { .raw = SCENE_BACK_COLOR };
	vdp2_scrn_back_color_set(BACK_VRAM, back_color);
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

	cpu_jobs_init();

	mic3d_init(&_workarea);

	// One drawing a list: the automatic interval would draw it again every field while the next comes (#890).
	vdp1_sync_interval_set(-1);

	render_perspective_set(SCENE_FOV_ANGLE);
	render_near_level_set(SCENE_NEAR_LEVEL);
	render_far_level_set(SCENE_FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SCENE_SORT_LIST_COUNT);
	render_guard_set(SCENE_GUARD_DOTS);

	const uint32_t texture_vram[TEXTURES] = {
		SCENE_TEXTURE_VRAM, SCENE_CUT_NEAR_TEXTURE_VRAM, SCENE_CUT_GUARD_TEXTURE_VRAM
	};

	for (uint32_t i = 0; i < TEXTURES; i++) {
		_textures[i].vram_index = TEXTURE_VRAM_INDEX(VDP1_VRAM(texture_vram[i]));
		_textures[i].size = TEXTURE_SIZE(TEXTURE_SIDE, TEXTURE_SIDE);
	}
	tlist_set(_textures, TEXTURES);
	gst_set(VDP1_VRAM(SCENE_GST_VRAM));
	light_gst_set(_pool, SCENE_POOL_COUNT, VDP1_VRAM(SCENE_POOL_VRAM));

#ifdef CUE_PIECES
	// Pieces for the textured face's texture, from a distance no face is within: none is drawn in pieces, but the
	// faces go the way of one that may be, which the table's faces take apart (render.c's _faces_cue_mixed).
	static const texture_pieces_t pieces = { .columns = 1, .rows = 1 };

	tlist_pieces_set(&pieces, 1);
	render_subdivide_set(FIX16(1.0f));
#endif

	_table_make();
	_cue_tables_put();
	_meshes_make();
	_cuts_make();

	const light_id_t light = 0;
	const fix16_vec3_t direction = { .x = 0, .y = 0, .z = FIX16(1.0f) };

	light_dir_set(light, &direction);
	light_color_set(light, RGB1555(1, 31, 31, 31));
	light_toggle(light, true);

	if (CUE_WAY != WAY_ALONE) {
		render_cpus_set(RENDER_CPUS_SPLIT);
	}

	// The meshes of each setting, floors first: the grid's meshes are 0 to SCENE_MESHES - 1, the floors after them
	const uint32_t even[] = { SCENE_MESHES, SCENE_MESHES + 1, 0, 1 };
	const uint32_t flat[] = { SCENE_MESH_FLAT_FIRST, SCENE_MESH_FLAT_FIRST + 1 };
	const uint32_t shift[] = { SCENE_MESH_SHIFT_FIRST, SCENE_MESH_SHIFT_FIRST + 1 };
	const uint32_t gouraud[] = { SCENE_MESH_GOURAUD_FIRST, SCENE_MESH_GOURAUD_FIRST + 1 };
	const uint32_t cuts[] = { CUT_FIRST, CUT_FIRST + 1 };

	while (true) {
		render_depth_cue_colors_set(&_table[0][0], LEVELS, FIX16(SCENE_EVEN_NEAR), FIX16(SCENE_EVEN_FAR));
		render_flags_set(RENDER_FLAGS_DEPTH_CUE);
		_group_draw(even, 4);
		_group_draw(cuts, CUTS);
		render_flags_set(RENDER_FLAGS_NONE);
		_group_draw(cuts, CUTS);

		render_flags_set(RENDER_FLAGS_FLAT_LIGHTING | RENDER_FLAGS_DEPTH_CUE);
		_group_draw(flat, 2);

		render_depth_cue_colors_shift_set(&_table[0][0], FIX16(SCENE_SHIFT_NEAR), SCENE_SHIFT_RANGE_LOG2,
		    SCENE_LEVELS_LOG2);
		render_flags_set(RENDER_FLAGS_DEPTH_CUE);
		_group_draw(shift, 2);

		render_depth_cue_set(VDP1_VRAM(SCENE_CUE_VRAM), SCENE_CUE_COUNT, FIX16(SCENE_CUE_NEAR),
		    FIX16(SCENE_CUE_FAR));
		_group_draw(gouraud, 2);

		render_end();

		const cpu_perf_t * const slave = render_slave_perf_get();
		const uint32_t ticks = cpu_perf_ticks_get(slave);
		volatile uint16_t * const report = (volatile uint16_t *)VDP1_VRAM(SCENE_TICKS_VRAM);

		report[0] = ticks >> 16;
		report[1] = ticks;

		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}
}

static void
_group_draw(const uint32_t *list, uint32_t count)
{
	if (CUE_WAY == WAY_BATCH) {
		render_mesh_instance_t instances[MESH_COUNT];

		for (uint32_t i = 0; i < count; i++) {
			instances[i] = (render_mesh_instance_t){ .mesh = &_meshes[list[i]], .world_matrix = &_world };
		}

		render_meshes_xform(instances, count);

		return;
	}

	for (uint32_t i = 0; i < count; i++) {
		render_mesh_xform(&_meshes[list[i]], &_world);
	}
}

static void
_table_make(void)
{
	for (uint32_t row = 0; row < SCENE_ROWS; row++) {
		for (uint32_t level = 0; level < LEVELS; level++) {
			const bool out = (level == (LEVELS - 1)) || ((row == SCENE_HOLE_ROW) && (level >= SCENE_HOLE_LEVEL));

			_table[row][level].raw = out ? 0 : (0x8000 | (row << 8) | level);
		}
	}
}

// One face's normals and indices, and its polygon and attribute
static void
_face_make(fix16_vec3_t *normals, fix16_vec3_t *polygon_normal, polygon_t *polygon,
    attribute_t *attribute, uint32_t first, uint32_t row, uint16_t color)
{
	for (uint32_t k = 0; k < CORNERS; k++) {
		normals[k] = (fix16_vec3_t){ .x = 0, .y = 0, .z = FIX16(1.0f) };
		polygon->indices.p[k] = first + k;
	}
	*polygon_normal = normals[0];

	polygon->flags.sort_type = SORT_TYPE_CENTER;
	polygon->flags.plane_type = PLANE_TYPE_DOUBLE;
	polygon->flags.use_texture = false;

	attribute->control.raw = SCENE_CTRL_POLYGON;
	attribute->draw_mode.raw = SCENE_PMOD;
	attribute->palette_data.raw = color;
	attribute->texture_slot = row;
	attribute->shading_slot = 0;
}

static void
_meshes_make(void)
{
	fix16_mat43_identity(&_world);

	for (uint32_t i = 0; i < FACES; i++) {
		const uint32_t mesh = i / SCENE_MESH_FACES;
		const uint32_t face = i % SCENE_MESH_FACES;
		const int32_t depth = SCENE_DEPTH_FIRST + (SCENE_DEPTH_STEP * i);
		const int32_t sx = SCENE_GRID_LEFT + (SCENE_GRID_DX * (i % SCENE_GRID_COLUMNS));
		const int32_t sy = SCENE_GRID_TOP + (SCENE_GRID_DY * (i / SCENE_GRID_COLUMNS));
		const int32_t dots = SCENE_SCREEN_DISTANCE;

		// The middle that projects to (sx, sy) at depth, and SCENE_HALF_DOTS dots of half side there. In 64 bits:
		// sx * depth is past fix16's 32767, and the screen's x is the world's mirrored (the eye looks down -z).
		const fix16_t x = -(((int64_t)sx * depth * 65536) / dots);
		const fix16_t y = ((int64_t)sy * depth * 65536) / dots;
		const fix16_t half = ((int64_t)SCENE_HALF_DOTS * depth * 65536) / dots;
		const fix16_t z = fix16_int32_from(-depth);

		fix16_vec3_t * const points = &_points[i * CORNERS];

		points[0] = (fix16_vec3_t){ .x = x - half, .y = y - half, .z = z };
		points[1] = (fix16_vec3_t){ .x = x + half, .y = y - half, .z = z };
		points[2] = (fix16_vec3_t){ .x = x + half, .y = y + half, .z = z };
		points[3] = (fix16_vec3_t){ .x = x - half, .y = y + half, .z = z };

		_face_make(&_normals[i * CORNERS], &_polygon_normals[i], &_polygons[i], &_attributes[i],
		    face * CORNERS, i % SCENE_GRID_ROWS_USED, SCENE_COLOR | i);

		if (i == SCENE_FACE_GOURAUD_BIT) {
			_attributes[i].draw_mode.raw |= SCENE_PMOD_GOURAUD;
		} else if (i == SCENE_FACE_PALETTE) {
			_attributes[i].palette_data.raw = 0;
		} else if (i == SCENE_FACE_TEXTURED) {
			_polygons[i].flags.use_texture = true;
			_attributes[i].control.raw = SCENE_CTRL_SPRITE;
			_attributes[i].draw_mode.raw = SCENE_PMOD_TEXTURE;
			_attributes[i].palette_data.raw = 0;
			_attributes[i].texture_slot = 0;
		}

		if (face == 0) {
			_meshes[mesh].points = points;
			_meshes[mesh].points_count = SCENE_MESH_FACES * CORNERS;
			_meshes[mesh].normals = &_normals[i * CORNERS];
			_meshes[mesh].polygons = &_polygons[i];
			_meshes[mesh].attributes = &_attributes[i];
			_meshes[mesh].polygons_count = SCENE_MESH_FACES;
			_meshes[mesh].polygon_normals = &_polygon_normals[i];
		}
	}

	const int32_t ys[FLOORS] = { SCENE_FLOOR_A_Y, SCENE_FLOOR_B_Y };
	const int32_t fars[FLOORS] = { SCENE_FLOOR_A_FAR, SCENE_FLOOR_B_FAR };
	const uint32_t rows[FLOORS] = { SCENE_FLOOR_A_ROW, SCENE_FLOOR_B_ROW };

	for (uint32_t f = 0; f < FLOORS; f++) {
		const fix16_t half = fix16_int32_from(SCENE_FLOOR_HALF);
		const fix16_t y = fix16_int32_from(ys[f]);
		const fix16_t near_z = fix16_int32_from(-SCENE_FLOOR_NEAR_Z);
		const fix16_t far_z = fix16_int32_from(-fars[f]);
		fix16_vec3_t * const points = _floor_points[f];

		points[0] = (fix16_vec3_t){ .x = -half, .y = y, .z = far_z };
		points[1] = (fix16_vec3_t){ .x = half, .y = y, .z = far_z };
		points[2] = (fix16_vec3_t){ .x = half, .y = y, .z = near_z };
		points[3] = (fix16_vec3_t){ .x = -half, .y = y, .z = near_z };

		_face_make(_floor_normals[f], &_floor_polygon_normals[f], &_floor_polygons[f], &_floor_attributes[f],
		    0, rows[f], SCENE_COLOR);
		_floor_polygons[f].flags.sort_type = SORT_TYPE_MAX;

		mesh_t * const mesh = &_meshes[SCENE_MESHES + f];

		mesh->points = points;
		mesh->points_count = CORNERS;
		mesh->normals = _floor_normals[f];
		mesh->polygons = &_floor_polygons[f];
		mesh->attributes = &_floor_attributes[f];
		mesh->polygons_count = 1;
		mesh->polygon_normals = &_floor_polygon_normals[f];
	}
}

// The two textured faces with the mesh's Gouraud, and the program's table they take, its corners' colours all apart
static void
_cuts_make(void)
{
	const fix16_t near_half = fix16_int32_from(SCENE_CUT_NEAR_HALF);
	const fix16_t near_y = fix16_int32_from(SCENE_CUT_NEAR_Y);
	const fix16_t near_z = fix16_int32_from(-SCENE_FLOOR_NEAR_Z);
	const fix16_t far_z = fix16_int32_from(-SCENE_CUT_NEAR_FAR);

	_cut_points[0][0] = (fix16_vec3_t){ .x = -near_half, .y = near_y, .z = far_z };
	_cut_points[0][1] = (fix16_vec3_t){ .x = near_half, .y = near_y, .z = far_z };
	_cut_points[0][2] = (fix16_vec3_t){ .x = near_half, .y = near_y, .z = near_z };
	_cut_points[0][3] = (fix16_vec3_t){ .x = -near_half, .y = near_y, .z = near_z };

	// As _meshes_make's: the screen's x is the world's mirrored
	const int32_t depth = SCENE_CUT_GUARD_DEPTH;
	const fix16_t left = -(((int64_t)SCENE_CUT_GUARD_LEFT * depth * 65536) / SCENE_SCREEN_DISTANCE);
	const fix16_t right = -(((int64_t)SCENE_CUT_GUARD_RIGHT * depth * 65536) / SCENE_SCREEN_DISTANCE);
	const fix16_t top = ((int64_t)SCENE_CUT_GUARD_TOP * depth * 65536) / SCENE_SCREEN_DISTANCE;
	const fix16_t bottom = ((int64_t)SCENE_CUT_GUARD_BOTTOM * depth * 65536) / SCENE_SCREEN_DISTANCE;
	const fix16_t z = fix16_int32_from(-depth);

	_cut_points[1][0] = (fix16_vec3_t){ .x = left, .y = top, .z = z };
	_cut_points[1][1] = (fix16_vec3_t){ .x = right, .y = top, .z = z };
	_cut_points[1][2] = (fix16_vec3_t){ .x = right, .y = bottom, .z = z };
	_cut_points[1][3] = (fix16_vec3_t){ .x = left, .y = bottom, .z = z };

	for (uint32_t f = 0; f < CUTS; f++) {
		_face_make(_cut_normals[f], &_cut_polygon_normals[f], &_cut_polygons[f], &_cut_attributes[f], 0, 1 + f, 0);
		_cut_polygons[f].flags.use_texture = true;
		_cut_attributes[f].control.raw = SCENE_CTRL_SPRITE;
		_cut_attributes[f].draw_mode.raw = SCENE_PMOD_TEXTURE | SCENE_PMOD_GOURAUD;

		mesh_t * const mesh = &_meshes[CUT_FIRST + f];

		mesh->points = _cut_points[f];
		mesh->points_count = CORNERS;
		mesh->normals = _cut_normals[f];
		mesh->polygons = &_cut_polygons[f];
		mesh->attributes = &_cut_attributes[f];
		mesh->polygons_count = 1;
		mesh->polygon_normals = &_cut_polygon_normals[f];
	}

	volatile uint16_t * const table = (volatile uint16_t *)VDP1_VRAM(SCENE_GST_VRAM);

	table[0] = 0x801F;
	table[1] = 0x83E0;
	table[2] = 0xFC00;
	table[3] = 0xFFFF;
}

// The Gouraud cue's tables, a word at a time: table k's entries are 0x8000 | k
static void
_cue_tables_put(void)
{
	volatile uint16_t * const tables = (volatile uint16_t *)VDP1_VRAM(SCENE_CUE_VRAM);

	for (uint32_t k = 0; k < (SCENE_CUE_COUNT * CORNERS); k++) {
		tables[k] = 0x8000 | (k / CORNERS);
	}
}
