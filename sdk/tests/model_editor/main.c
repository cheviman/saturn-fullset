/**
 *    Name:         main.c
 *    Description:  The model editor's reference (#1049): libmic3d draws the scenes of scenes.h, one at a time, and
 *                  model_editor.py holds satmodel's picture of each against the emulator's dot by dot.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>

#include "colors.h"
#include "room.h"
#include "scenes.h"
#include "viewer.h"
#include "walk.h"

#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define SPRITE_PRIORITY 6
// The tables libmic3d makes for the faces it turns on the screen's sides.
#define TURNED_TABLES 64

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
static vdp1_gouraud_table_t _turned[TURNED_TABLES];
static fix16_vec3_t _vectors[WALK_VECTORS];
static fix16_mat43_t _world;

// A model's characters go to the same place, so one is there at a time.
static void
_characters_place(const uint16_t *characters, uint32_t size)
{
	for (uint32_t w = 0; w < (size / sizeof(uint16_t)); w++) {
		((volatile uint16_t *)VDP1_VRAM(SCENE_TEXTURE_VRAM))[w] = characters[w];
	}
}

static void
_places_give(void)
{
	const vdp1_vram_t vram = VDP1_VRAM(SCENE_TEXTURE_VRAM);

	tlist_mesh_place(viewer_textures, VIEWER_TEXTURES, NULL, 0, vram, 0);
	tlist_mesh_place(colors_textures, COLORS_TEXTURES, colors_attributes, COLORS_POLYGONS, vram, 0);
	tlist_mesh_place(room_textures, ROOM_TEXTURES, NULL, 0, vram, 0);
	tlist_mesh_place(walk_textures, WALK_TEXTURES, NULL, 0, vram, 0);

	for (uint32_t c = 0; c < COLORS_PALETTE_COLORS; c++) {
		((volatile uint16_t *)VDP2_CRAM(0))[c] = colors_palette[c];
	}
}

static void
_model_place(int32_t model)
{
	vdp1_vram_t gourauds = VDP1_VRAM(SCENE_TEXTURE_VRAM);

	if (model == SCENE_MODEL_VIEWER) {
		_characters_place(viewer_characters, VIEWER_CHARACTERS_SIZE);
		tlist_set(viewer_textures, VIEWER_TEXTURES);
		gourauds += VIEWER_CHARACTERS_SIZE;
	} else if (model == SCENE_MODEL_COLORS) {
		_characters_place(colors_characters, COLORS_CHARACTERS_SIZE);
		tlist_set(colors_textures, COLORS_TEXTURES);
		gourauds += COLORS_CHARACTERS_SIZE;
	} else if (model == SCENE_MODEL_WALK) {
		_characters_place(walk_characters, WALK_CHARACTERS_SIZE);
		tlist_set(walk_textures, WALK_TEXTURES);
		gourauds += WALK_CHARACTERS_SIZE;
	} else {
		_characters_place(room_characters, ROOM_CHARACTERS_SIZE);
		tlist_set(room_textures, ROOM_TEXTURES);
		gourauds += ROOM_CHARACTERS_SIZE;
	}

	for (uint32_t w = 0; w < (sizeof(room_gourauds) / (sizeof(uint16_t))); w++) {
		((volatile uint16_t *)gourauds)[w] = ((const uint16_t *)room_gourauds)[w];
	}
	gst_set(gourauds);
	light_gst_set(_turned, TURNED_TABLES, gourauds + sizeof(room_gourauds));
}

static void
_scene_draw(const int32_t *row)
{
	const camera_t camera = {
		.position = { fix16_int32_from(row[4]), fix16_int32_from(row[5]), fix16_int32_from(row[6]) },
		.target = { fix16_int32_from(row[4]), fix16_int32_from(row[5]), fix16_int32_from(row[6] - SCENE_TARGET_DISTANCE) },
		.up = { FIX16(0), FIX16(-1), FIX16(0) }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);

	fix16_mat43_identity(&_world);
	_world.rotation.row[0].x = FIX16(1) << row[7];
	_world.rotation.row[1].y = FIX16(1) << row[7];
	_world.rotation.row[2].z = FIX16(1) << row[7];
	fix16_mat33_x_rotate(&_world.rotation, row[3], &_world.rotation);
	fix16_mat33_y_rotate(&_world.rotation, row[2], &_world.rotation);

	switch (row[0]) {
	case SCENE_MODEL_VIEWER:
		render_mesh_xform(&viewer, &_world);
		break;
	case SCENE_MODEL_COLORS:
		render_mesh_xform(&colors, &_world);
		break;
	case SCENE_MODEL_ROOM:
		render_mesh_xform(&room, &_world);
		break;
	default:
		render_frame_xform(&walk, row[1], _vectors, &_world);
		break;
	}
	render_end();
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, SCENE_BACK_R, SCENE_BACK_G, SCENE_BACK_B));
	vdp2_cram_mode_set(VDP2_CRAM_MODE_1);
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

	mic3d_init(&_workarea);
	vdp1_sync_interval_set(-1);
	render_perspective_set(SCENE_FOV_ANGLE);
	render_near_level_set(SCENE_NEAR_LEVEL);
	render_far_level_set(SCENE_FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SCENE_SORT_LIST_COUNT);
	_places_give();
	input_init();

	uint32_t scene = 0;
	input_buttons_t before = 0;

	_model_place(scene_rows[0]);

	while (true) {
		input_update();

		const input_device_t * const pad = input_find(1, 0);
		const input_buttons_t held = (pad != NULL) ? pad->held : 0;

		if (((held & ~before) & INPUT_RIGHT) != 0) {
			scene = (scene + 1) % SCENE_COUNT;
			_model_place(scene_rows[scene * SCENE_ROW]);
		}
		before = held;

		_scene_draw(&scene_rows[scene * SCENE_ROW]);
		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}
}
