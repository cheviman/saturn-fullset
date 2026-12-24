/**
 *    Name:         scenes.c
 *    Description:  The benchmark's four drawn scenes (#698), on our libraries alone and our own assets (sdk/ASSETS.md):
 *                  libmic3d draws them all, liblayer2d's texture cache keeps the texture scene's pictures. bench.h has
 *                  what each one is for and its values.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: the texture scene by a texture set, BENCH_TEX_SET, #700)
 *    Author:       Sebastian Toyos
 *
 *    The 3D tech demo's own source is part of this one (below), with its main and its user_init renamed and never
 *    called: so the mixed scene is the demo's valley, its lights, its sky and its camera by construction, a change of
 *    the demo's reaches the benchmark, and one that can't stops the build. Its models are the cpu scene's too.
 */

#define main demo3d_main
#define user_init demo3d_user_init
#include "../../samples/demo3d/main.c"
#undef main
#undef user_init

#include <string.h>

#include <mm/lwram.h>
#include <mic3d/texture_set.h>
#include <texture_cache.h>

#include "bench.h"
#include "scene.h"

// A textured quad's words, as satasset's mesh format writes them for a 16-bit colour texture (the viewer's model): the
// distorted sprite, end codes off, colour mode 5 (ST-013-R3 §6.2 and §6.3).
#define SPRITE_CONTROL		0x1002
#define SPRITE_DRAW_MODE	0x00A8

// The sort lists' far level is the demo's for every scene, so its own is set once.
#define ANGLE_TURN		0x10000

// The meshes a scene draws, with their world matrices, which libmic3d reads until render_end.
#define MESHES_MAX		BENCH_CPU_MESHES
static const mesh_t *_meshes[MESHES_MAX];
static fix16_mat43_t _placed[MESHES_MAX];
static uint32_t _meshes_count;

// Quads, a mesh each: the fill's layers, and the drum's pictures, each of them with its texture's slot.
static const polygon_t _quad_polygon = {
	.flags = { .sort_type = SORT_TYPE_CENTER, .plane_type = PLANE_TYPE_DOUBLE, .use_texture = true },
	.indices = { .p = { 0, 1, 2, 3 } }
};
static attribute_t _quad_attributes[BENCH_TEX_PICTURES];
static texture_t _textures[BENCH_TEX_PICTURES];

static fix16_vec3_t _fill_points[BENCH_FILL_LAYERS][4];
static mesh_t _fill_quads[BENCH_FILL_LAYERS];

static fix16_vec3_t _picture_points[BENCH_TEX_ROWS][4];
static mesh_t _picture_quads[BENCH_TEX_PICTURES];

// The pictures, in low work RAM: the SCU's DMA doesn't reach it, so the CPU copies them.
static uint16_t *_pictures;
static texture_cache_entry_t _cache_entries[BENCH_TEX_PICTURES];
static texture_cache_t _cache;
// BENCH_TEX_SET=1 keeps them with libmic3d's texture set (#700) instead, with no cap a frame, so that its pictures are
// the same: bench.py build/sdk --scene texture --define scenes.c:BENCH_TEX_SET=1 is what the set costs over the cache.
#ifndef BENCH_TEX_SET
#define BENCH_TEX_SET		0
#endif
#if BENCH_TEX_SET
static texture_set_t _set;
static texture_set_entry_t _set_entries[BENCH_TEX_PICTURES];
static texture_source_t _sources[BENCH_TEX_PICTURES];
static texture_need_t _needs[BENCH_TEX_PICTURES];
#endif

static vdp1_vram_partitions_t _vram;
// The demo's clock a frame of the bench, in fields (bench.h's mixed).
#define MIXED_CLOCK(frame)	(((frame) * (DEMO_PATH_TURN / DEMO_PATH_STEP)) / BENCH_FRAMES)

void
bench_scenes_mode_set(void)
{
	demo3d_user_init();
}

static uint16_t *
_picture(uint32_t picture)
{
	return &_pictures[picture * (BENCH_TEX_BYTES / sizeof(uint16_t))];
}

// A picture told from every other by its colours and by the bars its number's bits draw, with a frame round it.
static void
_picture_make(uint32_t picture)
{
	uint16_t *dot = _picture(picture);

	for (uint32_t y = 0; y < BENCH_TEX_SIDE; y++) {
		for (uint32_t x = 0; x < BENCH_TEX_SIDE; x++) {
			const bool rim = (x < 2) || (y < 2) || (x >= (BENCH_TEX_SIDE - 2)) || (y >= (BENCH_TEX_SIDE - 2));
			const bool bar = ((picture >> (x / 8)) & 1) != 0;
			const uint32_t r = (picture * 7) & 31;
			const uint32_t g = (y / 2) & 31;
			const uint32_t b = bar ? 28 : ((x / 4) & 15);

			*dot++ = rim ? RGB1555(1, 31, 31, 31).raw : RGB1555(1, r, g, b).raw;
		}
	}
}

static void
_quad_set(mesh_t *mesh, const fix16_vec3_t *points, uint32_t slot)
{
	_quad_attributes[slot].control.raw = SPRITE_CONTROL;
	_quad_attributes[slot].draw_mode.raw = SPRITE_DRAW_MODE;
	_quad_attributes[slot].texture_slot = slot;

	mesh->points = points;
	mesh->points_count = 4;
	mesh->polygons = &_quad_polygon;
	mesh->attributes = &_quad_attributes[slot];
	mesh->polygons_count = 1;
}

// A quad's four corners in its own axes, the texture's top left first and clockwise as it is drawn: the demo's camera
// draws +Y up.
static void
_quad_points_set(fix16_vec3_t *points, fix16_t half_x, fix16_t half_y, fix16_t y)
{
	const fix16_vec3_t corners[4] = {
		{ .x = -half_x, .y = y + half_y, .z = 0 },
		{ .x = half_x, .y = y + half_y, .z = 0 },
		{ .x = half_x, .y = y - half_y, .z = 0 },
		{ .x = -half_x, .y = y - half_y, .z = 0 }
	};

	memcpy(points, corners, sizeof(corners));
}

void
bench_text_init(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_vdp2_background_set(RGB1555(1, DEMO_TEXT_BACK_R, DEMO_TEXT_BACK_G, DEMO_TEXT_BACK_B));
	dbgio_dev_font_load();
}

void
bench_scenes_init(void)
{
	// The demo's own start (its main), without its text and its pad.
	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp1_sync_interval_set(DEMO_VDP1_INTERVAL);
	vdp2_sprite_priority_set(0, DEMO_SPRITE_PRIORITY);
	_sky_set();
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	render_perspective_set(DEMO_FOV_ANGLE);
	render_near_level_set(DEMO_NEAR_LEVEL);
	render_far_level_set(DEMO_FAR_LEVEL);
	render_sort_depth_set(_sort_lists, DEMO_SORT_LIST_COUNT);
	gst_set(VDP1_VRAM(DEMO_GST_VRAM));
	render_depth_cue_set(VDP1_VRAM(DEMO_CUE_VRAM), DEMO_CUE_COUNT, _fix16_whole(DEMO_CUE_NEAR),
	    _fix16_whole(DEMO_CUE_FAR));
	_lights_set();
	render_cpus_set(RENDER_CPUS_SPLIT);

	// The demo's cull and its models' spheres, while they are its own: where libmic3d does it (#870) DEMO_CULL_NEAR is
	// gone, and the scene is drawn as the demo draws it either way.
#ifdef DEMO_CULL_NEAR
	for (uint32_t t = 0; t < DEMO_GROUND_TILES; t++) {
		_model_make(&_ground[t], _ground_sources[t]);
	}
	_model_make(&_obelisk, &obelisk);
	_model_make(&_pyramid, &pyramid);
	_model_make(&_ring, &ring);
	_model_make(&_crystal, &crystal);
#endif

	vdp1_vram_partitions_get(&_vram);

	for (uint32_t layer = 0; layer < BENCH_FILL_LAYERS; layer++) {
		const int32_t distance = BENCH_FILL_FAR - (layer * BENCH_FILL_STEP);
		const int32_t dots_x = BENCH_FILL_HALF_X - (layer * BENCH_FILL_SHRINK_X);
		const int32_t dots_y = BENCH_FILL_HALF_Y - (layer * BENCH_FILL_SHRINK_Y);

		_quad_points_set(_fill_points[layer], _fix16_whole((dots_x * distance) / BENCH_EYE_DOTS),
		    _fix16_whole((dots_y * distance) / BENCH_EYE_DOTS), 0);
		_quad_set(&_fill_quads[layer], _fill_points[layer], layer);
	}
	for (uint32_t row = 0; row < BENCH_TEX_ROWS; row++) {
		_quad_points_set(_picture_points[row], _fix16_whole(BENCH_TEX_HALF), _fix16_whole(BENCH_TEX_HALF),
		    _fix16_whole(((int32_t)row - (BENCH_TEX_ROWS / 2)) * BENCH_TEX_STEP_Y));
	}
	for (uint32_t p = 0; p < BENCH_TEX_PICTURES; p++) {
		_quad_set(&_picture_quads[p], _picture_points[p % BENCH_TEX_ROWS], p);
	}

	_pictures = lwram_malloc(BENCH_TEX_PICTURES * BENCH_TEX_BYTES);
	assert(_pictures != NULL);
	for (uint32_t p = 0; p < BENCH_TEX_PICTURES; p++) {
		_picture_make(p);
	}
}

// The camera at the world's middle, looking along the angle: 0 is -Z, libmic3d's own.
static void
_camera_middle(angle_t yaw)
{
	camera_t camera = {
		.target = { .x = fix16_sin(yaw), .y = 0, .z = -fix16_cos(yaw) },
		.up = { .x = 0, .y = _fix16_whole(DEMO_UP_Y), .z = 0 }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);
}

// The demo's way with the two CPUs: a mesh of DEMO_SPLIT_POINTS points or more on both, the rest on the master.
static void
_mesh_draw(const mesh_t *mesh, const fix16_mat43_t *world, bench_drawn_t *drawn)
{
	render_cpus_set((mesh->points_count >= DEMO_SPLIT_POINTS) ? RENDER_CPUS_SPLIT : RENDER_CPUS_MASTER);
	render_mesh_xform(mesh, world);
	drawn->faces += mesh->polygons_count;
}

static void
_meshes_draw(bench_drawn_t *drawn)
{
	for (uint32_t i = 0; i < _meshes_count; i++) {
		_mesh_draw(_meshes[i], &_placed[i], drawn);
	}
}

static uint32_t
_vram_none(void)
{
	return 0;
}

// ---------- cpu ----------

static void
_cpu_start(void)
{
	render_flags_set(RENDER_FLAGS_FLAT_LIGHTING);
	_meshes_count = BENCH_CPU_MESHES;
}

static void
_cpu_place(uint32_t frame)
{
	_camera_middle(0);
	for (uint32_t i = 0; i < BENCH_CPU_MESHES; i++) {
		// Halves of a step from the middle, so the wall is even about it
		const int32_t column = (2 * (int32_t)(i % BENCH_CPU_COLUMNS)) - (BENCH_CPU_COLUMNS - 1);
		const int32_t row = (2 * (int32_t)(i / BENCH_CPU_COLUMNS)) - (BENCH_CPU_ROWS - 1);
		const angle_t turn = (angle_t)((i * BENCH_CPU_PHASE) + (frame * BENCH_CPU_SPIN));

		_meshes[i] = ((i % BENCH_CPU_RING_EVERY) == 0) ? &ring : &crystal;
		_world_yaw(&_placed[i], turn, _fix16_whole((column * BENCH_CPU_STEP_X) / 2),
		    _fix16_whole((row * BENCH_CPU_STEP_Y) / 2), _fix16_whole(-BENCH_CPU_DISTANCE));
		fix16_mat33_x_rotate(&_placed[i].rotation, turn, &_placed[i].rotation);
	}
}

// ---------- fill ----------

static void
_fill_start(void)
{
	render_flags_set(RENDER_FLAGS_NONE);
	// Every other picture's eighth: colours far apart
	for (uint32_t layer = 0; layer < BENCH_FILL_LAYERS; layer++) {
		uint8_t * const vram = (uint8_t *)_vram.texture_base + (layer * BENCH_TEX_BYTES);

		memcpy(vram, _picture(layer * (BENCH_TEX_PICTURES / BENCH_FILL_LAYERS)), BENCH_TEX_BYTES);
		_textures[layer].vram_index = TEXTURE_VRAM_INDEX(vram);
		_textures[layer].size = TEXTURE_SIZE(BENCH_TEX_SIDE, BENCH_TEX_SIDE);
	}
	tlist_set(_textures, BENCH_FILL_LAYERS);
	_meshes_count = BENCH_FILL_LAYERS;
}

static void
_fill_place(uint32_t frame)
{
	_camera_middle(0);
	for (uint32_t layer = 0; layer < BENCH_FILL_LAYERS; layer++) {
		const int32_t turn = (int32_t)((frame + 1) * (layer + 1) * BENCH_FILL_TURN);

		_meshes[layer] = &_fill_quads[layer];
		fix16_mat43_identity(&_placed[layer]);
		fix16_mat33_z_rotate(&_placed[layer].rotation, (angle_t)(((layer & 1) != 0) ? -turn : turn),
		    &_placed[layer].rotation);
		_placed[layer].translation.z = -_fix16_whole(BENCH_FILL_FAR - (layer * BENCH_FILL_STEP));
	}
}

static uint32_t
_fill_vram(void)
{
	return BENCH_FILL_LAYERS * BENCH_TEX_BYTES;
}

// ---------- mixed ----------

static void
_mixed_start(void)
{
	_cue_tables_put();
	render_flags_set(RENDER_FLAGS_FLAT_LIGHTING | RENDER_FLAGS_DEPTH_CUE);
}

static void
_mixed_place(uint32_t frame)
{
	_camera_place(MIXED_CLOCK(frame));
	_scene_place(MIXED_CLOCK(frame));
}

static void
_mixed_draw(bench_drawn_t *drawn)
{
	for (uint32_t i = 0; i < DEMO_MESHES; i++) {
#ifdef DEMO_CULL_NEAR
		if (_model_seen(_draw_models[i], &_worlds[i])) {
			_mesh_draw(_draw_models[i]->mesh, &_worlds[i], drawn);
		} else {
			// Sent to the cull, which is the demo's here and libmic3d's later: the same count both ways
			drawn->faces += _draw_models[i]->mesh->polygons_count;
		}
#else
		_mesh_draw(_draw_models[i], &_worlds[i], drawn);
#endif
	}
}

static uint32_t
_mixed_vram(void)
{
	return DEMO_CUE_COUNT * sizeof(vdp1_gouraud_table_t);
}

// ---------- texture ----------

static uint32_t _drum_column;

static void
_texture_start(void)
{
	render_flags_set(RENDER_FLAGS_NONE);
	for (uint32_t p = 0; p < BENCH_TEX_PICTURES; p++) {
		_textures[p].size = TEXTURE_SIZE(BENCH_TEX_SIDE, BENCH_TEX_SIDE);
	}
#if BENCH_TEX_SET
	for (uint32_t p = 0; p < BENCH_TEX_PICTURES; p++) {
		_sources[p] = (texture_source_t){ .data = _picture(p), .size = BENCH_TEX_BYTES };
		mesh_bound_make(&_picture_quads[p]);
		(void)texture_needs_make(&_picture_quads[p], &_needs[p], 1);
	}
	const texture_set_config_t config = {
		.vram = _vram.texture_base, .vram_size = _vram.texture_size,
		.textures = _textures, .sources = _sources, .entries = _set_entries, .records = _cache_entries,
		.count = BENCH_TEX_PICTURES
	};
	const int made = texture_set_init(&_set, &config);
	assert(made == 0);
	(void)made;
#else
	texture_cache_init(&_cache, _vram.texture_base, _vram.texture_size, _cache_entries, BENCH_TEX_PICTURES,
	    TEXTURE_CACHE_KEPT_FRAMES_DEFAULT);
#endif
	tlist_set(_textures, BENCH_TEX_PICTURES);
}

static void
_texture_place(uint32_t frame)
{
	const angle_t column_turn = (angle_t)(ANGLE_TURN / BENCH_TEX_COLUMNS);

	// The camera looks at the middle one of the columns seen
	_drum_column = frame % BENCH_TEX_COLUMNS;
	_camera_middle((angle_t)(_drum_column * column_turn));

	for (uint32_t seen = 0; seen < BENCH_TEX_SEEN; seen++) {
		const uint32_t column = (_drum_column + BENCH_TEX_COLUMNS + seen - (BENCH_TEX_SEEN / 2)) % BENCH_TEX_COLUMNS;
		const angle_t at = (angle_t)(column * column_turn);

		// Facing the middle: the quad's own +Z turned to where the eye is
		_world_yaw(&_placed[seen], (angle_t)-at, fix16_mul(_fix16_whole(BENCH_TEX_RADIUS), fix16_sin(at)), 0,
		    -fix16_mul(_fix16_whole(BENCH_TEX_RADIUS), fix16_cos(at)));
	}
}

#if BENCH_TEX_SET
static void
_texture_draw(bench_drawn_t *drawn)
{
	uint32_t pictures[BENCH_TEX_SEEN];

	for (uint32_t seen = 0; seen < BENCH_TEX_SEEN; seen++) {
		pictures[seen] = ((_drum_column + BENCH_TEX_COLUMNS + seen - (BENCH_TEX_SEEN / 2)) % BENCH_TEX_COLUMNS) *
		    BENCH_TEX_ROWS;
	}

	texture_set_frame_begin(&_set);
	for (uint32_t seen = 0; seen < BENCH_TEX_SEEN; seen++) {
		for (uint32_t p = pictures[seen]; p < (pictures[seen] + BENCH_TEX_ROWS); p++) {
			(void)texture_set_mesh_need(&_set, &_picture_quads[p], &_needs[p], 1, &_placed[seen]);
		}
	}
	texture_set_frame_load(&_set);
	drawn->uploaded += texture_set_stats_get(&_set)->loaded_bytes;
	for (uint32_t seen = 0; seen < BENCH_TEX_SEEN; seen++) {
		for (uint32_t p = pictures[seen]; p < (pictures[seen] + BENCH_TEX_ROWS); p++) {
			_mesh_draw(&_picture_quads[p], &_placed[seen], drawn);
		}
	}
}

static uint32_t
_texture_vram(void)
{
	return _set.cache.bytes_used;
}
#else
static void
_texture_draw(bench_drawn_t *drawn)
{
	texture_cache_frame_next(&_cache);
	for (uint32_t seen = 0; seen < BENCH_TEX_SEEN; seen++) {
		const uint32_t column = (_drum_column + BENCH_TEX_COLUMNS + seen - (BENCH_TEX_SEEN / 2)) % BENCH_TEX_COLUMNS;

		for (uint32_t row = 0; row < BENCH_TEX_ROWS; row++) {
			const uint32_t picture = (column * BENCH_TEX_ROWS) + row;
			texture_cache_entry_t *entry = texture_cache_find(&_cache, picture, 0, 0);

			if (entry == NULL) {
				entry = texture_cache_add(&_cache, picture, 0, 0, BENCH_TEX_BYTES);
				assert(entry != NULL);
				memcpy(entry->vram, _picture(picture), BENCH_TEX_BYTES);
				drawn->uploaded += BENCH_TEX_BYTES;
			}
			_textures[picture].vram_index = TEXTURE_VRAM_INDEX(entry->vram);
			_mesh_draw(&_picture_quads[picture], &_placed[seen], drawn);
		}
	}
}

static uint32_t
_texture_vram(void)
{
	return _cache.bytes_used;
}
#endif

const bench_scene_t bench_scenes[] = {
	[BENCH_SCENE_CPU] = { _cpu_start, _cpu_place, _meshes_draw, _vram_none },
	[BENCH_SCENE_FILL] = { _fill_start, _fill_place, _meshes_draw, _fill_vram },
	[BENCH_SCENE_MIXED] = { _mixed_start, _mixed_place, _mixed_draw, _mixed_vram },
	[BENCH_SCENE_TEXTURE] = { _texture_start, _texture_place, _texture_draw, _texture_vram }
};
