/**
 *    Name:         face_shade.c
 *    Description:  libmic3d's faces lit flat and depth cued, test program (#574): draws face_shade.h's faces, each a
 *                  mesh of one quad with its own rotation, lights and render flags, and its floor cut by the near
 *                  plane, every frame, with the depth cue's tables in VDP1 VRAM; each mesh with its flat lighting
 *                  rule and its depth cue's (#580). face_shade.py checks the command list. The controls are this
 *                  program linked with a copy of libmic3d's shade.c with one line changed (CMakeLists.txt).
 *    Version:      0.2.2
 *    Created:      08-12-2026
 *    Modified:     24-12-2026 (0.2.2: one drawing a list, vdp1_sync_interval_set(-1), #890);
 *                  22-12-2026 (0.2.1: the workarea has no z_values, #955);
 *                  08-12-2026 (0.2.0: one light's level and the depth cue by a shift, #580)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "face_shade.h"

// The back screen's colour word, the last word of bank B1, as main.c's.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

// As main.c's: libmic3d's polygons are RGB pixels, whose priority is sprite register 0's.
#define SPRITE_PRIORITY 6

#define FACE_COUNT (sizeof(scene_faces) / sizeof(scene_faces[0]) / SCENE_FACE_FIELDS)
#define FACE(i, field) scene_faces[((i) * SCENE_FACE_FIELDS) + (field)]
// The faces' meshes, then the floor's.
#define FLOOR_MESH FACE_COUNT
#define MESH_COUNT (FACE_COUNT + 1)
#define CORNERS 4

// A face's rules (face_shade.h): the flat lighting rule's -1, the sum, else one light's level, and the depth cue's.
#define FLAT_RULE_SUM (-1)
#define DEPTH_RULE_EVEN 0

// A light set's light l, field f (face_shade.h).
#define LIGHT(set, l, f) scene_light_sets[((set) * SCENE_LIGHT_SET_FIELDS) + ((l) * SCENE_LIGHT_FIELDS) + (f)]
#define LIGHT_ON 0
#define LIGHT_DIR 1
#define LIGHT_COLOR 4
#define FLOOR_LIGHT_SET 4

// A Gouraud table's entry: 5 bits a channel, red 4-0, green 9-5, blue 14-10, bit 15 set as libmic3d sets it
// (VDP1 User's Manual ST-013-R3, Gouraud Shading Processing, page 64, Table 5.3).
#define ENTRY_GREEN_SHIFT 5
#define ENTRY_BLUE_SHIFT 10
#define ENTRY_MSB 0x8000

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

static fix16_vec3_t _points[MESH_COUNT][CORNERS];
static fix16_vec3_t _normals[MESH_COUNT][CORNERS];
static fix16_vec3_t _polygon_normals[MESH_COUNT];
static polygon_t _polygons[MESH_COUNT];
static attribute_t _attributes[MESH_COUNT];
static mesh_t _meshes[MESH_COUNT];
static fix16_mat43_t _worlds[MESH_COUNT];
static render_flags_t _flags[MESH_COUNT];
static uint32_t _light_sets[MESH_COUNT];
static int32_t _flat_rules[MESH_COUNT];
static int32_t _depth_rules[MESH_COUNT];

static void _meshes_set(void);
static void _mesh_set(uint32_t m, const fix16_vec3_t *normal, uint16_t colr, uint16_t pmod, uint16_t shading);
static void _cue_tables_put(void);
static void _lights_set(uint32_t set);
static void _rules_set(int32_t flat_rule, int32_t depth_rule);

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

	// The planes before the sort lists: render_sort_depth_set works the depth's scale out from them.
	mic3d_init(&_workarea);

	// One drawing a list: Janus's automatic interval draws it again every field, and the frame's list would come while
	// it does (#890).
	vdp1_sync_interval_set(-1);

	render_perspective_set(SCENE_FOV_ANGLE);
	render_near_level_set(SCENE_NEAR_LEVEL);
	render_far_level_set(SCENE_FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SCENE_SORT_LIST_COUNT);

	gst_set(VDP1_VRAM(SCENE_GST_VRAM));

	_cue_tables_put();

	_meshes_set();

	while (true) {
		for (uint32_t m = 0; m < MESH_COUNT; m++) {
			_lights_set(_light_sets[m]);
			_rules_set(_flat_rules[m], _depth_rules[m]);
			render_flags_set(_flags[m]);
			render_mesh_xform(&_meshes[m], &_worlds[m]);
		}

		render_end();

		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}
}

static void
_meshes_set(void)
{
	for (uint32_t i = 0; i < FACE_COUNT; i++) {
		const fix16_t half = fix16_int32_from(FACE(i, SCENE_FACE_HALF));

		// A square about the centre in the face's own x-y plane, A to D
		_points[i][0] = (fix16_vec3_t){ .x = -half, .y = -half, .z = 0 };
		_points[i][1] = (fix16_vec3_t){ .x = half, .y = -half, .z = 0 };
		_points[i][2] = (fix16_vec3_t){ .x = half, .y = half, .z = 0 };
		_points[i][3] = (fix16_vec3_t){ .x = -half, .y = half, .z = 0 };

		const int32_t * const rotation = &scene_rotations[FACE(i, SCENE_FACE_ROTATION) * SCENE_ROTATION_FIELDS];

		for (uint32_t r = 0; r < 3; r++) {
			_worlds[i].rotation.row[r].x = rotation[(r * 3) + 0];
			_worlds[i].rotation.row[r].y = rotation[(r * 3) + 1];
			_worlds[i].rotation.row[r].z = rotation[(r * 3) + 2];
		}
		_worlds[i].translation.x = fix16_int32_from(FACE(i, SCENE_FACE_X));
		_worlds[i].translation.y = fix16_int32_from(FACE(i, SCENE_FACE_Y));
		_worlds[i].translation.z = fix16_int32_from(FACE(i, SCENE_FACE_Z));

		const fix16_vec3_t normal = {
			.x = FACE(i, SCENE_FACE_NX),
			.y = FACE(i, SCENE_FACE_NY),
			.z = FACE(i, SCENE_FACE_NZ)
		};

		_mesh_set(i, &normal, FACE(i, SCENE_FACE_COLR), FACE(i, SCENE_FACE_PMOD), FACE(i, SCENE_FACE_SHADING));
		_flags[i] = (render_flags_t)FACE(i, SCENE_FACE_FLAGS);
		_light_sets[i] = FACE(i, SCENE_FACE_LIGHTS);
		_flat_rules[i] = FACE(i, SCENE_FACE_FLAT_RULE);
		_depth_rules[i] = FACE(i, SCENE_FACE_DEPTH_RULE);
	}

	// The floor: from behind the eye to in front of it, cut by the near plane
	const fix16_t half = fix16_int32_from(SCENE_FLOOR_HALF);
	const fix16_t near_z = fix16_int32_from(SCENE_FLOOR_NEAR_Z);
	const fix16_t far_z = fix16_int32_from(SCENE_FLOOR_FAR_Z);

	_points[FLOOR_MESH][0] = (fix16_vec3_t){ .x = -half, .y = 0, .z = far_z };
	_points[FLOOR_MESH][1] = (fix16_vec3_t){ .x = half, .y = 0, .z = far_z };
	_points[FLOOR_MESH][2] = (fix16_vec3_t){ .x = half, .y = 0, .z = near_z };
	_points[FLOOR_MESH][3] = (fix16_vec3_t){ .x = -half, .y = 0, .z = near_z };

	fix16_mat43_identity(&_worlds[FLOOR_MESH]);
	_worlds[FLOOR_MESH].translation.y = fix16_int32_from(SCENE_FLOOR_Y);

	const fix16_vec3_t up = { .x = 0, .y = FIX16(-1.0f), .z = 0 };

	_mesh_set(FLOOR_MESH, &up, SCENE_FLOOR_COLR, SCENE_FLOOR_PMOD, 0);
	_flags[FLOOR_MESH] = RENDER_FLAGS_FLAT_LIGHTING | RENDER_FLAGS_DEPTH_CUE;
	_light_sets[FLOOR_MESH] = FLOOR_LIGHT_SET;
	_flat_rules[FLOOR_MESH] = FLAT_RULE_SUM;
	_depth_rules[FLOOR_MESH] = DEPTH_RULE_EVEN;
}

// Mesh m's one quad and what it shares with the faces: its normal, as the face's and every vertex's
static void
_mesh_set(uint32_t m, const fix16_vec3_t *normal, uint16_t colr, uint16_t pmod, uint16_t shading)
{
	for (uint32_t k = 0; k < CORNERS; k++) {
		_normals[m][k] = *normal;
		_polygons[m].indices.p[k] = k;
	}
	_polygon_normals[m] = *normal;

	_polygons[m].flags.sort_type = (sort_type_t)SCENE_FACE_SORT;
	_polygons[m].flags.plane_type = (plane_type_t)SCENE_FACE_PLANE;
	_polygons[m].flags.use_texture = false;

	_attributes[m].control.raw = SCENE_FACE_CTRL;
	_attributes[m].draw_mode.raw = pmod;
	_attributes[m].palette_data.raw = colr;
	_attributes[m].texture_slot = 0;
	_attributes[m].shading_slot = shading;

	_meshes[m].points = _points[m];
	_meshes[m].points_count = CORNERS;
	_meshes[m].normals = _normals[m];
	_meshes[m].polygons = &_polygons[m];
	_meshes[m].attributes = &_attributes[m];
	_meshes[m].polygons_count = 1;
	_meshes[m].polygon_normals = &_polygon_normals[m];
}

// The depth cue's tables, word by word (VDP1 VRAM is written a word at a time): table k's four entries are
// SCENE_CUE_ENTRY_TOP less k in every channel
static void
_cue_tables_put(void)
{
	volatile uint16_t * const tables = (volatile uint16_t *)VDP1_VRAM(SCENE_CUE_VRAM);

	for (uint32_t k = 0; k < SCENE_CUE_COUNT; k++) {
		const uint16_t e = SCENE_CUE_ENTRY_TOP - k;
		const uint16_t entry = ENTRY_MSB | e | (e << ENTRY_GREEN_SHIFT) | (e << ENTRY_BLUE_SHIFT);

		for (uint32_t c = 0; c < CORNERS; c++) {
			tables[(k * CORNERS) + c] = entry;
		}
	}
}

// Lights 0 to 2 as light set set has them
static void
_lights_set(uint32_t set)
{
	for (light_id_t l = 0; l < LIGHT_COUNT; l++) {
		const fix16_vec3_t dir = {
			.x = LIGHT(set, l, LIGHT_DIR + 0),
			.y = LIGHT(set, l, LIGHT_DIR + 1),
			.z = LIGHT(set, l, LIGHT_DIR + 2)
		};

		light_dir_set(l, &dir);
		light_color_set(l, RGB1555(1, LIGHT(set, l, LIGHT_COLOR + 0), LIGHT(set, l, LIGHT_COLOR + 1),
		    LIGHT(set, l, LIGHT_COLOR + 2)));
		light_toggle(l, LIGHT(set, l, LIGHT_ON) != 0);
	}
}

// The flat lighting rule and the depth cue's, which each mesh may have its own of (#580)
static void
_rules_set(int32_t flat_rule, int32_t depth_rule)
{
	if (flat_rule == FLAT_RULE_SUM) {
		light_flat_rule_set(LIGHT_FLAT_RULE_SUM, 0);
	} else {
		light_flat_rule_set(LIGHT_FLAT_RULE_ONE_LEVEL, (light_id_t)flat_rule);
	}

	if (depth_rule == DEPTH_RULE_EVEN) {
		render_depth_cue_set(VDP1_VRAM(SCENE_CUE_VRAM), SCENE_CUE_COUNT, fix16_int32_from(SCENE_CUE_NEAR),
		    fix16_int32_from(SCENE_CUE_FAR));
	} else {
		render_depth_cue_shift_set(VDP1_VRAM(SCENE_CUE_VRAM), fix16_int32_from(SCENE_SHIFT_NEAR),
		    SCENE_SHIFT_RANGE_LOG2, SCENE_SHIFT_LEVELS_LOG2);
	}
}
