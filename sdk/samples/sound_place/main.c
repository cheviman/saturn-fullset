/**
 *    Name:         main.c
 *    Description:  Sounds with a place (scsp/place.h, #1242) in 3D: you are the white block in the middle, and three
 *                  sounds move round you, each a block of its colour. The red one circles, a buzz; the green one passes
 *                  by along a straight line, a whistle that drops as it goes; the blue one stands far off and beats. You
 *                  hear each from its side, quieter with distance, and higher while it comes closer.
 *
 *                  On port 1's pad: Left and Right turn you, Up and Down walk, B turns Doppler off and on.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>

#include <janus.h>
#include <mic3d.h>
#include <scsp/place.h>

#include "drum.h"
#include "engine.h"
#include "listener.h"
#include "post.h"
#include "siren.h"

/* The back screen's colour word, the last word of bank B1: the program keeps nothing else in VDP2 VRAM. */
#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x1FFFE)
#define SPRITE_PRIORITY		6
#define SORT_LISTS		256
/* libmic3d's Gouraud base, which no face here reads. */
#define GST_VRAM		0x7BFE0
/* 90 degrees across. */
#define FOV_ANGLE		0x4000

/* The camera behind and above you. */
#define CAMERA_BACK		120
#define CAMERA_HEIGHT		90
/* The ground's posts stand every this many units. */
#define POST_SPACING		50
#define POSTS			16
#define TURN_STEP		2
#define WALK_STEP		1

/* The sources' ways, in units and fields. */
#define ENGINE_RADIUS		55
#define ENGINE_FIELDS		360
#define SIREN_SIDE		30
#define SIREN_REACH		300
#define SIREN_FIELDS		300
#define DRUM_DISTANCE		110

/* Units a second, as the velocities are. */
#define SPEED_OF_SOUND		340
#define FIELD_RATE		60

/* A period of each wave, in samples: at its own rate, 44,100 / 64 = 689 Hz. */
#define PERIOD			64U
#define BEAT_SAMPLES		8192U
#define PEAK			12000

enum { ENGINE, SIREN, DRUM, SOURCES };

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

static sort_list_t _sort_lists[SORT_LISTS];
/* render_mesh_xform's rule: a matrix stays until render_end. */
static fix16_mat43_t _worlds[SOURCES + 1 + POSTS];

static int16_t _buzz[PERIOD + 1] __aligned(4);
static int16_t _whistle[PERIOD + 1] __aligned(4);
static int16_t _beat[BEAT_SAMPLES] __aligned(4);
static scsp_sound_sample_t _samples[SOURCES];

static scsp_place_listener_t _listener;
static scsp_place_source_t _places[SOURCES];
static int32_t _heading;
static int32_t _x;
static int32_t _z;
static bool _doppler = true;
static input_buttons_t _held_before;

static void
_sounds_make(void)
{
	for (uint32_t i = 0; i <= PERIOD; i++) {
		const uint32_t at = i % PERIOD;

		_buzz[i] = (int16_t)((((int32_t)at * (2 * PEAK)) / (int32_t)PERIOD) - PEAK);
		_whistle[i] = (int16_t)fix16_int32_to(fix16_mul(FIX16(PEAK), fix16_sin((angle_t)(at * (0x10000U / PERIOD)))));
	}
	/* A low tone that dies away in the first half, then nothing: the loop beats. */
	for (uint32_t i = 0; i < (BEAT_SAMPLES / 2); i++) {
		const int32_t left = (int32_t)((BEAT_SAMPLES / 2) - i);
		const int32_t wave = fix16_int32_to(fix16_mul(FIX16(PEAK), fix16_sin((angle_t)((i % 256) * 256))));

		_beat[i] = (int16_t)((wave * left) / (int32_t)(BEAT_SAMPLES / 2));
	}
}

static void
_sounds_start(void)
{
	/* The sound's own level and pitch, what each has from the near distance. */
	static const scsp_sound_play_t own[SOURCES] = {
		{ .oct = -2, .level = 16, .loop = true },
		{ .level = 24, .loop = true },
		{ .oct = -1, .level = 0, .loop = true }
	};

	scsp_sound_init();
	(void)scsp_sound_sample_load(&_samples[ENGINE], _buzz, PERIOD + 1, false);
	(void)scsp_sound_sample_load(&_samples[SIREN], _whistle, PERIOD + 1, false);
	(void)scsp_sound_sample_load(&_samples[DRUM], _beat, BEAT_SAMPLES, false);

	for (uint32_t i = 0; i < SOURCES; i++) {
		_places[i].slot = (uint8_t)i;
		_places[i].near_distance = FIX16(20.0);
		_places[i].far_distance = FIX16(400.0);
		(void)scsp_place_source_play(&_listener, &_places[i], &_samples[i], &own[i]);
		scsp_sound_sync();
	}
}

static void
_pad_read(void)
{
	input_update();

	const input_device_t * const pad = input_find(1, 0);
	const input_buttons_t held = (pad != NULL) ? pad->held : 0;
	const input_buttons_t pressed = held & ~_held_before;

	_held_before = held;
	if ((held & INPUT_LEFT) != 0) {
		_heading = (_heading + TURN_STEP) % 360;
	}
	if ((held & INPUT_RIGHT) != 0) {
		_heading = (_heading + 360 - TURN_STEP) % 360;
	}

	const angle_t heading = (angle_t)((_heading * 0x10000) / 360);
	const int32_t way = ((held & INPUT_UP) != 0) - ((held & INPUT_DOWN) != 0);

	_x += way * WALK_STEP * fix16_sin(heading);
	_z += way * WALK_STEP * fix16_cos(heading);
	if ((pressed & INPUT_B) != 0) {
		_doppler = !_doppler;
	}
}

/* You, and the camera behind you. */
static void
_listener_place(void)
{
	const angle_t heading = (angle_t)((_heading * 0x10000) / 360);
	const fix16_t ahead_x = fix16_sin(heading);
	const fix16_t ahead_z = fix16_cos(heading);

	_listener.position = (fix16_vec3_t) { .x = _x, .y = 0, .z = _z };
	/* The right of the screen: with the camera below, it is -X when you look along +Z. */
	_listener.right = (fix16_vec3_t) { .x = -ahead_z, .y = 0, .z = ahead_x };
	_listener.sound_speed = _doppler ? FIX16(SPEED_OF_SOUND) : 0;

	const camera_t camera = {
		.position = {
			.x = _x - (ahead_x * CAMERA_BACK),
			.y = FIX16(CAMERA_HEIGHT),
			.z = _z - (ahead_z * CAMERA_BACK)
		},
		.target = { .x = _x, .y = 0, .z = _z },
		/* With this up the model's +Y is up the screen (viewer/view.h) */
		.up = { .x = 0, .y = FIX16(-1.0), .z = 0 }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);
}

/* Each source's place at a field, and its velocity from where it was a field before. */
static void
_sources_move(uint32_t field)
{
	const angle_t turn = (angle_t)(((field % ENGINE_FIELDS) * 0x10000U) / ENGINE_FIELDS);
	const fix16_vec3_t places[SOURCES] = {
		{ .x = ENGINE_RADIUS * fix16_sin(turn), .y = 0, .z = ENGINE_RADIUS * fix16_cos(turn) },
		{
			.x = FIX16(SIREN_SIDE), .y = 0,
			.z = FIX16(SIREN_REACH) - (fix16_int32_from((int32_t)(field % SIREN_FIELDS)) * ((2 * SIREN_REACH) / SIREN_FIELDS))
		},
		{ .x = FIX16(-DRUM_DISTANCE), .y = 0, .z = FIX16(DRUM_DISTANCE / 2) }
	};

	for (uint32_t i = 0; i < SOURCES; i++) {
		fix16_vec3_t velocity = {
			.x = (places[i].x - _places[i].position.x) * FIELD_RATE,
			.y = 0,
			.z = (places[i].z - _places[i].position.z) * FIELD_RATE
		};

		/* The siren's way back to its start is no speed. */
		if (i == SIREN && (field % SIREN_FIELDS) == 0) {
			velocity = _places[i].velocity;
		}
		_places[i].position = places[i];
		_places[i].velocity = velocity;
	}
}

static void
_mesh_draw(uint32_t matrix, const mesh_t *mesh, fix16_t x, fix16_t y, fix16_t z)
{
	fix16_mat43_identity(&_worlds[matrix]);
	_worlds[matrix].translation = (fix16_vec3_t) { .x = x, .y = y, .z = z };
	render_mesh_xform(mesh, &_worlds[matrix]);
}

static void
_scene_draw(void)
{
	static const mesh_t * const blocks[SOURCES] = { &engine, &siren, &drum };

	_mesh_draw(0, &listener, _x, 0, _z);
	for (uint32_t i = 0; i < SOURCES; i++) {
		_mesh_draw(1 + i, blocks[i], _places[i].position.x, 0, _places[i].position.z);
	}
	/* Posts, so that turning and walking are seen. */
	for (uint32_t i = 0; i < POSTS; i++) {
		_mesh_draw(1 + SOURCES + i, &post, FIX16(((int32_t)(i % 4) * POST_SPACING) - 75), FIX16(-10),
		    FIX16(((int32_t)(i / 4) * POST_SPACING) - 75));
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 3, 4, 8));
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
	/* One drawing a list (#890) */
	vdp1_sync_interval_set(-1);
	gst_set(VDP1_VRAM(GST_VRAM));
	render_perspective_set(FOV_ANGLE);
	/* The far plane at four view distances, some 700 units: the drum and the siren go past one. */
	render_far_level_set(2);
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	render_flags_set(RENDER_FLAGS_FLAT_LIGHTING);

	const fix16_vec3_t direction = { .x = FIX16(0.48), .y = FIX16(-0.6), .z = FIX16(-0.64) };

	light_dir_set(0, &direction);
	light_color_set(0, RGB1555(1, 24, 23, 20));
	light_toggle(0, true);

	input_init();
	_sounds_make();
	_listener_place();
	_sources_move(0);
	_sources_move(1);
	_sounds_start();

	uint32_t field = 1;

	while (true) {
		_pad_read();
		_listener_place();
		_sources_move(++field);
		/* The frame's changes in one command; a queue still full keeps them for the next. */
		(void)scsp_place_sources_update(&_listener, _places, SOURCES);
		_scene_draw();
		render_end();

		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}
}
