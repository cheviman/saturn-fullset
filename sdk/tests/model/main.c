/**
 *    Name:         main.c
 *    Description:  #85's test program: draws house.obj, converted by satasset's mesh format
 *                  (saturn_add_asset FORMAT mesh), with libmic3d, the same every frame. model.py works
 *                  out in floating point the command list it must leave in VDP1 VRAM from house.obj and
 *                  view.h. The disc model_house_textured (#140) builds it with house_textured.obj under
 *                  the same symbol, house: its textured faces' characters go to VDP1 VRAM first.
 *    Version:      0.2.3
 *    Created:      21-11-2026
 *    Modified:     24-12-2026 (0.2.3: one drawing a list, vdp1_sync_interval_set(-1), #890);
 *                  22-12-2026 (0.2.2: the workarea has no z_values, #955);
 *                  21-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "house.h"
#include "view.h"

// The back screen's colour word, the last word of bank B1 (#109's main.c puts it there too): the house
// keeps all its data in VDP1 VRAM, so nothing else uses the VDP2's.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

// The sprite priority: libmic3d draws a polygon as a sprite pixel with its MSB set (RGB), and such a
// pixel takes its priority from sprite register 0 (PRISA S0PRIN). 6 is above the back screen, the only
// other layer this program draws.
#define SPRITE_PRIORITY 6

// The work area: one pool per field of workarea_mic3d_t, each of the type mic3d/workarea.h sizes for it.
// Static, because libmic3d holds them for the whole run.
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

// The sort lists render_sort_depth_set is handed: a face's depth goes into 0..COUNT-1, COUNT a power of
// two, and a face past the far level is culled before it gets one (#135).
static sort_list_t _sort_lists[SCENE_SORT_LIST_COUNT];

// The world matrix the house is drawn with, kept static because render_mesh_xform keeps the pointer
// until render_end.
static fix16_mat43_t _world;

void
user_init(void)
{
	// libmic3d draws in the mode set here (#111), 352x224, which is the VDP2's normal B
	// horizontal mode.
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	// The sprite layer: libmic3d's polygons are RGB sprite pixels, so the environment is mixed
	// (RGB_PALETTE) — a pixel with its MSB set shows as RGB, which is what the command tables ask for.
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);

	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	// libmic3d keeps its transformed points, depths, sort entries and command tables in the pools above.
	mic3d_init(&_workarea);

	// One drawing a list: Janus's automatic interval draws it again every field, and the frame's list would come while
	// it does (#890).
	vdp1_sync_interval_set(-1);

#ifdef HOUSE_TEXTURES
	// The textured faces' characters (#140): word by word into VDP1 VRAM at SCENE_TEXTURE_VRAM, the start
	// of Janus's default texture partition, as #109's texture. satasset counts each texture's vram_index
	// from the characters' start, so the list takes where they went before tlist_set hands it to libmic3d.
	volatile uint16_t * const characters = (volatile uint16_t *)VDP1_VRAM(SCENE_TEXTURE_VRAM);
	for (uint32_t i = 0; i < HOUSE_CHARACTERS_SIZE / sizeof(uint16_t); i++) {
		characters[i] = house_characters[i];
	}
	for (uint32_t i = 0; i < HOUSE_TEXTURES; i++) {
		house_textures[i].vram_index += TEXTURE_VRAM_INDEX(VDP1_VRAM(SCENE_TEXTURE_VRAM));
	}
	tlist_set(house_textures, HOUSE_TEXTURES);
#endif

	// The projection: the near and far levels are worked out from the view distance the perspective
	// sets, so the perspective goes first; the sort lists come last of all, because
	// render_sort_depth_set reads both levels.
	render_perspective_set(SCENE_FOV_ANGLE);
	render_near_level_set(SCENE_NEAR_LEVEL);
	render_far_level_set(SCENE_FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SCENE_SORT_LIST_COUNT);

	// The camera: camera_lookat builds the rotation from the three vectors, camera_moveto then sets the
	// translation that takes the position to the origin; together, the textbook look-at matrix.
	const camera_t camera = {
		.position = {
			.x = fix16_int32_from(SCENE_CAMERA_X),
			.y = fix16_int32_from(SCENE_CAMERA_Y),
			.z = fix16_int32_from(SCENE_CAMERA_Z)
		},
		.target = {
			.x = fix16_int32_from(SCENE_TARGET_X),
			.y = fix16_int32_from(SCENE_TARGET_Y),
			.z = fix16_int32_from(SCENE_TARGET_Z)
		},
		.up = {
			.x = fix16_int32_from(SCENE_UP_X),
			.y = fix16_int32_from(SCENE_UP_Y),
			.z = fix16_int32_from(SCENE_UP_Z)
		}
	};
	camera_lookat(&camera);
	camera_moveto(&camera);

	// libmic3d writes CMDGRDA from the Gouraud partition even for a face with no Gouraud shading, so the
	// default partition is set (vdp1/vram.h) and nothing is put in it: the house has no shading table.
	gst_set(VDP1_VRAM(SCENE_GST_VRAM));

	// The world matrix: the identity turned about Y (fix16_mat33_y_rotate on the identity) and moved by
	// the translation. It never changes, so it is built once — the rotations are products on the right,
	// so the identity starts the turn.
	fix16_mat43_identity(&_world);
	fix16_mat33_y_rotate(&_world.rotation, (angle_t)SCENE_TURN, &_world.rotation);
	_world.translation.x = fix16_int32_from(SCENE_TRANSLATION_X);
	_world.translation.y = fix16_int32_from(SCENE_TRANSLATION_Y);
	_world.translation.z = fix16_int32_from(SCENE_TRANSLATION_Z);

	// The frame loop: every frame draws the house the same way, forever.
	while (true) {
		render_mesh_xform(&house, &_world);
		render_end();

		// The list goes to VDP1 VRAM every frame: vdp1_sync_render draws nothing unless a list was put.
		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}
}
