/**
 *    Name:         main.c
 *    Description:  #86's model viewer: draws the mesh model, built by the build from model.obj with
 *                  satasset's mesh format, with libmic3d every frame, and lets the pad on port 1 look at
 *                  it. The D-pad turns the model (Right and Left about Y, Up and Down about X); with B
 *                  held the D-pad moves the camera instead, up to a limit each way; L and R zoom the
 *                  camera out and in between two levels; Start puts the view back where it started.
 *                  view.h holds every value the view uses (the projection, the camera, the steps and
 *                  their limits), and viewer.py reads it and model.obj to work out in floating point the
 *                  command list libmic3d must leave in VDP1 VRAM after a given input.
 *    Version:      0.2.0
 *    Created:      21-11-2026
 *    Modified:     24-12-2026 (0.2.0: one drawing a list, vdp1_sync_interval_set(-1), #890);
 *                  22-12-2026 (0.1.1: the workarea has no z_values, #955);
 *                  21-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "model.h"
#include "view.h"

// The back screen's colour word, the last word of bank B1 (#109's main.c puts it there too): the model
// keeps all its data in VDP1 VRAM, so nothing else uses the VDP2's.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

// The sprite priority: libmic3d draws a polygon as a sprite pixel with its MSB set (RGB), and such a
// pixel takes its priority from sprite register 0 (PRISA S0PRIN). 6 is above the back screen, the only
// other layer this program draws.
#define SPRITE_PRIORITY 6

// The pad read each frame: the one on port 1, its direct connector, as the input sample finds it
// (sdk/samples/input/main.c input_find(1, 0)).
#define PAD_PORT 1
#define PAD_CONNECTOR 0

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

// The world matrix the model is drawn with, kept static because render_mesh_xform keeps the pointer
// until render_end. It is built again every frame from the state below, so the turn never drifts.
static fix16_mat43_t _world;

// The view state, view.h's: the model's turn (yaw about Y, pitch about X) and where the camera is. The
// angles are whole angle_t (65536 a turn), so a press adds to them and the world matrix is built from
// them each frame.
static angle_t _yaw;
static angle_t _pitch;
static int32_t _camera_x;
static int32_t _camera_y;
static int32_t _camera_z;

// The pad's own state, for the repeat: the buttons held in the frame before, and how many frames the
// same buttons have been held. A press is one step, a hold steps again every SCENE_REPEAT_PERIOD frames
// once it has lasted SCENE_REPEAT_DELAY (view.h).
static input_buttons_t _last_held;
static uint32_t _held_frames;

// The clamp the pan and zoom limits need: viewer.py's _clamp, one value kept between two ends.
static int32_t
_clamp(int32_t value, int32_t min, int32_t max)
{
	if (value < min) {
		return min;
	}
	if (value > max) {
		return max;
	}
	return value;
}

// Reads the pad and moves the view state by view.h's rules, which viewer.py's view_after states for
// floating point: the reference the command list is checked against.
static void
pad_read(void)
{
	// Janus issues the INTBACK at VBLANK-IN and the SMPC collects after VBLANK-OUT (ST-169), so each
	// update reads the collection of the blanking before it, once per frame.
	input_update();

	const input_device_t *pad = input_find(PAD_PORT, PAD_CONNECTOR);
	const input_buttons_t held = (pad != NULL) ? pad->held : 0;

	// The edges are worked out here from held rather than taken from pad->pressed: the step is what
	// this frame adds, and a device that goes away (pad NULL) must read as nothing held, not as the
	// release of every button.
	const input_buttons_t pressed = held & ~_last_held;

	// The count is the frames the same buttons have been held: it grows while they do not change and
	// goes back to 0 the frame they do, which is the frame of a press.
	if (held == _last_held) {
		_held_frames++;
	} else {
		_held_frames = 0;
	}
	_last_held = held;

	// A press is one step; a hold steps again every SCENE_REPEAT_PERIOD frames once it has lasted
	// SCENE_REPEAT_DELAY, so a turn can be held and a short press stays one step.
	input_buttons_t steps = pressed;
	if (_held_frames >= SCENE_REPEAT_DELAY
	    && (_held_frames - SCENE_REPEAT_DELAY) % SCENE_REPEAT_PERIOD == 0) {
		steps = held;
	}

	// Start is the reset: the view goes back to where it started and nothing else moves that frame.
	if (steps & INPUT_START) {
		_yaw = 0;
		_pitch = 0;
		_camera_x = SCENE_CAMERA_X;
		_camera_y = SCENE_CAMERA_Y;
		_camera_z = SCENE_CAMERA_Z;
		return;
	}

	// B is a modifier: held (not stepped), it turns the D-pad from turning the model into moving the
	// camera, each way up to SCENE_PAN_LIMIT from the model's centre.
	if (held & INPUT_B) {
		if (steps & INPUT_RIGHT) {
			_camera_x = _clamp(_camera_x + SCENE_PAN_STEP,
			    -SCENE_PAN_LIMIT, SCENE_PAN_LIMIT);
		}
		if (steps & INPUT_LEFT) {
			_camera_x = _clamp(_camera_x - SCENE_PAN_STEP,
			    -SCENE_PAN_LIMIT, SCENE_PAN_LIMIT);
		}
		if (steps & INPUT_UP) {
			_camera_y = _clamp(_camera_y + SCENE_PAN_STEP,
			    -SCENE_PAN_LIMIT, SCENE_PAN_LIMIT);
		}
		if (steps & INPUT_DOWN) {
			_camera_y = _clamp(_camera_y - SCENE_PAN_STEP,
			    -SCENE_PAN_LIMIT, SCENE_PAN_LIMIT);
		}
	} else {
		// Without B the D-pad turns the model. angle_t is int16_t, so the sum is taken in an int32_t
		// and cast back: a turn past a half turn wraps, which is what viewer.py's _angle does.
		if (steps & INPUT_RIGHT) {
			_yaw = (angle_t)((int32_t)_yaw + SCENE_TURN_STEP);
		}
		if (steps & INPUT_LEFT) {
			_yaw = (angle_t)((int32_t)_yaw - SCENE_TURN_STEP);
		}
		if (steps & INPUT_UP) {
			_pitch = (angle_t)((int32_t)_pitch + SCENE_TURN_STEP);
		}
		if (steps & INPUT_DOWN) {
			_pitch = (angle_t)((int32_t)_pitch - SCENE_TURN_STEP);
		}
	}

	// L and R zoom, with or without B: away from the model and toward it, between the two levels
	// (at the far end a turned corner stays inside the far plane, at the near end the model is still
	// in front of the camera).
	if (steps & INPUT_L) {
		_camera_z = _clamp(_camera_z + SCENE_ZOOM_STEP,
		    SCENE_CAMERA_Z_MIN, SCENE_CAMERA_Z_MAX);
	}
	if (steps & INPUT_R) {
		_camera_z = _clamp(_camera_z - SCENE_ZOOM_STEP,
		    SCENE_CAMERA_Z_MIN, SCENE_CAMERA_Z_MAX);
	}
}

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

	// One drawing a list: Janus's automatic interval draws it again every field, and a view the pad has just moved
	// would come out half of the last list (#889, #890). vdp1_sync_wait returns after the change, so each list goes to
	// a VDP1 at rest.
	vdp1_sync_interval_set(-1);

#ifdef MODEL_TEXTURES
	// The textured faces' characters: word by word into VDP1 VRAM at SCENE_TEXTURE_VRAM, the start of
	// Janus's default texture partition, as #109's texture. satasset counts each texture's vram_index
	// from the characters' start, so the list takes where they went before tlist_set hands it to
	// libmic3d.
	volatile uint16_t * const characters = (volatile uint16_t *)VDP1_VRAM(SCENE_TEXTURE_VRAM);
	for (uint32_t i = 0; i < MODEL_CHARACTERS_SIZE / sizeof(uint16_t); i++) {
		characters[i] = model_characters[i];
	}
	for (uint32_t i = 0; i < MODEL_TEXTURES; i++) {
		model_textures[i].vram_index += TEXTURE_VRAM_INDEX(VDP1_VRAM(SCENE_TEXTURE_VRAM));
	}
	tlist_set(model_textures, MODEL_TEXTURES);
#endif

	// The projection: the near and far levels are worked out from the view distance the perspective
	// sets, so the perspective goes first; the sort lists come last of all, because
	// render_sort_depth_set reads both levels.
	render_perspective_set(SCENE_FOV_ANGLE);
	render_near_level_set(SCENE_NEAR_LEVEL);
	render_far_level_set(SCENE_FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SCENE_SORT_LIST_COUNT);

	// libmic3d writes CMDGRDA from the Gouraud partition even for a face with no Gouraud shading, so the
	// default partition is set (vdp1/vram.h) and nothing is put in it: the model has no shading table.
	gst_set(VDP1_VRAM(SCENE_GST_VRAM));

	// The view starts where view.h says: no turn, and the camera on the Z axis in front of the model.
	_yaw = 0;
	_pitch = 0;
	_camera_x = SCENE_CAMERA_X;
	_camera_y = SCENE_CAMERA_Y;
	_camera_z = SCENE_CAMERA_Z;
	_last_held = 0;
	_held_frames = 0;

	// The pad layer: smpc_peripheral_init and the device list (input.h), read once a frame below.
	input_init();

	// The frame loop: the pad moves the view, the view draws the model, forever.
	while (true) {
		pad_read();

		// The camera: camera_lookat builds the rotation from the three vectors, camera_moveto then sets
		// the translation that takes the position to the origin; together, the textbook look-at matrix.
		// It looks down -Z with view.h's up vector, so with libmic3d's negated screen Y the model's +Y is
		// drawn up the screen, and the target is SCENE_TARGET_DISTANCE in front of it.
		const camera_t camera = {
			.position = {
				.x = fix16_int32_from(_camera_x),
				.y = fix16_int32_from(_camera_y),
				.z = fix16_int32_from(_camera_z)
			},
			.target = {
				.x = fix16_int32_from(_camera_x),
				.y = fix16_int32_from(_camera_y),
				.z = fix16_int32_from(_camera_z - SCENE_TARGET_DISTANCE)
			},
			.up = {
				.x = fix16_int32_from(SCENE_UP_X),
				.y = fix16_int32_from(SCENE_UP_Y),
				.z = fix16_int32_from(SCENE_UP_Z)
			}
		};
		camera_lookat(&camera);
		camera_moveto(&camera);

		// The world matrix: the identity turned about X by the pitch, then about Y by the yaw. The
		// rotations are products on the right, so the identity starts the turn and a vertex is turned
		// about Y first. There is no translation: the model sits at the origin and the camera moves.
		fix16_mat43_identity(&_world);
		fix16_mat33_x_rotate(&_world.rotation, _pitch, &_world.rotation);
		fix16_mat33_y_rotate(&_world.rotation, _yaw, &_world.rotation);

		render_mesh_xform(&model, &_world);
		render_end();

		// The list goes to VDP1 VRAM every frame: vdp1_sync_render draws nothing unless a list was put.
		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}
}
