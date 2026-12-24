/**
 *    Name:         point.c
 *    Description:  The test disc of the point lights (#958): a room with baked light and lamps that change, and a ball
 *                  under a sun, lit by light_mesh_update at known places. It leaves every face's table for each place
 *                  and the ticks with 0, 1 and 3 moving lights, which point.py checks and prints.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include <string.h>
#include "lamps_room.h"
#include "point_ball.h"
#include "point.h"

#ifdef MIC3D_POINT_CONTROL
#define POINT_TITLE "mic3d_point 0.1.0 (#958) CONTROL"
#define LIGHT_OFF POINT_CONTROL_OFF
#else
#define POINT_TITLE "mic3d_point 0.1.0 (#958)"
#define LIGHT_OFF 0
#endif

#ifndef MIC3D_POINT_REFUSED
#define MIC3D_POINT_REFUSED 0
#endif

// The back screen's colour word, the last word of bank B1 (main.c's BACK_VRAM).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + POINT_RECORD_OFFSET))
#define SPRITE_PRIORITY 6
#define SORT_LISTS 512
#define FNV_OFFSET 0x811C9DC5UL
#define FNV_PRIME 0x01000193UL
#define LOOKUP_WORDS (LAMPS_ROOM_CHARACTERS_SIZE / sizeof(uint16_t))

// The discs that must stop on an assert, each asking for what a point light can't be on (mic3d.h).
#define REFUSED_PALETTE 1
#define REFUSED_LIGHTING 2
#define REFUSED_CUE 3

enum { ROOM, BALL };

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
static vdp1_gouraud_table_t _pool[POINT_POOL_TABLES];

static const int16_t _places[POINT_PLACES][POINT_PLACE_NUMBERS] = POINT_PLACE_LIST;

static fix16_mat43_t _worlds[POINT_MESHES];
static const mesh_t * const _meshes[POINT_MESHES] = { &lamps_room, &point_ball };
static light_mesh_t _lit[POINT_MESHES];
static light_point_t _lights[POINT_LIGHTS];

static attribute_t _room_attributes[LAMPS_ROOM_POLYGONS];
static uint32_t _room_weights[LIGHT_MESH_WEIGHTS(LAMPS_ROOM_POLYGONS, POINT_LIGHTS)];
static attribute_t _ball_attributes[POINT_BALL_POLYGONS];
static uint32_t _ball_weights[LIGHT_MESH_WEIGHTS(POINT_BALL_POLYGONS, POINT_LIGHTS)];
static vdp1_gouraud_table_t _ball_sun[POINT_BALL_POLYGONS];

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

static void
_words_copy(vdp1_vram_t to, const void *from, uint32_t size)
{
	for (uint32_t w = 0; w < (size / sizeof(uint16_t)); w++) {
		((volatile uint16_t *)to)[w] = ((const uint16_t *)from)[w];
	}
}

static void
_world_set(fix16_mat43_t *world, float turn_x, float turn_y, int32_t x, int32_t y, int32_t z)
{
	fix16_mat33_t turned;

	fix16_mat43_identity(world);
	fix16_mat33_x_rotate(&world->rotation, DEG2ANGLE(turn_x), &turned);
	fix16_mat33_y_rotate(&turned, DEG2ANGLE(turn_y), &world->rotation);
	world->translation.x = fix16_int32_from(x);
	world->translation.y = fix16_int32_from(y);
	world->translation.z = fix16_int32_from(z);
}

static vdp1_vram_t
_tables_of(uint32_t m)
{
	return VDP1_VRAM(POINT_VRAM_TABLES + (m * POINT_VRAM_TABLES_STRIDE));
}

static void
_light_put(light_point_t *light, uint32_t place)
{
	const int16_t * const numbers = _places[place];

	light->position.x = fix16_int32_from(numbers[0] + LIGHT_OFF);
	light->position.y = fix16_int32_from(numbers[1]);
	light->position.z = fix16_int32_from(numbers[2]);
	light->reach = fix16_int32_from(numbers[3]);
	light->color = RGB1555(1, numbers[4], numbers[5], numbers[6]);
}

static void
_frame_show(void)
{
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();
}

static uint32_t
_list_hash(void)
{
	const uint32_t count = render_cmdt_count_get() * (sizeof(vdp1_cmdt_t) / sizeof(uint32_t));
	const uint32_t * const words = (const uint32_t *)&_cmdts;
	uint32_t hash = FNV_OFFSET;

	for (uint32_t w = 0; w < count; w++) {
		hash = (hash ^ words[w]) * FNV_PRIME;
	}

	return hash;
}

// A frame of both meshes, plain or lit, and its times added to three words: the master's, the update's and the slave's.
static void
_scene_time(uint32_t *times, uint32_t lights, bool plain)
{
	cpu_perf_t whole;
	cpu_perf_t update;

	cpu_perf_clear(&whole);
	cpu_perf_clear(&update);
	cpu_perf_start(&whole);
	if (!plain) {
		cpu_perf_start(&update);
		for (uint32_t m = 0; m < POINT_MESHES; m++) {
			(void)light_mesh_update(&_lit[m], &_worlds[m], _lights, (1UL << lights) - 1);
		}
		cpu_perf_stop(&update);
	}
	for (uint32_t m = 0; m < POINT_MESHES; m++) {
		if (plain) {
			render_mesh_xform(_meshes[m], &_worlds[m]);
		} else {
			light_mesh_xform(&_lit[m], &_worlds[m]);
		}
	}
	render_end();
	cpu_perf_stop(&whole);

	times[0] += cpu_perf_ticks_get(&whole);
	times[1] += cpu_perf_ticks_get(&update);
	times[2] += cpu_perf_ticks_get(render_slave_perf_get());
	_frame_show();
}

// The scenes: 0 is with no light_mesh_t, and the others with 0, 1 and 3 lights, each going round where it was put.
static void
_scenes_time(uint32_t *times)
{
	static const uint8_t lights[POINT_SCENES] = { 0, 0, 1, POINT_LIGHTS };

	for (uint32_t c = 0; c < POINT_CPUS; c++) {
		render_cpus_set((c == 0) ? RENDER_CPUS_MASTER : RENDER_CPUS_SPLIT);
		for (uint32_t s = 0; s < POINT_SCENES; s++) {
			uint32_t sums[3] = { 0, 0, 0 };

			for (uint32_t i = 0; i < (POINT_TIMED + 2); i++) {
				for (uint32_t l = 0; l < POINT_LIGHTS; l++) {
					const angle_t angle = DEG2ANGLE(360.0f / POINT_TIMED) * i;

					_light_put(&_lights[l], l);
					_lights[l].position.x += 8 * fix16_cos(angle);
					_lights[l].position.y += 8 * fix16_sin(angle);
				}
				_scene_time(sums, lights[s], s == 0);
				// The first frame fills the caches, and the slave's time is the frame's before
				if (i == 1) {
					sums[0] = 0;
					sums[1] = 0;
					sums[2] = 0;
				}
			}
			for (uint32_t w = 0; w < 3; w++) {
				*times++ = sums[w] / POINT_TIMED;
			}
		}
	}
	render_cpus_set(RENDER_CPUS_MASTER);
}

// The tables the last update timed wrote.
static uint32_t _written;

static uint32_t
_update_ticks(uint32_t m)
{
	cpu_perf_t time;

	cpu_perf_clear(&time);
	cpu_perf_start(&time);
	_written = light_mesh_update(&_lit[m], &_worlds[m], _lights, 1);
	cpu_perf_stop(&time);

	return cpu_perf_ticks_get(&time);
}

// What one update costs a mesh (point.h): the light by the mesh's own centre, or as far as it is asked.
static void
_costs_time(uint32_t m, uint32_t *costs)
{
	const mesh_bound_t * const bound = &_meshes[m]->bound;
	fix16_vec3_t center;

	fix16_mat43_pos3_mul(&_worlds[m], &bound->center, &center);

	// A second time each, the first having put the code in the cache
	for (uint32_t i = 0; i < 2; i++) {
		_light_put(&_lights[0], 0);
		_lights[0].color = RGB1555(1, 0, 0, 0);
		(void)_update_ticks(m);
		_lights[0].color = RGB1555(1, 31, 31, 31);

		_lights[0].position = center;
		_lights[0].position.x += (2 * bound->radius) + _lights[0].reach;
		costs[0] = _update_ticks(m);

		// Past the last point, whose spheres still meet: a reach of a unit, half of one out of the sphere
		_lights[0].reach = FIX16(1.0);
		_lights[0].position.x = center.x + bound->radius + FIX16(0.5);
		costs[2] = _update_ticks(m);
		costs[1] = _update_ticks(m);

		// The room's middle, whose faces look in, and beside the ball, whose faces look out
		_lights[0].reach = 4 * bound->radius;
		_lights[0].position = center;
		_lights[0].position.y += (m == ROOM) ? (bound->radius / 4) : (2 * bound->radius);
		costs[3] = _update_ticks(m);
		_lights[0].color = RGB1555(1, 31, 16, 8);
		costs[4] = _update_ticks(m);
		costs[5] = _written;
	}
	_lights[0].color = RGB1555(1, 0, 0, 0);
	(void)_update_ticks(m);
}

static volatile uint32_t *
_vectors_record(volatile uint32_t *to, const fix16_vec3_t *vectors, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		*to++ = vectors[i].x;
		*to++ = vectors[i].y;
		*to++ = vectors[i].z;
	}

	return to;
}

static volatile uint32_t *
_mesh_record(volatile uint32_t *to, const mesh_t *mesh, const vdp1_gouraud_table_t *gourauds, bool own)
{
	*to++ = mesh->points_count;
	*to++ = mesh->polygons_count;
	*to++ = (mesh->normals != NULL);
	to = _vectors_record(to, mesh->points, mesh->points_count);
	if (mesh->normals != NULL) {
		to = _vectors_record(to, mesh->normals, mesh->points_count);
	}
	for (uint32_t f = 0; f < mesh->polygons_count; f++) {
		const uint16_t * const corners = mesh->polygons[f].indices.p;
		const attribute_t * const attribute = &mesh->attributes[f];
		const rgb1555_t * const base = gourauds[own ? f : attribute->shading_slot].colors;

		*to++ = ((uint32_t)corners[0] << 16) | corners[1];
		*to++ = ((uint32_t)corners[2] << 16) | corners[3];
		*to++ = ((uint32_t)attribute->draw_mode.raw << 16) | attribute->shading_slot;
		*to++ = ((uint32_t)base[0].raw << 16) | base[1].raw;
		*to++ = ((uint32_t)base[2].raw << 16) | base[3].raw;
	}

	return to;
}

// The room's attributes and textures at their places in VRAM: satasset's are the program's to change.
static void
_meshes_place(void)
{
	_words_copy(VDP1_VRAM(POINT_VRAM), lamps_room_characters, LAMPS_ROOM_CHARACTERS_SIZE);
	_words_copy(VDP1_VRAM(POINT_VRAM_GOURAUDS), lamps_room_gourauds, sizeof(lamps_room_gourauds));
	tlist_mesh_place(lamps_room_textures, LAMPS_ROOM_TEXTURES, lamps_room_attributes, LAMPS_ROOM_POLYGONS,
	    VDP1_VRAM(POINT_VRAM), 0);
	tlist_set(lamps_room_textures, LAMPS_ROOM_TEXTURES);
	gst_set(VDP1_VRAM(POINT_VRAM_GOURAUDS));
	light_gst_set(_pool, POINT_POOL_TABLES, VDP1_VRAM(POINT_VRAM_POOL));

	_world_set(&_worlds[ROOM], POINT_ROOM_TURN_X, POINT_ROOM_TURN_Y, POINT_ROOM_X, POINT_ROOM_Y, POINT_ROOM_Z);
	_world_set(&_worlds[BALL], POINT_BALL_TURN_X, POINT_BALL_TURN_Y, POINT_BALL_X, POINT_BALL_Y, POINT_BALL_Z);

#if MIC3D_POINT_REFUSED == REFUSED_PALETTE
	lamps_room_attributes[0].draw_mode.color_mode = VDP1_CMDT_CM_CB_256;
#endif
	light_mesh_init(&_lit[ROOM], &lamps_room, lamps_room_gourauds, _room_attributes, _room_weights, POINT_LIGHTS,
	    _tables_of(ROOM));
	light_mesh_init(&_lit[BALL], &point_ball, NULL, _ball_attributes, _ball_weights, POINT_LIGHTS, _tables_of(BALL));
}

void
main(void)
{
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	vdp1_env_set(&env);
	vdp1_sync_interval_set(-1);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H" POINT_TITLE);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	camera_type_set(CAMERA_TYPE_ORTHOGRAPHIC);
	render_orthographic_set(FIX16((float)(POINT_SCREEN_WIDTH * POINT_SCREEN_WIDTH) / POINT_SCREEN_HEIGHT));
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	cpu_perf_init();
	_meshes_place();

#if MIC3D_POINT_REFUSED == REFUSED_LIGHTING
	render_enable(RENDER_FLAGS_LIGHTING);
	light_mesh_xform(&_lit[ROOM], &_worlds[ROOM]);
#elif MIC3D_POINT_REFUSED == REFUSED_CUE
	render_enable(RENDER_FLAGS_DEPTH_CUE);
	light_mesh_xform(&_lit[ROOM], &_worlds[ROOM]);
#endif

	uint32_t times[3 * POINT_SCENES * POINT_CPUS];
	uint32_t costs[POINT_MESHES][POINT_COSTS];
	uint32_t hashes[2];

	// No light on: the commands are the plain meshes'
	render_mesh_xform(_meshes[ROOM], &_worlds[ROOM]);
	render_mesh_xform(_meshes[BALL], &_worlds[BALL]);
	render_end();
	hashes[0] = _list_hash();
	_frame_show();
	light_mesh_xform(&_lit[ROOM], &_worlds[ROOM]);
	light_mesh_xform(&_lit[BALL], &_worlds[BALL]);
	render_end();
	hashes[1] = _list_hash();
	_frame_show();

	_scenes_time(times);
	for (uint32_t m = 0; m < POINT_MESHES; m++) {
		_costs_time(m, costs[m]);
	}

	// The sun, under the ball's point lights
	const fix16_vec3_t sun = { POINT_SUN_X * 256, POINT_SUN_Y * 256, POINT_SUN_Z * 256 };
	const rgb1555_t sun_color = RGB1555(1, POINT_SUN_COLOR, POINT_SUN_COLOR, POINT_SUN_COLOR);

	light_dir_set(0, &sun);
	light_color_set(0, sun_color);
	light_toggle(0, true);
	light_mesh_base_lights_set(&_lit[BALL], &_worlds[BALL], _ball_sun);

	volatile uint32_t *to = &RECORD[POINT_TIMES_AT];

	for (uint32_t w = 0; w < (sizeof(times) / sizeof(times[0])); w++) {
		*to++ = times[w];
	}
	for (uint32_t m = 0; m < POINT_MESHES; m++) {
		for (uint32_t w = 0; w < POINT_COSTS; w++) {
			*to++ = costs[m][w];
		}
	}
	*to++ = hashes[0];
	*to++ = hashes[1];
	volatile uint32_t * const relit = to++;
	to = _mesh_record(to, &lamps_room, lamps_room_gourauds, false);
	to = _mesh_record(to, &point_ball, _ball_sun, true);

	for (uint32_t s = 0; s < POINT_STAGES; s++) {
		for (uint32_t l = 0; l < POINT_LIGHTS; l++) {
			// One light at a place, and in the last stage each at its own
			_light_put(&_lights[l], (s < POINT_PLACES) ? s : l);
			if ((s < POINT_PLACES) && (l != 0)) {
				_lights[l].color = RGB1555(1, 0, 0, 0);
			}
		}
		for (uint32_t m = 0; m < POINT_MESHES; m++) {
			const vdp1_vram_t tables = _tables_of(m);

			*to++ = light_mesh_update(&_lit[m], &_worlds[m], _lights, (1UL << POINT_LIGHTS) - 1);
			for (uint32_t w = 0; w < (_meshes[m]->polygons_count * 2); w++) {
				*to++ = ((volatile uint32_t *)tables)[w];
			}
		}
	}

	// And a lamp that changes, with the lights on
	lamp_group_set(lamps_room_lamps_torch, LAMPS_ROOM_LAMPS_TORCH_TABLES, VDP1_VRAM(POINT_VRAM), POINT_LEVEL_TORCH);

	uint32_t changed = 0;

	for (uint32_t w = 0; w < LOOKUP_WORDS; w++) {
		if (((volatile uint16_t *)VDP1_VRAM(POINT_VRAM))[w] != ((const uint16_t *)lamps_room_characters)[w]) {
			changed++;
		}
	}
	*relit = changed;

	static const char * const names[POINT_SCENES] = { "plain", "0 lights", "1 light", "3 lights" };

	dbgio_printf("\x1b[2;1H          master update  split  slave\n");
	for (uint32_t s = 0; s < POINT_SCENES; s++) {
		const uint32_t * const alone = &times[3 * s];
		const uint32_t * const split = &times[3 * (POINT_SCENES + s)];

		dbgio_printf("%-9s %6lu %6lu %6lu %6lu\n", names[s], (unsigned long)alone[0], (unsigned long)alone[1],
		    (unsigned long)split[0], (unsigned long)split[2]);
	}
	for (uint32_t m = 0; m < POINT_MESHES; m++) {
		dbgio_printf("%s far %lu still %lu none %lu all %lu colour %lu\n", (m == ROOM) ? "room" : "ball",
		    (unsigned long)costs[m][0], (unsigned long)costs[m][1], (unsigned long)costs[m][2],
		    (unsigned long)costs[m][3], (unsigned long)costs[m][4]);
	}
	dbgio_flush();
	RECORD[0] = POINT_DONE;

	while (true) {
		light_mesh_xform(&_lit[ROOM], &_worlds[ROOM]);
		light_mesh_xform(&_lit[BALL], &_worlds[BALL]);
		render_end();
		_frame_show();
		vdp2_sync();
		vdp2_sync_wait();
	}
}
