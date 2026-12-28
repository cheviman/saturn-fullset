/**
 *    Name:         main.c
 *    Description:  render_guard_set measured (#1124): a road of our own, long textured faces under, beside and behind
 *                  the camera, drawn with the limit at 1022 (the default), at 255 and at 160, which is the screen's
 *                  own side across and the least (the least down, 112, is then the limit there), from six places. Each place
 *                  takes the three limits in one of their six orders, so each limit takes every position, and each
 *                  time is the fourth of four equal frames'. The table on the screen, redone every pass, gives the
 *                  master's work, the VDP1's drawing, the slave's part and the commands, the mean of the six places;
 *                  the same rows are left in VDP2 VRAM for mic3d_guard.py. GUARD_HOLD draws one place at one limit
 *                  with a colour a face, for mic3d_guard.py to compare what is on the screen, in one of three scenes
 *                  (GUARD_SCENE): the depth cue and a half-transparent wall; the orthographic camera, the program's
 *                  Gouraud tables, a character's pieces and render_fixed_xform's list; and the lights, with pieces.
 *    Version:      0.2.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026 (0.2.0: the limits measured are 1022, 255 and the screen's own sides)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include <perf_meter.h>

#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x1FFFE)
#define BACK_COLOUR		RGB1555(1, 0, 0, 0)
#define SPRITE_PRIORITY		4

#define FOV_ANGLE		DEG2ANGLE(90.0f)
#define NEAR_LEVEL		6	// 1.25 units
#define FAR_LEVEL		2
#define SORT_LISTS		512

#define TEXTURE_SIDE		64
#define TEXTURES		2

// The still discs' scenes
#define SCENE_CUE		0
#define SCENE_LISTS		1
#define SCENE_LIGHTS		2

// The road: ground on both sides and a wall on each side of the camera, each in long pieces from behind the camera
// into the distance. The ground goes on behind the walls, so which face is on top shows.
#define STRIPS			8
#define STRIP_WIDTH		6
#define SEGMENTS		4
#define SEGMENT_LENGTH		32
#define NEAREST_Z		8	// behind the camera
#define WALL_X			7
#define WALL_HEIGHT		3

// The orthographic camera turns y over (render.c's __points_xform), the perspective one doesn't
#if defined(GUARD_HOLD) && (GUARD_SCENE == 1)
#define CAMERA_UP		FIX16(1.0f)
#else
#define CAMERA_UP		FIX16(-1.0f)
#endif
#define FACES			((STRIPS * SEGMENTS) + (2 * SEGMENTS))
#define POINTS			(FACES * 4)

// render_fixed_xform's: bands across, ahead of the camera
#define BANDS			3
#define BAND_POINTS		(BANDS * 4)
#define BAND_RED		6	// no other face's: mic3d_guard.py knows them by it

// VDP1 VRAM's Gouraud part: the pool of the tables libmic3d makes, then the program's
#define POOL_TABLES		768
#define CUE_LEVELS		8
#define CUE_FAR			FIX16(90.0f)
#define SUBDIVIDE_DISTANCE	FIX16(40.0f)
#define PIECES			2	// a side of the character
#define ORTHO_SCALE		FIX16(24.0f)

#define LIMITS			3
// Half the display's 320 dots: render_guard_set's least across, RENDER_GUARD_SCREEN's, by its number for the table
#define LIMIT_SCREEN		160
#define PLACES			6
#define SETTLE			4	// equal frames: the last is read

#define RECORD_MAGIC		0x47554152UL	// "GUAR"

/// mic3d_guard.py's.
typedef struct row {
	uint16_t limit;
	uint16_t commands;
	uint32_t master_us;
	uint32_t vdp1_us;
	uint32_t slave_us;
} row_t;

typedef struct record {
	uint32_t magic;
	uint32_t pass;
	row_t rows[LIMITS][PLACES];
} record_t;

#ifndef GUARD_HOLD
static volatile record_t * const _record = (volatile record_t *)VDP2_VRAM_ADDR(2, 0x18000);

static const uint16_t _limits[LIMITS] = { RENDER_GUARD_MAX, 255, LIMIT_SCREEN };

// The six orders of three, one a place
static const uint8_t _orders[PLACES][LIMITS] = {
	{ 0, 1, 2 }, { 2, 1, 0 }, { 1, 2, 0 }, { 0, 2, 1 }, { 2, 0, 1 }, { 1, 0, 2 }
};
#endif

// The camera's x, and how far it looks aside 10 units ahead, in units
static const int8_t _places[PLACES][2] = {
	{ 0, 0 }, { 3, -2 }, { -3, 2 }, { 0, 5 }, { 4, -6 }, { -4, 4 }
};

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
static texture_t _textures[TEXTURES];

static fix16_vec3_t _points[POINTS];
static fix16_vec3_t _normals[POINTS];
static polygon_t _polygons[FACES];
static attribute_t _attributes[FACES];
static mesh_t _mesh;

static void
_point_set(fix16_vec3_t *point, int32_t x, int32_t y, int32_t z)
{
	point->x = fix16_int32_from(x);
	point->y = fix16_int32_from(y);
	point->z = fix16_int32_from(z);
}

/// Face f, its corners A to D already set: in the timed discs one of the two characters, in the still ones a colour,
/// the ground's by a character of it where there are pieces.
static void
_face_set(uint32_t f, bool ground, uint32_t kind, rgb1555_t colour)
{
	_polygons[f].indices.p0 = (4 * f) + 0;
	_polygons[f].indices.p1 = (4 * f) + 1;
	_polygons[f].indices.p2 = (4 * f) + 2;
	_polygons[f].indices.p3 = (4 * f) + 3;
	_polygons[f].flags.sort_type = SORT_TYPE_CENTER;
	_polygons[f].flags.plane_type = PLANE_TYPE_DOUBLE;

	// The sorted list links one face to the next
	_attributes[f].control.link_type = LINK_TYPE_JUMP_ASSIGN;

#ifdef GUARD_HOLD
	const bool textured = ground && (GUARD_SCENE != SCENE_CUE);
#else
	const bool textured = true;

	(void)ground;
#endif

	_polygons[f].flags.use_texture = textured;

	if (textured) {
		_attributes[f].control.command = COMMAND_TYPE_DISTORTED_SPRITE;
		_attributes[f].draw_mode.color_mode = VDP1_CMDT_CM_RGB_32768;
		_attributes[f].texture_slot = (texture_slot_t)kind;
	} else {
		_attributes[f].control.command = COMMAND_TYPE_POLYGON;
		_attributes[f].palette_data.base_color = colour;
	}

#ifdef GUARD_HOLD
	// Each face's own table and normal, the same at its four corners: one colour a face, however it is cut
	if (GUARD_SCENE != SCENE_CUE) {
		_attributes[f].draw_mode.cc_mode = VDP1_CMDT_CC_GOURAUD;
	}

	if (GUARD_SCENE == SCENE_LISTS) {
		_attributes[f].shading_slot = (gst_slot_t)f;
	}

	for (uint32_t k = 0; k < 4; k++) {
		_normals[(4 * f) + k].x = fix16_sin(DEG2ANGLE(8.0f) * f);
		_normals[(4 * f) + k].y = fix16_cos(DEG2ANGLE(8.0f) * f);
		_normals[(4 * f) + k].z = FIX16(0.0f);
	}
#endif
}

static void
_mesh_make(void)
{
	uint32_t f = 0;

	for (uint32_t s = 0; s < SEGMENTS; s++) {
		const int32_t near = NEAREST_Z - (int32_t)(s * SEGMENT_LENGTH);
		const int32_t far = near - SEGMENT_LENGTH;

		for (uint32_t i = 0; i < STRIPS; i++, f++) {
			const int32_t left = (int32_t)(i * STRIP_WIDTH) - ((STRIPS * STRIP_WIDTH) / 2);

			_point_set(&_points[(4 * f) + 0], left, 0, far);
			_point_set(&_points[(4 * f) + 1], left + STRIP_WIDTH, 0, far);
			_point_set(&_points[(4 * f) + 2], left + STRIP_WIDTH, 0, near);
			_point_set(&_points[(4 * f) + 3], left, 0, near);
			_face_set(f, true, (i + s) & 1, RGB1555(1, 4 + (3 * i), 8 + (6 * s), 10));
		}

		for (uint32_t side = 0; side < 2; side++, f++) {
			const int32_t x = (side == 0) ? -WALL_X : WALL_X;

			_point_set(&_points[(4 * f) + 0], x, WALL_HEIGHT, far);
			_point_set(&_points[(4 * f) + 1], x, WALL_HEIGHT, near);
			_point_set(&_points[(4 * f) + 2], x, 0, near);
			_point_set(&_points[(4 * f) + 3], x, 0, far);
			_face_set(f, false, s & 1, RGB1555(1, 31, 6 + (8 * s), 8 + (20 * side)));

#ifdef GUARD_HOLD
			// Half-transparent faces go whole: twice on a dot two quads share would show
			if ((GUARD_SCENE == SCENE_CUE) && (side == 1) && (s < 2)) {
				_attributes[f].draw_mode.cc_mode = VDP1_CMDT_CC_HALF_TRANSPARENT;
			}
#endif
		}
	}

	_mesh.points = _points;
	_mesh.points_count = POINTS;
	_mesh.normals = _normals;
	_mesh.polygons = _polygons;
	_mesh.attributes = _attributes;
	_mesh.polygons_count = FACES;
}

#ifdef GUARD_HOLD
static vdp1_gouraud_table_t _pool[POOL_TABLES];

static fix16_vec3_t _band_points[BAND_POINTS];
static polygon_t _band_polygons[BANDS];
static attribute_t _band_attributes[BANDS];
static mesh_fixed_face_t _band_faces[BANDS];
static mesh_t _bands;

static const mesh_fixed_list_t _band_list = { .faces = _band_faces, .count = BANDS };

// From anywhere: a whole turn, any height and any distance
static const mesh_fixed_t _band_fixed = {
	.lists = &_band_list,
	.count = 1,
	.distance = { FIX16(0.0f), FIX16(16000.0f) },
	.height = { FIX16(-16000.0f), FIX16(16000.0f) },
	.turn = { { FIX16(0.0f), FIX16(1.0f) }, { FIX16(0.0f), FIX16(1.0f) } },
	.wide = true
};

static void
_bands_make(void)
{
	for (uint32_t f = 0; f < BANDS; f++) {
		const int32_t left = -20 - (int32_t)(10 * f);
		const int32_t right = 24 - (int32_t)(6 * f);
		const int32_t y = 3 + (int32_t)f;

		// Slanted, whole in front of the near plane, and past the screen's sides, each by another length
		_point_set(&_band_points[(4 * f) + 0], left, y + 1, -20);
		_point_set(&_band_points[(4 * f) + 1], right, y + 2, -20);
		_point_set(&_band_points[(4 * f) + 2], right, y + 1, -20);
		_point_set(&_band_points[(4 * f) + 3], left, y, -20);

		_band_polygons[f].indices.p0 = (4 * f) + 0;
		_band_polygons[f].indices.p1 = (4 * f) + 1;
		_band_polygons[f].indices.p2 = (4 * f) + 2;
		_band_polygons[f].indices.p3 = (4 * f) + 3;
		_band_attributes[f].control.link_type = LINK_TYPE_JUMP_ASSIGN;
		_band_attributes[f].control.command = COMMAND_TYPE_POLYGON;
		_band_faces[f].polygon = (uint16_t)f;
		_band_faces[f].color = RGB1555(1, BAND_RED, 31 - (8 * f), 31).raw;
	}

	_bands.points = _band_points;
	_bands.points_count = BAND_POINTS;
	_bands.polygons = _band_polygons;
	_bands.attributes = _band_attributes;
	_bands.polygons_count = BANDS;
	_bands.bound.center.z = FIX16(-20.0f);
	_bands.bound.radius = FIX16(70.0f);
}

/// What the scene has besides the road: its tables, its light, its camera and its pieces.
static void
_scene_set(void)
{
	static texture_pieces_t pieces[TEXTURES];

	vdp1_vram_partitions_t partitions;

	vdp1_vram_partitions_get(&partitions);

	const vdp1_vram_t tables = (vdp1_vram_t)&partitions.gouraud_base[POOL_TABLES];

	light_gst_set(_pool, POOL_TABLES, (vdp1_vram_t)partitions.gouraud_base);
	gst_set(tables);

	// 16 in a channel leaves the colour as it is (ST-013-R3, 6.4): from 8 lighter to 8 darker
	for (uint32_t t = 0; t < FACES; t++) {
		const uint32_t level = 24 - ((GUARD_SCENE == SCENE_CUE) ? (2 * t) : ((5 * t) & 15));
		volatile uint16_t * const table = (volatile uint16_t *)(tables + (t * sizeof(vdp1_gouraud_table_t)));

		for (uint32_t k = 0; k < 4; k++) {
			table[k] = RGB1555(1, level & 31, level & 31, level & 31).raw;
		}
	}

	if (GUARD_SCENE == SCENE_CUE) {
		render_depth_cue_set(tables, CUE_LEVELS, FIX16(2.0f), CUE_FAR);
		render_enable(RENDER_FLAGS_DEPTH_CUE);

		return;
	}

	const uint32_t side = TEXTURE_SIDE / PIECES;

	for (uint32_t t = 0; t < TEXTURES; t++) {
		pieces[t].vram_index = _textures[t].vram_index;
		pieces[t].size = TEXTURE_SIZE(side, side);
		pieces[t].stride = (uint16_t)((side * side * sizeof(rgb1555_t)) / 8);
		pieces[t].columns = PIECES;
		pieces[t].rows = PIECES;
	}

	tlist_pieces_set(pieces, TEXTURES);
	render_subdivide_set(SUBDIVIDE_DISTANCE);

	if (GUARD_SCENE == SCENE_LISTS) {
		render_orthographic_set(ORTHO_SCALE);
		camera_type_set(CAMERA_TYPE_ORTHOGRAPHIC);
		_bands_make();

		return;
	}

	const fix16_vec3_t dir = FIX16_VEC3_INITIALIZER(0.6f, 0.8f, 0.0f);

	light_dir_set(0, &dir);
	light_color_set(0, RGB1555(1, 28, 24, 20));
	light_toggle(0, true);
	render_enable(RENDER_FLAGS_LIGHTING);
}
#endif

/// Two checkerboards, so that a cut face's slide shows; in the still discs, two characters of one colour.
static void
_textures_make(void)
{
	vdp1_vram_partitions_t partitions;

	vdp1_vram_partitions_get(&partitions);

	volatile uint16_t *texel = (volatile uint16_t *)partitions.texture_base;

	for (uint32_t t = 0; t < TEXTURES; t++) {
		_textures[t].vram_index = TEXTURE_VRAM_INDEX(texel);
		_textures[t].size = TEXTURE_SIZE(TEXTURE_SIDE, TEXTURE_SIDE);

		for (uint32_t y = 0; y < TEXTURE_SIDE; y++) {
			for (uint32_t x = 0; x < TEXTURE_SIDE; x++) {
#ifdef GUARD_HOLD
				const bool light = true;
#else
				const bool light = (((x / 8) ^ (y / 8)) & 1) != 0;
#endif
				const rgb1555_t colour = (t == 0)
					? (light ? RGB1555(1, 22, 22, 22) : RGB1555(1, 8, 8, 8))
					: (light ? RGB1555(1, 28, 20, 4) : RGB1555(1, 4, 14, 6));

				*texel++ = colour.raw;
			}
		}
	}

	tlist_set(_textures, TEXTURES);
}

static void
_camera_place(uint32_t place)
{
	const fix16_t x = fix16_int32_from(_places[place][0]);
	const camera_t camera = {
		.position = { .x = x, .y = FIX16(2.0f), .z = FIX16(0.0f) },
		.target = { .x = x + fix16_int32_from(_places[place][1]), .y = FIX16(1.0f), .z = FIX16(-10.0f) },
		.up = { .x = FIX16(0.0f), .y = CAMERA_UP, .z = FIX16(0.0f) }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);
}

/// One frame; times takes the one before's figures.
static void
_frame_draw(const fix16_mat43_t *world, perf_meter_frame_t *times)
{
	render_mesh_xform(&_mesh, world);

#ifdef GUARD_HOLD
	if (GUARD_SCENE == SCENE_LISTS) {
		render_fixed_xform(&_bands, &_band_fixed, 0, world);
	}
#endif

	vdp1_sync_wait();
	perf_meter_update();
	perf_meter_frame_get(times);

	render_end();
	vdp1_sync_render();
	vdp1_sync();
	vdp2_sync();
}

#ifndef GUARD_HOLD
static void
_table_print(uint32_t pass)
{
	dbgio_printf("\x1B[H\x1B[2Jrender_guard_set, pass %lu\n%s\n\n"
		"limit master  VDP1 slave cmds\n"
		"         us     us    us\n", (unsigned long)pass, GUARD_SPLIT ? "split" : "master alone");

	for (uint32_t l = 0; l < LIMITS; l++) {
		uint32_t master = 0;
		uint32_t vdp1 = 0;
		uint32_t slave = 0;
		uint32_t commands = 0;

		for (uint32_t p = 0; p < PLACES; p++) {
			master += _record->rows[l][p].master_us;
			vdp1 += _record->rows[l][p].vdp1_us;
			slave += _record->rows[l][p].slave_us;
			commands += _record->rows[l][p].commands;
		}

		dbgio_printf("%5u %6lu %6lu %5lu %4lu\n", _limits[l], (unsigned long)(master / PLACES),
			(unsigned long)(vdp1 / PLACES), (unsigned long)(slave / PLACES), (unsigned long)(commands / PLACES));
	}

	dbgio_flush();
}
#endif

int
main(void)
{
	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp1_sync_interval_set(-1);
	vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_scrn_back_color_set(BACK_VRAM, BACK_COLOUR);
	cpu_jobs_init();

	mic3d_init(&_workarea);
	render_perspective_set(FOV_ANGLE);
	render_near_level_set(NEAR_LEVEL);
	render_far_level_set(FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	render_cpus_set(GUARD_SPLIT ? RENDER_CPUS_SPLIT : RENDER_CPUS_MASTER);

	_textures_make();
	_mesh_make();

#ifdef GUARD_HOLD
	_scene_set();
#endif

	const perf_meter_config_t meter = { .buttons = 0, .shown = false, .output = PERF_METER_OUTPUT_PROGRAM };

	perf_meter_init(&meter);

#ifndef GUARD_HOLD
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
#endif

	vdp2_tvmd_display_set();

	fix16_mat43_t world;

	fix16_mat43_identity(&world);

	perf_meter_frame_t times;

#ifdef GUARD_HOLD
#if GUARD_HOLD != 1022
	// At the default no call: the list is the one of a program that never heard of the limit
	render_guard_set(GUARD_HOLD);
#endif
	_camera_place(GUARD_PLACE);

	while (true) {
		_frame_draw(&world, &times);
	}
#else
	_record->magic = RECORD_MAGIC;
	_record->pass = 0;

	for (uint32_t pass = 1; true; pass++) {
		for (uint32_t p = 0; p < PLACES; p++) {
			_camera_place(p);

			for (uint32_t o = 0; o < LIMITS; o++) {
				const uint32_t l = _orders[p][o];

				render_guard_set(_limits[l]);

				// The times read in a frame are the one before's: the last read is of the third of four equal
				// frames or later
				for (uint32_t i = 0; i < SETTLE; i++) {
					_frame_draw(&world, &times);
				}

				volatile row_t * const row = &_record->rows[l][p];

				row->limit = _limits[l];
				row->commands = (uint16_t)render_cmdt_count_get();
				row->master_us = perf_meter_us_get(&times.work);
				row->vdp1_us = perf_meter_us_get(&times.vdp1);
				row->slave_us = perf_meter_us_get(&times.slave);
			}
		}

		_record->pass = pass;
		_table_print(pass);
	}
#endif
}
