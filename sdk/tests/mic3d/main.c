/**
 *    Name:         main.c
 *    Description:  libmic3d's test program (#109): draws scene.h's six meshes with libmic3d, one frame
 *                  a step from frame 0 to the frame scene_frames[MIC3D_FRAME_INDEX] names, as a game
 *                  does it; a lit disc (#110, MIC3D_LIGHT_CASE) also lights it with libmic3d's lights.
 *                  A near disc (#112, MIC3D_NEAR_CASE) also draws scene.h's near floor at the z and (#142)
 *                  the x of its row of scene_near_cases, lit by that row's light case or unlit. A pool
 *                  disc (#144, MIC3D_POOL_CASE) lights the scene as a lit disc does with a pool of Gouraud tables
 *                  of its row of scene_pool_cases's size, or with no light_gst_set call (#148,
 *                  SCENE_POOL_UNSET). A field of view disc (#137, MIC3D_FOV_CASE) draws it with the
 *                  field of view and far level of its row of scene_fov_cases. A turn disc (#143,
 *                  MIC3D_TURN_CASE) also draws scene.h's turn face, an unlit Gouraud quad, at the place of its
 *                  row of scene_turn_cases, where libmic3d turns it or not. An orthographic disc (#145,
 *                  MIC3D_ORTHO_CASE) draws the near floor alone with the orthographic camera, at the scale,
 *                  z, y and x of its row of scene_ortho_cases. A command disc (#312, MIC3D_CMDT_CASE) draws the
 *                  scene unlit at the turn discs' frame, then inserts with render_cmdt_insert a Gouraud polygon of
 *                  its own, the corners of its row of scene_cmdt_cases. mic3d.py works out in
 *                  floating point the command list and the Gouraud tables each frame must leave in VDP1
 *                  VRAM, and checks what this leaves there against it. Every frame it leaves the master's
 *                  and the slave's time for it in VDP2 VRAM (frame_time.h, #114), which mic3d.py reports.
 *                  A split disc (#115, MIC3D_SPLIT) draws the same with each mesh's points split between the
 *                  master and the slave, and must leave the same command list as its master-only twin.
 *                  A mode disc (#111, MIC3D_MODE_CASE) draws what a near disc does, or with MIC3D_MODE_ORTHO
 *                  what an orthographic one does, in the display mode of its row of scene_mode_cases, with the
 *                  frame buffer that mode takes; MIC3D_MODE_CONTROL asks for what libmic3d must refuse, and
 *                  MIC3D_MODE_LATE sets the mode after some frames in another.
 *    Version:      0.11.0
 *    Created:      21-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "scene.h"
#include "frame_time.h"

// A mode disc (#111) is a near disc's scene, or an orthographic one's, in its own mode.
#ifdef MIC3D_MODE_CASE
#ifdef MIC3D_MODE_ORTHO
#define MIC3D_ORTHO_CASE SCENE_MODE_ORTHO_CASE
#else
#define MIC3D_NEAR_CASE SCENE_MODE_NEAR_CASE
#endif
#endif
#ifndef MIC3D_MODE_CONTROL
#define MIC3D_MODE_CONTROL SCENE_MODE_CONTROL_NONE
#endif

// A lit disc (#110) holds scene_frames[SCENE_LIGHT_FRAME_INDEX] and lights the scene as its row of
// scene_light_cases says; a near disc (#112) holds scene_frames[SCENE_NEAR_FRAME_INDEX] and draws the
// near floor too; a pool disc (#144) holds the lit discs' frame; a field of view disc (#137) holds
// scene_frames[SCENE_FOV_FRAME_INDEX] with lighting off; a turn disc (#143) holds
// scene_frames[SCENE_TURN_FRAME_INDEX] with lighting off, and so does a command disc (#312); an orthographic disc
// (#145) holds the near discs' frame with lighting off; the others hold scene_frames[MIC3D_FRAME_INDEX] with
// lighting off.
#if defined(MIC3D_LIGHT_CASE) || defined(MIC3D_POOL_CASE)
#define FRAME_INDEX SCENE_LIGHT_FRAME_INDEX
#elif defined(MIC3D_NEAR_CASE) || defined(MIC3D_ORTHO_CASE)
#define FRAME_INDEX SCENE_NEAR_FRAME_INDEX
#elif defined(MIC3D_TURN_CASE) || defined(MIC3D_CMDT_CASE)
#define FRAME_INDEX SCENE_TURN_FRAME_INDEX
#elif defined(MIC3D_FOV_CASE)
#define FRAME_INDEX SCENE_FOV_FRAME_INDEX
#else
#define FRAME_INDEX MIC3D_FRAME_INDEX
#endif

// scene_fov_cases's columns (#137): the field of view, the far level (the third, the culls the scene can't
// reach, is mic3d.py's alone).
#define FOV_CASE_ANGLE 0
#define FOV_CASE_FAR_LEVEL 1

// The projection a field of view disc (#137) draws with: its row's angle and far level; every other disc's
// SCENE_FOV_ANGLE and SCENE_FAR_LEVEL.
#ifdef MIC3D_FOV_CASE
#define FOV_ANGLE scene_fov_cases[MIC3D_FOV_CASE * SCENE_FOV_CASE_FIELDS + FOV_CASE_ANGLE]
#define FAR_LEVEL scene_fov_cases[MIC3D_FOV_CASE * SCENE_FOV_CASE_FIELDS + FOV_CASE_FAR_LEVEL]
#else
#define FOV_ANGLE SCENE_FOV_ANGLE
#define FAR_LEVEL SCENE_FAR_LEVEL
#endif

// The back screen's colour word, the last word of bank B1 (layer2d's scene.h puts it there too): the
// scene keeps all its data in VDP1 VRAM, so nothing else uses the VDP2's.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

#define FRAME_TIME ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + FRAME_TIME_RECORD_OFFSET))

// The CPUs libmic3d draws with: a split disc's (#115) the master and the slave, every other disc's the master
// alone.
#ifdef MIC3D_SPLIT
#define RENDER_CPUS RENDER_CPUS_SPLIT
#else
#define RENDER_CPUS RENDER_CPUS_MASTER
#endif

// The time of each frame on each CPU (#114). The slave's counter is the master's to read: cpu_perf reads it
// through the cache-through partition.
static cpu_perf_t _master_time;
#ifndef MIC3D_SPLIT
static cpu_perf_t _slave_time;
// Written and read by the slave only.
static bool _slave_perf_ready;

static void _slave_frame(void);
#endif

// The sprite priority: libmic3d draws a polygon as a sprite pixel with its MSB set (RGB), and such a
// pixel takes its priority from sprite register 0 (PRISA S0PRIN). 6 is above the back screen, the only
// other layer this program draws.
#define SPRITE_PRIORITY 6

// scene_meshes's columns: the mesh's first point and point count in scene_points, its first polygon and
// polygon count in scene_polygons, the world translation, the tilt about X and the turn about Y a frame.
#define MESH_FIRST_POINT 0
#define MESH_POINT_COUNT 1
#define MESH_FIRST_POLYGON 2
#define MESH_POLYGON_COUNT 3
#define MESH_TX 4
#define MESH_TY 5
#define MESH_TZ 6
#define MESH_TILT 7
#define MESH_TURN 8

// scene_polygons's columns: the four corners, libmic3d's flags, then the attribute's CMDCTRL, CMDPMOD
// and CMDCOLR, the texture slot and the Gouraud slot.
#define POLYGON_P0 0
#define POLYGON_P1 1
#define POLYGON_P2 2
#define POLYGON_P3 3
#define POLYGON_SORT 4
#define POLYGON_PLANE 5
#define POLYGON_TEXTURED 6
#define POLYGON_CTRL 7
#define POLYGON_PMOD 8
#define POLYGON_COLR 9
#define POLYGON_TEXTURE_SLOT 10
#define POLYGON_SHADING_SLOT 11

// A point is x y z in scene_points; a polygon has four corners (libmic3d's indices_t).
#define POINT_FIELDS 3
#define POLYGON_CORNERS 4
#define POINT_COUNT (sizeof(scene_points) / sizeof(scene_points[0]) / POINT_FIELDS)
#define POLYGON_COUNT (sizeof(scene_polygons) / sizeof(scene_polygons[0]) / SCENE_POLYGON_FIELDS)

// A Gouraud table is four RGB1555 words, one a corner (VDP1 User's Manual, Gouraud shading table).
#define GST_TABLE_WORDS 4

// scene_light_cases's columns: lighting on or off, the lights on (bit N light N).
#define LIGHT_CASE_LIGHTING 0
#define LIGHT_CASE_MASK 1

// scene_near_cases's columns: the near floor's z translation, the row of scene_light_cases that lights
// the disc or SCENE_NEAR_UNLIT for none, and (#142) the near floor's x translation.
#define NEAR_CASE_Z 0
#define NEAR_CASE_LIGHT_CASE 1
#define NEAR_CASE_X 2

// scene_turn_cases's columns (#143): the turn face's x, y and z translation (the fourth, how libmic3d turns
// it, is mic3d.py's alone).
#define TURN_CASE_X 0
#define TURN_CASE_Y 1
#define TURN_CASE_Z 2

// scene_cmdt_cases's columns (#312): corner k's x at CMDT_CASE_CORNERS + 2 k, its y after it (the last column, how
// render_cmdt_insert turns the command, is mic3d.py's alone).
#define CMDT_CASE_CORNERS 0
#define CMDT_CASE_CORNER_FIELDS 2

// scene_ortho_cases's columns (#145): the scale render_orthographic_set is handed, as a raw fix16, and the
// near floor's z, y and x translation.
#define ORTHO_CASE_SCALE 0
#define ORTHO_CASE_Z 1
#define ORTHO_CASE_Y 2
#define ORTHO_CASE_X 3
#ifdef MIC3D_ORTHO_CASE
#define ORTHO_CASE(column) scene_ortho_cases[MIC3D_ORTHO_CASE * SCENE_ORTHO_CASE_FIELDS + (column)]
#endif

// scene_pool_cases's columns (#144): the row of scene_light_cases that lights the disc, the pool's size in
// Gouraud tables.
#define POOL_CASE_LIGHT_CASE 0
#define POOL_CASE_COUNT 1

// The pool light_gst_set is handed: a pool disc's row's size (SCENE_POOL_UNSET for no call), every other
// disc's the whole of SCENE_LIGHT_GST_COUNT.
#ifdef MIC3D_POOL_CASE
#define LIGHT_POOL_COUNT scene_pool_cases[MIC3D_POOL_CASE * SCENE_POOL_CASE_FIELDS + POOL_CASE_COUNT]
#else
#define LIGHT_POOL_COUNT SCENE_LIGHT_GST_COUNT
#endif

// scene_meshes holds a row a mesh, so the tables _meshes and _worlds take are one entry a row, not one a
// drawn mesh: the near floor's row is in the table whether or not this disc draws it.
#define MESH_ROWS (sizeof(scene_meshes) / sizeof(scene_meshes[0]) / SCENE_MESH_FIELDS)

// The rows the frame loop builds a world for and draws, MESH_FIRST_DRAWN up to MESH_DRAWN: the scene's own
// six, plus the near floor's row when this is a near disc; an orthographic disc's (#145) the near floor's
// row alone (scene.h says why).
#if defined(MIC3D_ORTHO_CASE)
#define MESH_FIRST_DRAWN SCENE_NEAR_MESH
#define MESH_DRAWN (SCENE_NEAR_MESH + 1)
#elif defined(MIC3D_NEAR_CASE)
#define MESH_FIRST_DRAWN 0
#define MESH_DRAWN (SCENE_NEAR_MESH + 1)
#else
#define MESH_FIRST_DRAWN 0
#define MESH_DRAWN SCENE_MESH_COUNT
#endif

// The work area: one pool per field of workarea_mic3d_t, each of the type mic3d/workarea.h sizes for it.
// Static, because libmic3d holds them for the whole run.
static workarea_mic3d_depth_values_t _depth_values;
static workarea_mic3d_z_values_t _z_values;
static workarea_mic3d_screen_points_t _screen_points;
static workarea_mic3d_sort_singles_t _sort_singles;
static workarea_mic3d_cmdts_t _cmdts;
static workarea_mic3d_render_matrices_t _render_matrices;
static workarea_mic3d_light_matrices_t _light_matrices;
static workarea_mic3d_colors_t _colors;
static workarea_mic3d_work_t _work;

static workarea_mic3d_t _workarea = {
	.depth_values = &_depth_values,
	.z_values = &_z_values,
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

// The texture list: one entry, the textured mesh's texture.
static texture_t _textures[1];

// The Gouraud tables, in the VDP1's own form: four RGB1555 words a table.
static vdp1_gouraud_table_t _gouraud[SCENE_GST_COUNT];

// The Gouraud tables libmic3d works out when it lights the scene, one a drawn polygon, before it puts
// them at SCENE_LIGHT_GST_VRAM.
static vdp1_gouraud_table_t _light_gouraud[SCENE_LIGHT_GST_COUNT];

// The meshes and the world matrix each one is drawn with. The world matrices are static because
// render_mesh_xform keeps the pointer until render_end.
static fix16_vec3_t _points[POINT_COUNT];
static fix16_vec3_t _normals[POINT_COUNT];
static polygon_t _polygons[POLYGON_COUNT];
static attribute_t _attributes[POLYGON_COUNT];
static mesh_t _meshes[MESH_ROWS];
static fix16_mat43_t _worlds[MESH_ROWS];

#ifdef MIC3D_CMDT_CASE
// The command disc's own command table (#312): built once and inserted every frame, as a program reuses its
// own, so a libmic3d that changed it, or the Gouraud table it points at, would show the change on the next.
static vdp1_cmdt_t _cmdt;
#endif

// scene_mode_cases's columns (the first, whether it's a PAL console's mode, is modes.py's alone), and TVMD's HRESO
// (VDP2 User's Manual ST-058-R2, p. 16): 2 and 3 are 640 and 704 dots, 4 and up the exclusive monitor's.
#define MODE_HRESO 1
#define MODE_VRESO 2
#define MODE_LSMD 3
#define MODE_HRESO_HIGH 2
#define MODE_HRESO_EXCLUSIVE 4
#define MODE_HRESO_352 1

// What a mode disc's orthographic scale is multiplied by (scene.h, scene_ortho_cases): the dots in a unit the finer
// way, 2 where a dot is half as wide or half as tall.
#ifdef MIC3D_MODE_CASE
#define MODE_LSMD_DOUBLE 3
#define ORTHO_SCALE_DOTS \
	((_mode_byte() || (_mode_row_get(MIC3D_MODE_CASE)[MODE_LSMD] == MODE_LSMD_DOUBLE)) ? 2 : 1)
#else
#define ORTHO_SCALE_DOTS 1
#endif

#ifdef MIC3D_MODE_CASE
// The VDP1's screen on the exclusive monitor (VDP1 User's Manual ST-013-R3, Table 4.2, p. 37).
#define EXCLUSIVE_WIDTH_320 320
#define EXCLUSIVE_WIDTH_352 352
#define EXCLUSIVE_HEIGHT 240

// CMDPMOD's half-transparency (VDP1 User's Manual ST-013-R3, §6.3, p. 94).
#define PMOD_HALF_TRANSPARENT 0x0003

// TVMD's LSMD as Janus names it: 0 none, 2 single-density, 3 double-density.
static const vdp2_tvmd_interlace_t _INTERLACE[] = {
	VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_INTERLACE_SINGLE, VDP2_TVMD_INTERLACE_DOUBLE
};

static const uint8_t *_mode_row_get(uint32_t mode_case);
static void _mode_set(uint32_t mode_case);
static void _mode_env_set(uint32_t mode_case);
static void _mode_byte_set(void);
static bool _mode_byte(void);
#endif

// Only the lit, near and pool discs light the scene.
#if defined(MIC3D_LIGHT_CASE) || defined(MIC3D_NEAR_CASE) || defined(MIC3D_POOL_CASE)
static void _lights_set(const uint16_t *light_case);
#endif

void
user_init(void)
{
#if defined(MIC3D_MODE_LATE)
	_mode_set(SCENE_MODE_LATE_FIRST);
#elif defined(MIC3D_MODE_CASE)
	_mode_set(MIC3D_MODE_CASE);
#else
	// Every other disc draws 352x224, the VDP2's normal B horizontal mode.
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B,
	    VDP2_TVMD_VERT_224);
#endif
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
#if defined(MIC3D_MODE_LATE)
	_mode_env_set(SCENE_MODE_LATE_FIRST);
#elif defined(MIC3D_MODE_CASE)
	_mode_env_set(MIC3D_MODE_CASE);
#else
	// The sprite layer: libmic3d's polygons are RGB sprite pixels, so the environment is mixed
	// (RGB_PALETTE) — a pixel with its MSB set shows as RGB, which is what the command tables ask for.
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
#endif

	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	// libmic3d keeps its transformed points, depths, sort entries and command tables in the pools above.
	mic3d_init(&_workarea);

	// The projection: the near and far levels are worked out from the view distance the perspective
	// sets, so the perspective goes first; the sort lists come last of all, because
	// render_sort_depth_set reads both levels.
	render_perspective_set(FOV_ANGLE);
	render_near_level_set(SCENE_NEAR_LEVEL);
	render_far_level_set(FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SCENE_SORT_LIST_COUNT);
#ifdef MIC3D_ORTHO_CASE
	// The orthographic camera (#145): the levels stay the ones the view distance gave.
	camera_type_set(CAMERA_TYPE_ORTHOGRAPHIC);
	render_orthographic_set(ORTHO_CASE(ORTHO_CASE_SCALE) * ORTHO_SCALE_DOTS);
#endif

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

	// The texture: word by word into VDP1 VRAM at the start of Janus's default texture partition, where
	// the texture list's vram_index points.
	volatile uint16_t * const texture_dst = (volatile uint16_t *)VDP1_VRAM(SCENE_TEXTURE_VRAM);
	for (uint32_t i = 0; i < SCENE_TEXTURE_WIDTH * SCENE_TEXTURE_HEIGHT; i++) {
		texture_dst[i] = scene_texture[i];
	}
	// TEXTURE_VRAM_INDEX counts 8-byte units: the unit a command table's texture address takes.
	_textures[0].vram_index = TEXTURE_VRAM_INDEX(VDP1_VRAM(SCENE_TEXTURE_VRAM));
	_textures[0].size = TEXTURE_SIZE(SCENE_TEXTURE_WIDTH, SCENE_TEXTURE_HEIGHT);
	tlist_set(_textures, 1);

	// The Gouraud tables, put at Janus's default Gouraud partition (vdp1/vram.h).
	for (uint32_t i = 0; i < SCENE_GST_COUNT; i++) {
		for (uint32_t j = 0; j < GST_TABLE_WORDS; j++) {
			_gouraud[i].colors[j].raw = scene_gouraud[i * GST_TABLE_WORDS + j];
		}
	}
	gst_set(VDP1_VRAM(SCENE_GST_VRAM));
	gst_put(_gouraud, SCENE_GST_COUNT);
#if defined(MIC3D_TURN_CASE) || defined(MIC3D_CMDT_CASE)
	// The turn face's table (#143), word by word at its slot of the same partition: only the turn discs and
	// the command discs (#312) put it, so every other disc's VDP1 VRAM is as it was.
	volatile uint16_t * const turn_gst_dst = (volatile uint16_t *)VDP1_VRAM(SCENE_GST_VRAM +
	    (SCENE_TURN_GST_SLOT * sizeof(vdp1_gouraud_table_t)));
	for (uint32_t j = 0; j < GST_TABLE_WORDS; j++) {
		turn_gst_dst[j] = scene_turn_gouraud[j];
	}
#endif

	// libmic3d's own Gouraud tables: FILL in every word first, so mic3d.py tells a table libmic3d wrote
	// from one it did not.
	volatile uint16_t * const light_gst_dst = (volatile uint16_t *)VDP1_VRAM(SCENE_LIGHT_GST_VRAM);
	for (uint32_t i = 0; i < SCENE_LIGHT_GST_COUNT * GST_TABLE_WORDS; i++) {
		light_gst_dst[i] = SCENE_LIGHT_GST_FILL;
	}
	// A pool disc of SCENE_POOL_UNSET (#148) never calls light_gst_set: it lights the scene with the empty
	// pool __light_init leaves.
	if (LIGHT_POOL_COUNT != SCENE_POOL_UNSET) {
		light_gst_set(_light_gouraud, LIGHT_POOL_COUNT, VDP1_VRAM(SCENE_LIGHT_GST_VRAM));
	}

#if defined(MIC3D_LIGHT_CASE)
	_lights_set(&scene_light_cases[MIC3D_LIGHT_CASE * SCENE_LIGHT_CASE_FIELDS]);
#elif defined(MIC3D_NEAR_CASE)
	// A near disc is lit by the row of scene_light_cases its row of scene_near_cases names, or unlit.
	const int16_t near_light_case =
	    scene_near_cases[MIC3D_NEAR_CASE * SCENE_NEAR_CASE_FIELDS + NEAR_CASE_LIGHT_CASE];
	if (near_light_case != SCENE_NEAR_UNLIT) {
		_lights_set(&scene_light_cases[near_light_case * SCENE_LIGHT_CASE_FIELDS]);
	}
#elif defined(MIC3D_POOL_CASE)
	_lights_set(&scene_light_cases[
	    scene_pool_cases[MIC3D_POOL_CASE * SCENE_POOL_CASE_FIELDS + POOL_CASE_LIGHT_CASE] *
	    SCENE_LIGHT_CASE_FIELDS]);
#endif

	// The points: three coordinates a point, each a whole unit of libmic3d's world.
	for (uint32_t i = 0; i < POINT_COUNT; i++) {
		_points[i].x = fix16_int32_from(scene_points[i * POINT_FIELDS + 0]);
		_points[i].y = fix16_int32_from(scene_points[i * POINT_FIELDS + 1]);
		_points[i].z = fix16_int32_from(scene_points[i * POINT_FIELDS + 2]);
		// The normals are fix16 already in scene.h.
		_normals[i].x = scene_normals[i * POINT_FIELDS + 0];
		_normals[i].y = scene_normals[i * POINT_FIELDS + 1];
		_normals[i].z = scene_normals[i * POINT_FIELDS + 2];
	}

	// The polygons and their attributes: one row a polygon.
	for (uint32_t i = 0; i < POLYGON_COUNT; i++) {
		const uint16_t * const row = &scene_polygons[i * SCENE_POLYGON_FIELDS];

		_polygons[i].flags.sort_type = (sort_type_t)row[POLYGON_SORT];
		_polygons[i].flags.plane_type = (plane_type_t)row[POLYGON_PLANE];
		_polygons[i].flags.use_texture = (row[POLYGON_TEXTURED] != 0);
		for (uint32_t p = 0; p < POLYGON_CORNERS; p++) {
			_polygons[i].indices.p[p] = row[POLYGON_P0 + p];
		}

		// The attribute is what libmic3d writes into the command table, so the scene's values go in
		// as they are.
		_attributes[i].control.raw = row[POLYGON_CTRL];
		_attributes[i].draw_mode.raw = row[POLYGON_PMOD];
		_attributes[i].palette_data.raw = row[POLYGON_COLR];
		_attributes[i].texture_slot = row[POLYGON_TEXTURE_SLOT];
		_attributes[i].shading_slot = row[POLYGON_SHADING_SLOT];
	}

#ifdef MIC3D_MODE_CASE
	if (_mode_byte()) {
		_mode_byte_set();
	}
#endif

#ifdef MIC3D_CMDT_CASE
	// The command (#312): a polygon at its row's corners, the turn face's draw mode, colour and Gouraud table,
	// every other word 0 (_cmdt is static); render_cmdt_insert copies it and sets its jump mode and link.
	{
		const int16_t * const row = &scene_cmdt_cases[MIC3D_CMDT_CASE * SCENE_CMDT_CASE_FIELDS];

		_cmdt.cmd_ctrl = SCENE_CMDT_CTRL;
		_cmdt.cmd_pmod = SCENE_CMDT_PMOD;
		_cmdt.cmd_colr = SCENE_CMDT_COLR;
		for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
			_cmdt.cmd_vertices[k].x = row[CMDT_CASE_CORNERS + (k * CMDT_CASE_CORNER_FIELDS)];
			_cmdt.cmd_vertices[k].y = row[CMDT_CASE_CORNERS + (k * CMDT_CASE_CORNER_FIELDS) + 1];
		}
		vdp1_cmdt_gouraud_base_set(&_cmdt, VDP1_VRAM(SCENE_GST_VRAM +
		    (SCENE_TURN_GST_SLOT * sizeof(vdp1_gouraud_table_t))));
	}
#endif

	// The meshes: each one points into the tables above; libmic3d reads the normals only when it lights
	// the mesh. Every row of scene_meshes gets a mesh, the near floor's too, drawn or not.
	for (uint32_t i = 0; i < MESH_ROWS; i++) {
		const int16_t * const row = &scene_meshes[i * SCENE_MESH_FIELDS];

		_meshes[i].points = &_points[(uint32_t)row[MESH_FIRST_POINT]];
		_meshes[i].points_count = (uint32_t)row[MESH_POINT_COUNT];
		_meshes[i].normals = &_normals[(uint32_t)row[MESH_FIRST_POINT]];
		_meshes[i].polygons = &_polygons[(uint32_t)row[MESH_FIRST_POLYGON]];
		_meshes[i].attributes = &_attributes[(uint32_t)row[MESH_FIRST_POLYGON]];
		_meshes[i].polygons_count = (uint32_t)row[MESH_POLYGON_COUNT];
	}

	// The frame loop: the frames are drawn one step at a time — frame 0, frame 1, ... — up to
	// scene_frames[FRAME_INDEX], which is then held. The world matrix is Rx(tilt) * Ry(turn *
	// frame): both rotations are products on the right, so the identity starts each one.
	// The master's FRT runs at phi/8 from Janus's start-up (cpu_init.c); the slave's from its own (_slave_init).
	cpu_perf_init();
#ifdef MIC3D_SPLIT
	// libmic3d takes the slave's entry: its half of every mesh's points is the slave's part of the frame.
	render_cpus_set(RENDER_CPUS);
#else
	cpu_dual_slave_set(_slave_frame);
#endif

	uint32_t frame = 0;
#ifdef MIC3D_MODE_LATE
	uint32_t drawn = 0;
#endif
	while (true) {
#ifdef MIC3D_MODE_LATE
		// Nothing of libmic3d's is called again: the projection, the camera and the sort lists stay as they were.
		if (drawn == SCENE_MODE_LATE_FRAMES) {
			_mode_set(SCENE_MODE_LATE);
			_mode_env_set(SCENE_MODE_LATE);
			vdp2_sync();
			vdp2_sync_wait();
		}
		drawn++;
#endif
#ifndef MIC3D_SPLIT
		cpu_dual_slave_notify();
#endif
		cpu_perf_clear(&_master_time);
		cpu_perf_start(&_master_time);

		for (uint32_t m = MESH_FIRST_DRAWN; m < MESH_DRAWN; m++) {
			const int16_t * const row = &scene_meshes[m * SCENE_MESH_FIELDS];
			fix16_mat43_t * const world = &_worlds[m];

			fix16_mat43_identity(world);
			fix16_mat33_x_rotate(&world->rotation, (angle_t)row[MESH_TILT],
			    &world->rotation);
			fix16_mat33_y_rotate(&world->rotation, (angle_t)(row[MESH_TURN] * frame),
			    &world->rotation);
			world->translation.x = fix16_int32_from(row[MESH_TX]);
			world->translation.y = fix16_int32_from(row[MESH_TY]);
			world->translation.z = fix16_int32_from(row[MESH_TZ]);
#ifdef MIC3D_NEAR_CASE
			// The near disc's z comes from its row of scene_near_cases, not the row's MESH_TZ: moving
			// the floor along z is what pushes its quads through the near plane. Its x too, the row's
			// MESH_TX: moving it to the side is what puts a corner in front past the VDP1's
			// coordinates (#142).
			if (m == SCENE_NEAR_MESH) {
				world->translation.x = fix16_int32_from(
				    scene_near_cases[MIC3D_NEAR_CASE * SCENE_NEAR_CASE_FIELDS + NEAR_CASE_X]);
				world->translation.z = fix16_int32_from(
				    scene_near_cases[MIC3D_NEAR_CASE * SCENE_NEAR_CASE_FIELDS + NEAR_CASE_Z]);
			}
#endif
#ifdef MIC3D_ORTHO_CASE
			// An orthographic disc's floor (#145) is where its row of scene_ortho_cases puts it.
			if (m == SCENE_NEAR_MESH) {
				world->translation.x = fix16_int32_from(ORTHO_CASE(ORTHO_CASE_X));
				world->translation.y = fix16_int32_from(ORTHO_CASE(ORTHO_CASE_Y));
				world->translation.z = fix16_int32_from(ORTHO_CASE(ORTHO_CASE_Z));
			}
#endif
		}

		for (uint32_t m = MESH_FIRST_DRAWN; m < MESH_DRAWN; m++) {
			render_mesh_xform(&_meshes[m], &_worlds[m]);
		}
#ifdef MIC3D_TURN_CASE
		// The turn face (#143) after the scene's own meshes, unturned and unmoved but for its row of
		// scene_turn_cases's translation.
		{
			const int16_t * const turn_case = &scene_turn_cases[MIC3D_TURN_CASE * SCENE_TURN_CASE_FIELDS];
			fix16_mat43_t * const world = &_worlds[SCENE_TURN_MESH];

			fix16_mat43_identity(world);
			world->translation.x = fix16_int32_from(turn_case[TURN_CASE_X]);
			world->translation.y = fix16_int32_from(turn_case[TURN_CASE_Y]);
			world->translation.z = fix16_int32_from(turn_case[TURN_CASE_Z]);

			render_mesh_xform(&_meshes[SCENE_TURN_MESH], world);
		}
#endif
#ifdef MIC3D_CMDT_CASE
		// The program's command (#312) after the scene's own meshes, at SCENE_CMDT_DEPTH_Z.
		render_cmdt_insert(&_cmdt, fix16_int32_from(SCENE_CMDT_DEPTH_Z));
#endif
		render_end();
		cpu_perf_stop(&_master_time);

#ifdef MIC3D_SPLIT
		// The slave's part is its jobs of this frame, all waited for by render_end.
		const cpu_perf_t * const slave_time = render_slave_perf_get();
#else
		// The slave's part ended long before this: it is notified at the frame's start and has no work.
		const cpu_perf_t * const slave_time = &_slave_time;
#endif
		FRAME_TIME[FRAME_TIME_W_MASTER_TICKS] = cpu_perf_ticks_get(&_master_time);
		FRAME_TIME[FRAME_TIME_W_MASTER_US] = cpu_perf_us_get(&_master_time);
		FRAME_TIME[FRAME_TIME_W_SLAVE_TICKS] = cpu_perf_ticks_get(slave_time);
		FRAME_TIME[FRAME_TIME_W_SLAVE_US] = cpu_perf_us_get(slave_time);
		FRAME_TIME[FRAME_TIME_W_CPUS] = RENDER_CPUS;
		FRAME_TIME[FRAME_TIME_W_DONE] = FRAME_TIME_DONE;

		// The list goes to VDP1 VRAM every frame: vdp1_sync_render draws nothing unless a list was put.
		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();

		if (frame < (uint32_t)scene_frames[FRAME_INDEX]) {
			frame++;
		}
	}
}

#ifndef MIC3D_SPLIT
// The slave's part of a master-only frame: none. The interval is measured all the same, so the report has the
// slave's line and the path it takes, and what it reads is the counter's own cost.
static void
_slave_frame(void)
{
	if (!_slave_perf_ready) {
		cpu_perf_init();
		_slave_perf_ready = true;
	}

	cpu_perf_clear(&_slave_time);
	cpu_perf_start(&_slave_time);
	cpu_perf_stop(&_slave_time);
}
#endif

#ifdef MIC3D_MODE_CASE
static const uint8_t *
_mode_row_get(uint32_t mode_case)
{
	return &scene_mode_cases[mode_case * SCENE_MODE_CASE_FIELDS];
}

static void
_mode_set(uint32_t mode_case)
{
	const uint8_t * const row = _mode_row_get(mode_case);

	vdp2_tvmd_display_res_set(_INTERLACE[row[MODE_LSMD]], (vdp2_tvmd_horz_t)row[MODE_HRESO],
	    (vdp2_tvmd_vert_t)row[MODE_VRESO]);
}

// Whether the disc's mode takes the 8-bit frame buffer: 640 and 704 dots on a TV.
static bool
_mode_byte(void)
{
	const uint32_t hreso = _mode_row_get(MIC3D_MODE_CASE)[MODE_HRESO];

	return ((hreso >= MODE_HRESO_HIGH) && (hreso < MODE_HRESO_EXCLUSIVE));
}

// The frame buffer the mode takes (VDP1 User's Manual ST-013-R3, Table 4.2, p. 37), or the control's.
static void
_mode_env_set(uint32_t mode_case)
{
	const uint32_t hreso = _mode_row_get(mode_case)[MODE_HRESO];

	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;

	if (hreso >= MODE_HRESO_EXCLUSIVE) {
		env.hdtv = (MIC3D_MODE_CONTROL == SCENE_MODE_CONTROL_NO_HDTV)
		    ? VDP1_ENV_HDTV_OFF : VDP1_ENV_HDTV_ON;
		//? The default erase area is the VDP2's screen, 480 lines and up to 704 dots, which EWRR's X3 doesn't take
		//? here (p. 47's table: up to 64, 512 dots): set by hand until Janus takes the VDP1's own (#384).
		env.erase_points[1].x =
		    (((hreso & MODE_HRESO_352) != 0) ? EXCLUSIVE_WIDTH_352 : EXCLUSIVE_WIDTH_320) - 1;
		env.erase_points[1].y = EXCLUSIVE_HEIGHT - 1;
	} else if (_mode_byte()) {
		env.bpp = (MIC3D_MODE_CONTROL == SCENE_MODE_CONTROL_WORD_DOTS) ? VDP1_ENV_BPP_16 : VDP1_ENV_BPP_8;
		env.color_mode = VDP1_ENV_COLOR_MODE_PALETTE;
	}
	if (MIC3D_MODE_CONTROL == SCENE_MODE_CONTROL_ROTATED) {
		env.rotation = VDP1_ENV_ROTATION_90;
	}

	vdp1_env_set(&env);
}

// The scene's faces and texture for the 8-bit frame buffer (scene.h, SCENE_BYTE_*), but for what the control keeps.
static void
_mode_byte_set(void)
{
	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(0);

	// Colour RAM mode 1, 2048 RGB555 colours.
	vdp2_cram_mode_set(1);

	for (uint32_t i = 0; i < POLYGON_COUNT; i++) {
		attribute_t * const attribute = &_attributes[i];
		const bool textured = _polygons[i].flags.use_texture;

		cram[SCENE_BYTE_POLYGON_CODE + i] = attribute->palette_data.raw;

		const uint16_t pmod = attribute->draw_mode.raw;

		attribute->draw_mode.raw = (pmod & ~SCENE_BYTE_PMOD_MASK) |
		    (textured ? SCENE_BYTE_PMOD_TEXTURE : SCENE_BYTE_PMOD_POLYGON);
		if (!textured) {
			if (MIC3D_MODE_CONTROL != SCENE_MODE_CONTROL_RGB_COLOR) {
				attribute->palette_data.raw = SCENE_BYTE_POLYGON_CODE + i;
			}
			if (MIC3D_MODE_CONTROL == SCENE_MODE_CONTROL_GOURAUD) {
				attribute->draw_mode.raw |= (pmod & SCENE_BYTE_PMOD_MASK);
			}
			if (MIC3D_MODE_CONTROL == SCENE_MODE_CONTROL_HALF_TRANSPARENT) {
				attribute->draw_mode.raw |= PMOD_HALF_TRANSPARENT;
			}
		} else if (MIC3D_MODE_CONTROL == SCENE_MODE_CONTROL_RGB_TEXTURE) {
			attribute->draw_mode.raw = pmod;
		}
	}

	// The texture, two dots a word (VDP1 VRAM is written a word at a time).
	volatile uint16_t * const texture = (volatile uint16_t *)VDP1_VRAM(SCENE_TEXTURE_VRAM);

	for (uint32_t i = 0; i < SCENE_TEXTURE_WIDTH * SCENE_TEXTURE_HEIGHT; i += 2) {
		texture[i / 2] = ((SCENE_BYTE_TEXEL_CODE + i) << 8) | (SCENE_BYTE_TEXEL_CODE + i + 1);
		cram[SCENE_BYTE_TEXEL_CODE + i] = scene_texture[i];
		cram[SCENE_BYTE_TEXEL_CODE + i + 1] = scene_texture[i + 1];
	}

	vdp2_sync();
	vdp2_sync_wait();
}
#endif

#if defined(MIC3D_LIGHT_CASE) || defined(MIC3D_NEAR_CASE) || defined(MIC3D_POOL_CASE)
// The lights: every one's direction and colour, then on or off as the light case's row says, and
// lighting on when the row turns it on.
static void
_lights_set(const uint16_t *light_case)
{
	for (light_id_t l = 0; l < LIGHT_COUNT; l++) {
		const fix16_vec3_t dir = {
			.x = scene_light_dirs[l * POINT_FIELDS + 0],
			.y = scene_light_dirs[l * POINT_FIELDS + 1],
			.z = scene_light_dirs[l * POINT_FIELDS + 2]
		};
		const rgb1555_t color = { .raw = scene_light_colors[l] };

		light_dir_set(l, &dir);
		light_color_set(l, color);
		light_toggle(l, (light_case[LIGHT_CASE_MASK] & (1U << l)) != 0);
	}
	if (light_case[LIGHT_CASE_LIGHTING] != 0) {
		render_enable(RENDER_FLAGS_LIGHTING);
	}
}
#endif
