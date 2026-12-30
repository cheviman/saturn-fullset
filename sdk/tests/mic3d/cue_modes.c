/**
 *    Name:         cue_modes.c
 *    Description:  The faces libmic3d's Gouraud depth cue leaves alone (#1237), test program: draws cue_modes.h's scene
 *                  every frame, with the cue (CUE_ON) or without it, on one CPU, split or by render_meshes_xform
 *                  (CUE_WAY 0, 1, 2), lit flat by one light too with CUE_FLAT, and without pieces with CUE_NO_PIECES (the
 *                  batch draws mesh by mesh with them). cue_modes.py compares the lists with the cue and without it,
 *                  word by word. The control is this program linked with a copy of libmic3d's render.c whose cue takes
 *                  every face (CMakeLists.txt).
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "cue_modes.h"

#ifndef CUE_ON
#define CUE_ON 1
#endif
#ifndef CUE_WAY
#define CUE_WAY 0
#endif

#define WAY_ALONE 0
#define WAY_BATCH 2

// The back screen's colour word, the last word of bank B1, as main.c's.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
// As main.c's: libmic3d's polygons are RGB pixels, whose priority is sprite register 0's.
#define SPRITE_PRIORITY 6

#define CORNERS 4
#define MESHES (SCENE_ROWS + 2)
#define MESH_FLOOR SCENE_ROWS
#define MESH_WALL (SCENE_ROWS + 1)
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
static texture_t _textures[SCENE_KINDS];
#ifndef CUE_NO_PIECES
static texture_pieces_t _pieces[SCENE_KINDS];
#endif
static vdp1_gouraud_table_t _pool[SCENE_POOL_COUNT];

static fix16_vec3_t _points[MESHES][SCENE_KINDS * CORNERS];
static fix16_vec3_t _normals[MESHES][SCENE_KINDS * CORNERS];
static fix16_vec3_t _polygon_normals[MESHES][SCENE_KINDS];
static polygon_t _polygons[MESHES][SCENE_KINDS];
static attribute_t _attributes[MESHES][SCENE_KINDS];
static mesh_t _meshes[MESHES];
static fix16_mat43_t _world;

static void _memory_put(void);
static void _meshes_make(void);
static void _scene_draw(void);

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

	for (uint32_t k = 0; k < SCENE_KINDS; k++) {
		const uint32_t address = VDP1_VRAM(SCENE_TEXTURE_VRAM + (k * SCENE_TEXTURE_BLOCK));

		_textures[k].vram_index = TEXTURE_VRAM_INDEX(address);
		_textures[k].size = TEXTURE_SIZE(TEXTURE_SIDE, TEXTURE_SIDE);
	}
	tlist_set(_textures, SCENE_KINDS);
	gst_set(VDP1_VRAM(SCENE_GST_VRAM));
	light_gst_set(_pool, SCENE_POOL_COUNT, VDP1_VRAM(SCENE_POOL_VRAM));

#ifndef CUE_NO_PIECES
	// Two pieces a character, one over the other: a character's rows follow one another, so nothing is copied
	for (uint32_t k = 0; k < SCENE_KINDS; k++) {
		const uint32_t mode = scene_kinds[2 * k] & SCENE_PMOD_RGB;
		const uint32_t dot_bits = (mode == SCENE_PMOD_RGB) ? 16 : ((mode == SCENE_PMOD_BANK256) ? 8 : 4);

		_pieces[k].vram_index = _textures[k].vram_index;
		_pieces[k].size = TEXTURE_SIZE(TEXTURE_SIDE, TEXTURE_SIDE / 2);
		// Half a character's bytes, in 8-byte units
		_pieces[k].stride = (TEXTURE_SIDE * (TEXTURE_SIDE / 2) * dot_bits) / (8 * 8);
		_pieces[k].columns = 1;
		_pieces[k].rows = 2;
	}
	tlist_pieces_set(_pieces, SCENE_KINDS);
	render_subdivide_set(FIX16(SCENE_PIECES_DISTANCE));
#endif

	render_depth_cue_set(VDP1_VRAM(SCENE_CUE_VRAM), SCENE_CUE_COUNT, FIX16(SCENE_CUE_NEAR), FIX16(SCENE_CUE_FAR));

	_memory_put();
	_meshes_make();

#ifdef CUE_FLAT
	const light_id_t light = 0;
	const fix16_vec3_t direction = { .x = 0, .y = 0, .z = FIX16(1.0f) };

	light_dir_set(light, &direction);
	light_color_set(light, RGB1555(1, 31, 31, 31));
	light_toggle(light, true);
#endif

	if (CUE_WAY != WAY_ALONE) {
		render_cpus_set(RENDER_CPUS_SPLIT);
	}

	render_flags_t flags;
	flags = RENDER_FLAGS_NONE;

#ifdef CUE_FLAT
	flags |= RENDER_FLAGS_FLAT_LIGHTING;
#endif
	if (CUE_ON) {
		flags |= RENDER_FLAGS_DEPTH_CUE;
	}

	render_flags_set(flags);

	while (true) {
		_scene_draw();

		render_end();

		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}
}

static void
_scene_draw(void)
{
	if (CUE_WAY == WAY_BATCH) {
		render_mesh_instance_t instances[MESHES];

		for (uint32_t i = 0; i < MESHES; i++) {
			instances[i] = (render_mesh_instance_t){ .mesh = &_meshes[i], .world_matrix = &_world };
		}

		render_meshes_xform(instances, MESHES);

		return;
	}

	for (uint32_t i = 0; i < MESHES; i++) {
		render_mesh_xform(&_meshes[i], &_world);
	}
}

// The characters, the lookup table, colour RAM and the Gouraud tables, a word at a time
static void
_memory_put(void)
{
	// Each character: a checkerboard of two dots
	for (uint32_t k = 0; k < SCENE_KINDS; k++) {
		if ((SCENE_KIND_TEXTURED & (1 << k)) == 0) {
			continue;
		}

		volatile uint16_t * const words =
		    (volatile uint16_t *)VDP1_VRAM(SCENE_TEXTURE_VRAM + (k * SCENE_TEXTURE_BLOCK));
		const uint32_t mode = scene_kinds[2 * k] & SCENE_PMOD_RGB;

		for (uint32_t i = 0; i < (SCENE_TEXTURE_BLOCK / 2); i++) {
			if (mode == SCENE_PMOD_RGB) {
				const uint32_t dark = ((i >> 1) ^ (i >> 4)) & 1;

				words[i] = dark ? 0x9CFF : 0xFFFF;
			} else if (mode == SCENE_PMOD_BANK256) {
				words[i] = ((i >> 2) & 1) ? 0x0101 : 0x0202;
			} else {
				words[i] = ((i >> 1) & 1) ? 0x1111 : 0x2222;
			}
		}
	}

	volatile uint16_t * const lookup = (volatile uint16_t *)VDP1_VRAM(SCENE_LUT_VRAM);

	for (uint32_t i = 0; i < 16; i++) {
		lookup[i] = (i == 1) ? 0xFC1F : 0xFFFF;
	}

	// The bank's colours: yellow and cyan (colour RAM mode 1, the default: RGB 555, 2048 colours)
	volatile uint16_t * const colors = (volatile uint16_t *)VDP2_CRAM(SCENE_BANK * sizeof(uint16_t));

	colors[0] = 0x801F;
	colors[1] = 0x83FF;
	colors[2] = 0xFFE0;

	volatile uint16_t * const program = (volatile uint16_t *)VDP1_VRAM(SCENE_GST_VRAM);

	program[0] = 0x801F;
	program[1] = 0x83E0;
	program[2] = 0xFC00;
	program[3] = 0xFFFF;

	volatile uint16_t * const cue = (volatile uint16_t *)VDP1_VRAM(SCENE_CUE_VRAM);

	for (uint32_t k = 0; k < SCENE_CUE_COUNT; k++) {
		const uint32_t grey = 16 - k;

		for (uint32_t entry = 0; entry < CORNERS; entry++) {
			cue[(k * CORNERS) + entry] = 0x8000 | (grey << 10) | (grey << 5) | grey;
		}
	}
}

static void
_face_make(uint32_t m, uint32_t face, uint32_t pmod, uint32_t color, bool textured, uint32_t texture)
{
	polygon_t * const polygon = &_polygons[m][face];
	attribute_t * const attribute = &_attributes[m][face];

	for (uint32_t k = 0; k < CORNERS; k++) {
		_normals[m][(face * CORNERS) + k] = (fix16_vec3_t){ .x = 0, .y = 0, .z = FIX16(1.0f) };
		polygon->indices.p[k] = (face * CORNERS) + k;
	}
	_polygon_normals[m][face] = _normals[m][face * CORNERS];

	polygon->flags.sort_type = SORT_TYPE_CENTER;
	polygon->flags.plane_type = PLANE_TYPE_DOUBLE;
	polygon->flags.use_texture = textured;

	attribute->control.raw = textured ? SCENE_CTRL_SPRITE : SCENE_CTRL_POLYGON;
	attribute->draw_mode.raw = pmod;
	attribute->palette_data.raw = color;
	attribute->texture_slot = texture;
	attribute->shading_slot = 0;
}

static void
_mesh_fill(uint32_t m, uint32_t faces)
{
	mesh_t * const mesh = &_meshes[m];

	mesh->points = _points[m];
	mesh->points_count = faces * CORNERS;
	mesh->normals = _normals[m];
	mesh->polygons = _polygons[m];
	mesh->attributes = _attributes[m];
	mesh->polygons_count = faces;
	mesh->polygon_normals = _polygon_normals[m];
}

// The world's x of screen dot sx at depth, the screen's x the world's mirrored (the eye looks down -z), and y of dot
// sy. In 64 bits: sx * depth is past fix16's 32767
static fix16_t
_world_x(int32_t sx, int32_t depth)
{
	return -(((int64_t)sx * depth * 65536) / SCENE_SCREEN_DISTANCE);
}

static fix16_t
_world_y(int32_t sy, int32_t depth)
{
	return ((int64_t)sy * depth * 65536) / SCENE_SCREEN_DISTANCE;
}

static void
_quad_put(fix16_vec3_t *points, int32_t left, int32_t right, int32_t top, int32_t bottom, int32_t depth)
{
	const fix16_t z = fix16_int32_from(-depth);

	points[0] = (fix16_vec3_t){ .x = _world_x(left, depth), .y = _world_y(top, depth), .z = z };
	points[1] = (fix16_vec3_t){ .x = _world_x(right, depth), .y = _world_y(top, depth), .z = z };
	points[2] = (fix16_vec3_t){ .x = _world_x(right, depth), .y = _world_y(bottom, depth), .z = z };
	points[3] = (fix16_vec3_t){ .x = _world_x(left, depth), .y = _world_y(bottom, depth), .z = z };
}

static void
_meshes_make(void)
{
	fix16_mat43_identity(&_world);

	const uint32_t lookup = VDP1_VRAM(SCENE_LUT_VRAM);

	for (uint32_t k = 0; k < SCENE_KINDS; k++) {
		const uint32_t pmod = scene_kinds[2 * k];
		const bool textured = ((SCENE_KIND_TEXTURED & (1 << k)) != 0);
		const bool table = textured && ((pmod & SCENE_PMOD_RGB) == SCENE_PMOD_LOOKUP);
		// CMDCOLR of a lookup table: its address in VDP1 VRAM over 8 (ST-013-R3, §6.4)
		const uint32_t color = table ? ((lookup - VDP1_VRAM(0)) / 8) : scene_kinds[(2 * k) + 1];

		const int32_t left = SCENE_COLUMN_LEFT + (SCENE_COLUMN_DX * (int32_t)k) - SCENE_HALF_DOTS;
		const int32_t right = left + (2 * SCENE_HALF_DOTS);
		const int32_t depth = SCENE_DEPTH_FIRST + (SCENE_DEPTH_STEP * (int32_t)k);

		for (uint32_t row = 0; row < SCENE_ROWS; row++) {
			_quad_put(&_points[row][k * CORNERS], left, right, scene_rows[3 * row], scene_rows[(3 * row) + 1],
			    depth + scene_rows[(3 * row) + 2]);
			_face_make(row, k, pmod, color, textured, k);
		}

		// The floor: far edge first, so corner A is on the screen and C and D behind the eye
		fix16_vec3_t * const floor = &_points[MESH_FLOOR][k * CORNERS];
		const fix16_t y = fix16_int32_from(SCENE_FLOOR_Y);
		const fix16_t far_z = fix16_int32_from(-SCENE_FLOOR_FAR);
		const fix16_t near_z = fix16_int32_from(SCENE_FLOOR_NEAR_Z);
		const fix16_t west = _world_x(left, SCENE_FLOOR_FAR);
		const fix16_t east = _world_x(right, SCENE_FLOOR_FAR);

		floor[0] = (fix16_vec3_t){ .x = west, .y = y, .z = far_z };
		floor[1] = (fix16_vec3_t){ .x = east, .y = y, .z = far_z };
		floor[2] = (fix16_vec3_t){ .x = east, .y = y, .z = near_z };
		floor[3] = (fix16_vec3_t){ .x = west, .y = y, .z = near_z };
		_face_make(MESH_FLOOR, k, pmod, color, textured, k);
	}

	for (uint32_t m = 0; m <= MESH_FLOOR; m++) {
		_mesh_fill(m, SCENE_KINDS);
	}

	_quad_put(_points[MESH_WALL], -158, 158, -110, 110, SCENE_WALL_DEPTH);
	_face_make(MESH_WALL, 0, SCENE_PMOD, SCENE_WALL_COLOR, false, 0);
	_mesh_fill(MESH_WALL, 1);
}
