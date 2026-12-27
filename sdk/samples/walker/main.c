/**
 *    Name:         main.c
 *    Description:  A model animated by its points (#1047): a robot walks from the eight files of make_model.py, each a frame,
 *                  that satasset made one model of (walk.h). libmic3d draws it part of the way from a frame to the next, so
 *                  the walk moves on every picture and not only on the eight that are there.
 *
 *                  On port 1's pad: Left and Right take the camera round it, Up and Down raise and lower it, B draws the
 *                  frames alone, with nothing between them, A draws them
 *                  from the list satasset made for the side of walk.view (#1048), while the camera is there, and Start stops the walk at its first frame and starts it again.
 *    Version:      0.2.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026 (0.2.0: drawn from a list for the side it is seen from, #1048)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "walk.h"
#include "view.h"

// The back screen's colour word, the last word of bank B1: the program keeps nothing else in VDP2 VRAM.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
// The sprites' priority, over the back screen, the only other layer there is.
#define SPRITE_PRIORITY 6
#define WALK_FIELDS (WALK_FRAMES * SCENE_FRAME_FIELDS)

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

// A frame's points and normals, worked out here for each picture (WALK_VECTORS is satasset's).
static fix16_vec3_t _vectors[WALK_VECTORS];

// render_mesh_xform's rule: the matrix stays until render_end. The robot doesn't move, the camera goes round it.
static fix16_mat43_t _world;

static int32_t _turn = SCENE_CAMERA_TURN;
static int32_t _height = SCENE_CAMERA_HEIGHT;
// Where the walk is, in sixtieths.
static uint32_t _walked;
static bool _stopped;
static bool _frames_alone;
// Drawn from the list of the side it is seen from: a list is of a frame, so there is nothing between two.
static bool _from_list;

static input_buttons_t _held_before;
static uint32_t _held_frames;

static void
_pad_read(void)
{
	input_update();

	const input_device_t * const pad = input_find(1, 0);
	const input_buttons_t held = (pad != NULL) ? pad->held : 0;
	const input_buttons_t pressed = held & ~_held_before;

	_held_frames = (held == _held_before) ? (_held_frames + 1) : 0;
	_held_before = held;

	input_buttons_t steps = pressed;

	if ((_held_frames >= SCENE_REPEAT_DELAY) && (((_held_frames - SCENE_REPEAT_DELAY) % SCENE_REPEAT_PERIOD) == 0)) {
		steps = held;
	}

	if ((steps & INPUT_RIGHT) != 0) {
		_turn = (_turn + SCENE_TURN_STEP) % 360;
	}
	if ((steps & INPUT_LEFT) != 0) {
		_turn = (_turn + 360 - SCENE_TURN_STEP) % 360;
	}
	if ((steps & INPUT_UP) != 0) {
		_height = min(_height + SCENE_HEIGHT_STEP, SCENE_HEIGHT_MAX);
	}
	if ((steps & INPUT_DOWN) != 0) {
		_height = max(_height - SCENE_HEIGHT_STEP, SCENE_HEIGHT_MIN);
	}
	if ((pressed & INPUT_B) != 0) {
		_frames_alone = !_frames_alone;
	}
	if ((pressed & INPUT_A) != 0) {
		_from_list = !_from_list;
	}
	if ((pressed & INPUT_START) != 0) {
		_stopped = !_stopped;
		_walked = 0;
	}
}

static void
_camera_place(void)
{
	// angle_t has 65536 steps in a turn
	const angle_t turn = (angle_t)((_turn * 65536) / 360);
	const camera_t camera = {
		.position = {
			.x = fix16_sin(turn) * SCENE_CAMERA_DISTANCE,
			.y = fix16_int32_from(_height),
			.z = fix16_cos(turn) * SCENE_CAMERA_DISTANCE
		},
		.target = { .x = FIX16(0), .y = fix16_int32_from(SCENE_TARGET_HEIGHT), .z = FIX16(0) },
		// With this up the model's +Y is up the screen (viewer/view.h)
		.up = { .x = FIX16(0), .y = FIX16(-1), .z = FIX16(0) }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 5, 7, 11));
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
	// One drawing a list (#890)
	vdp1_sync_interval_set(-1);

	// The visor's characters, and where they went in the list
	const vdp1_vram_t characters = VDP1_VRAM(SCENE_TEXTURE_VRAM);

	for (uint32_t w = 0; w < (WALK_CHARACTERS_SIZE / sizeof(uint16_t)); w++) {
		((volatile uint16_t *)characters)[w] = walk_characters[w];
	}
	tlist_mesh_place(walk_textures, WALK_TEXTURES, NULL, 0, characters, 0);
	tlist_set(walk_textures, WALK_TEXTURES);
	gst_set(VDP1_VRAM(SCENE_GST_VRAM));

	render_perspective_set(SCENE_FOV_ANGLE);
	render_sort_depth_set(_sort_lists, SCENE_SORT_LIST_COUNT);
	render_flags_set(RENDER_FLAGS_FLAT_LIGHTING);

	// From over the robot's right shoulder, the way it goes
	const fix16_vec3_t direction = { .x = FIX16(0.48), .y = FIX16(-0.6), .z = FIX16(-0.64) };

	light_dir_set(0, &direction);
	light_color_set(0, RGB1555(1, 24, 23, 20));
	light_toggle(0, true);

	fix16_mat43_identity(&_world);
	input_init();

	while (true) {
		_pad_read();
		_camera_place();

		const uint32_t frame = _walked / SCENE_FRAME_FIELDS;

		// From anywhere else the list isn't right: the faces it leaves out are seen
		if (_from_list && mesh_fixed_camera_test(&walk_fixed, &_world)) {
			render_frame_fixed_xform(&walk, &walk_fixed, frame, _vectors, &_world);
		} else {
			const uint32_t next = ((frame + 1) == walk.count) ? 0 : (frame + 1);
			const fix16_t part = _frames_alone ? 0 : fix16_int32_from(_walked % SCENE_FRAME_FIELDS) / SCENE_FRAME_FIELDS;

			render_between_xform(&walk, frame, next, part, _vectors, &_world);
		}
		render_end();

		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();

		if (!_stopped) {
			_walked = (_walked + 1) % WALK_FIELDS;
		}
	}
}
