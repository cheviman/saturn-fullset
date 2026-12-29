/**
 *    Name:         main.c
 *    Description:  A scene of many small meshes (#1125): 100 patches of 4 to 35 points each, drawn by the master
 *                  alone, split mesh by mesh from a number of points on (#871, the best split there was), and with
 *                  render_meshes_xform, which gives the slave whole meshes. Each pass goes over PLACES camera places;
 *                  each place takes every mode, in an order rotated by the place and reversed in the second half, so a
 *                  mode takes every position (the method of CLAUDE.md). The last of SETTLE equal frames is timed: the
 *                  master's work from the first mesh to render_end, without any wait for the VDP1, and the slave's.
 *                  After each timed frame the list in VDP1 VRAM is hashed twice: the bytes of the command tables and
 *                  the Gouraud tables, and what the VDP1 draws from them, command by command in the order it takes
 *                  them. The table of each pass goes to the screen, for a console, and by the SCI, which mic3d_many.py
 *                  reads.
 *                  The last mode posts the list to the slave (render_meshes_post, #1140): the master times the post,
 *                  what it has free until the slave ends (cpu_jobs_wait, in place of the program's own logic), the
 *                  wait itself and render_end. With MANY_CALL it calls libmic3d between the post and the wait, which
 *                  must stop the program. That mode's wait finds the slave ended; three more post the same list and wait
 *                  after none, some and more than the slave's time of the master's own work (a loop), so the master
 *                  takes the list's last meshes (#1158).
 *                  MANY_SCENE draws other things with the same modes, to check the list and not to time it: lights on
 *                  vertices and faces lit flat (1), the depth cue with the program's Gouraud tables, some of which are
 *                  turned (2), and render_guard_set's limit with those tables and no cue, where a turned face is left to the
 *                  master (3), each with meshes cut by the near plane and one too
 *                  big for the slave in the middle of the list; and textured faces drawn as pieces (4).
 *    Version:      0.3.0
 *    Created:      28-12-2026
 *    Modified:     29-12-2026 (0.3.0: the master takes meshes at the wait, #1158);
 *                  29-12-2026 (0.2.0: the posted list, #1140)
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>
#include <mic3d.h>
#include <cpu/perf.h>

#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x1FFFE)
#define BACK_COLOUR		RGB1555(1, 0, 0, 0)
#define SPRITE_PRIORITY		4

#define FOV_ANGLE		DEG2ANGLE(90.0f)
#define NEAR_LEVEL		6
#define FAR_LEVEL		2
#define SORT_LISTS		512

#define TEXTURE_SIDE		16

// The scenes
#define SCENE_PLAIN		0
#define SCENE_LIGHT		1
#define SCENE_CUE		2
#define SCENE_GUARD		3
#define SCENE_PIECES		4

#ifndef MANY_SCENE
#define MANY_SCENE		SCENE_PLAIN
#endif

// The meshes: ACROSS by DEEP patches of MESH_SIDE units, each one of SHAPES shapes, on the ground
#define ACROSS			5
#define DEEP			20
#define MESHES			(ACROSS * DEEP)
#define MESH_SIDE		8
#define SHAPES			6
// How far in front of the camera the first row is: a check scene's starts behind it, so faces are cut
#define FIRST_ROW		((MANY_SCENE == SCENE_PLAIN) ? 16 : -4)

// The check scenes' big mesh, over the slave's limit of faces (batch.c), in the middle of the list
#define BIG_SIDE		8
#define BIG_POINTS		((BIG_SIDE + 1) * (BIG_SIDE + 1))
#define BIG_FACES		(BIG_SIDE * BIG_SIDE)
#define BIG_AT			(MESHES / 2)

#define PLACES			8
// Equal frames drawn: the last is timed
#define SETTLE			2

#define GUARD_LIMIT		200

// The pieces scene: the texture's rows of pieces, and how far a face is drawn as them
#define PIECE_ROWS		4
#define PIECE_FAR		FIX16(24.0f)

// The Gouraud tables: libmic3d's pool, then the program's, which the unlit Gouraud faces share
#define POOL_TABLES		1024
#define SHARED_TABLES		64
#define CUE_LEVELS		8
#define CUE_FAR			FIX16(150.0f)

// The modes. SPLIT_FROM_n splits the meshes of at least n points and draws the others on the master
enum {
	MODE_ALONE,
	MODE_SPLIT_FROM_0,
	MODE_SPLIT_FROM_15,
	MODE_SPLIT_FROM_25,
	MODE_SPLIT_FROM_35,
	MODE_BATCH,		// render_meshes_xform, whole meshes to the slave
	MODE_ALONE_AGAIN,	// the control: what the order and the code's place do to the same work
	MODE_POST,		// render_meshes_post and render_meshes_wait, the slave alone
	MODE_TAKE_0,		// the same, waited for at once: the master takes meshes (#1158)
	MODE_TAKE_SHORT,	// after some work of its own
	MODE_TAKE_LONG,		// after more work than the slave's time
	MODES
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
static texture_t _texture;
static vdp1_gouraud_table_t _pool[POOL_TABLES];

// Columns and rows of faces of each shape: 4, 9, 15, 20, 25 and 35 points
static const uint8_t _shape_sides[SHAPES][2] = {
	{ 1, 1 }, { 2, 2 }, { 4, 2 }, { 4, 3 }, { 4, 4 }, { 6, 4 }
};

static fix16_vec3_t _points[SHAPES + 1][BIG_POINTS];
static fix16_vec3_t _normals[SHAPES + 1][BIG_POINTS];
static fix16_vec3_t _face_normals[SHAPES + 1][BIG_FACES];
static polygon_t _polygons[SHAPES + 1][BIG_FACES];
static attribute_t _attributes[SHAPES + 1][BIG_FACES];
static mesh_t _meshes[SHAPES + 1];
static const mesh_t *_order_mesh[MESHES];
static fix16_mat43_t _worlds[MESHES];
static render_mesh_instance_t _instances[MESHES];

// The camera's x, and how far it looks aside 16 units ahead, in units
static const int8_t _places[PLACES][2] = {
	{ 0, 0 }, { 4, -3 }, { -4, 3 }, { 0, 7 }, { 6, -8 }, { -6, 5 }, { 2, -5 }, { -2, -7 }
};

static cpu_perf_t _master[MODES];
static uint32_t _slave_ticks[MODES];
static uint32_t _commands[MODES];
static uint32_t _bytes[MODES];
static uint32_t _drawn[MODES];
// The loops of the master's own work before the wait, by posted mode from MODE_TAKE_0: about 10 and 40 ms of the
// scene's 21 to 50 of the slave's, by the loop's four or five cycles a turn. //? not timed; the report gives the time
#define TAKE_MODES		3
static const uint32_t _take_loops[TAKE_MODES] = { 0, 60000, 300000 };

#define POSTED_MODES		(MODES - MODE_POST)

// Of each posted mode's timed frames: the post, the master's time between it and the wait, the wait and render_end
enum {
	PART_POST,
	PART_FREE,
	PART_WAIT,
	PART_END,
	PARTS
};
static cpu_perf_t _parts[POSTED_MODES][PARTS];

// The memory the master takes meshes with, given in the take modes and taken back in MODE_POST (#1158)
#define TAKE_RECORDS		512
static uint8_t _taken_memory[RENDER_MESHES_MEMORY_SIZE(TAKE_RECORDS)];
// Each place's master time of each mode, in microseconds
static uint32_t _place_us[PLACES][MODES];

// A shape of columns by rows faces, MESH_SIDE units across and deep, its points up and down by a unit
static void
_shape_make(uint32_t s, uint32_t columns, uint32_t rows)
{
	uint32_t p = 0;

	for (uint32_t r = 0; r <= rows; r++) {
		for (uint32_t c = 0; c <= columns; c++, p++) {
			_points[s][p].x = fix16_int32_from((int32_t)(c * MESH_SIDE) - (MESH_SIDE * (int32_t)columns / 2))
				/ (int32_t)columns;
			_points[s][p].y = fix16_int32_from((int32_t)((c * r) & 1));
			_points[s][p].z = fix16_int32_from((int32_t)(r * MESH_SIDE)) / (int32_t)rows;

			// Tilted as the points go up and down, so the lights give each its own colour
			_normals[s][p].x = fix16_sin(DEG2ANGLE(20.0f) * (int32_t)(c + r));
			_normals[s][p].y = fix16_cos(DEG2ANGLE(20.0f) * (int32_t)(c + r));
			_normals[s][p].z = FIX16(0.0f);
		}
	}

	uint32_t f = 0;

	for (uint32_t r = 0; r < rows; r++) {
		for (uint32_t c = 0; c < columns; c++, f++) {
			const uint32_t corner = (r * (columns + 1)) + c;
			polygon_t * const polygon = &_polygons[s][f];
			attribute_t * const attribute = &_attributes[s][f];

			polygon->indices.p0 = (uint16_t)corner;
			polygon->indices.p1 = (uint16_t)(corner + 1);
			polygon->indices.p2 = (uint16_t)(corner + columns + 2);
			polygon->indices.p3 = (uint16_t)(corner + columns + 1);
			polygon->flags.sort_type = SORT_TYPE_CENTER;
			polygon->flags.plane_type = PLANE_TYPE_DOUBLE;
			polygon->flags.use_texture = ((MANY_SCENE == SCENE_PLAIN) || ((f & 1) == 0));

			_face_normals[s][f] = _normals[s][corner];

			attribute->control.link_type = LINK_TYPE_JUMP_ASSIGN;

			if (polygon->flags.use_texture) {
				attribute->control.command = COMMAND_TYPE_DISTORTED_SPRITE;
				attribute->draw_mode.color_mode = VDP1_CMDT_CM_RGB_32768;
				attribute->texture_slot = 0;
			} else {
				attribute->control.command = COMMAND_TYPE_POLYGON;
				attribute->palette_data.base_color = RGB1555(1, (4 * f) & 31, (8 + (3 * c)) & 31, 16);
			}

			// The program's Gouraud tables, which a turned face takes in another order: the master's alone
			if (((MANY_SCENE == SCENE_CUE) || (MANY_SCENE == SCENE_GUARD)) && ((f % 3) == 0)) {
				attribute->draw_mode.cc_mode = VDP1_CMDT_CC_GOURAUD;
				attribute->shading_slot = (gst_slot_t)(f % SHARED_TABLES);
			}
		}
	}

	_meshes[s].points = _points[s];
	_meshes[s].points_count = (rows + 1) * (columns + 1);
	_meshes[s].normals = _normals[s];
	_meshes[s].polygon_normals = _face_normals[s];
	_meshes[s].polygons = _polygons[s];
	_meshes[s].attributes = _attributes[s];
	_meshes[s].polygons_count = rows * columns;
	_meshes[s].bound.radius = MESH_BOUND_NONE;
}

static void
_shapes_make(void)
{
	for (uint32_t s = 0; s < SHAPES; s++) {
		_shape_make(s, _shape_sides[s][0], _shape_sides[s][1]);
	}

	_shape_make(SHAPES, BIG_SIDE, BIG_SIDE);
}

static void
_scene_make(void)
{
	for (uint32_t m = 0; m < MESHES; m++) {
		// 7 is coprime to SHAPES, so shapes are spread over the grid and not one a column
		_order_mesh[m] = &_meshes[(m * 7) % SHAPES];

		if ((MANY_SCENE != SCENE_PLAIN) && (m == BIG_AT)) {
			_order_mesh[m] = &_meshes[SHAPES];
		}

		_instances[m].mesh = _order_mesh[m];
		_instances[m].world_matrix = &_worlds[m];

		fix16_mat43_identity(&_worlds[m]);
		_worlds[m].translation.x =
			fix16_int32_from((int32_t)(m % ACROSS) * MESH_SIDE - ((ACROSS - 1) * MESH_SIDE / 2));
		_worlds[m].translation.z = fix16_int32_from(-FIRST_ROW - ((int32_t)(m / ACROSS) * MESH_SIDE));
	}
}

static void
_texture_make(void)
{
	vdp1_vram_partitions_t partitions;

	vdp1_vram_partitions_get(&partitions);

	volatile uint16_t *texel = (volatile uint16_t *)partitions.texture_base;

	_texture.vram_index = TEXTURE_VRAM_INDEX(texel);
	_texture.size = TEXTURE_SIZE(TEXTURE_SIDE, TEXTURE_SIDE);

	for (uint32_t y = 0; y < TEXTURE_SIDE; y++) {
		for (uint32_t x = 0; x < TEXTURE_SIDE; x++) {
			const bool light = (((x / 4) ^ (y / 4)) & 1) != 0;

			*texel++ = (light ? RGB1555(1, 22, 22, 22) : RGB1555(1, 8, 8, 8)).raw;
		}
	}

	tlist_set(&_texture, 1);
}

// What a check scene turns on: the lights and the pool, the depth cue and the program's tables, or the limit
static void
_scene_set(void)
{
	vdp1_vram_partitions_t partitions;

	vdp1_vram_partitions_get(&partitions);

	const vdp1_vram_t tables = (vdp1_vram_t)&partitions.gouraud_base[POOL_TABLES];

	light_gst_set(_pool, POOL_TABLES, (vdp1_vram_t)partitions.gouraud_base);
	gst_set(tables);

	// The program's tables, and the cue's levels after them: from 8 lighter to 8 darker
	for (uint32_t t = 0; t < (SHARED_TABLES + CUE_LEVELS); t++) {
		const uint32_t level = 24 - ((t * 5) & 15);
		volatile uint16_t * const table = (volatile uint16_t *)(tables + (t * sizeof(vdp1_gouraud_table_t)));

		for (uint32_t k = 0; k < 4; k++) {
			table[k] = RGB1555(1, level & 31, (level + k) & 31, level & 31).raw;
		}
	}

	if (MANY_SCENE == SCENE_LIGHT) {
		const fix16_vec3_t dir = FIX16_VEC3_INITIALIZER(0.6f, 0.8f, 0.0f);

		light_dir_set(0, &dir);
		light_color_set(0, RGB1555(1, 28, 24, 20));
		light_toggle(0, true);
		render_enable(RENDER_FLAGS_LIGHTING | RENDER_FLAGS_FLAT_LIGHTING);
	}

	if (MANY_SCENE == SCENE_CUE) {
		render_depth_cue_set(tables + (SHARED_TABLES * sizeof(vdp1_gouraud_table_t)), CUE_LEVELS, FIX16(8.0f),
			CUE_FAR);
		render_enable(RENDER_FLAGS_DEPTH_CUE);
	}

	if (MANY_SCENE == SCENE_GUARD) {
		render_guard_set(GUARD_LIMIT);
	}

	if (MANY_SCENE == SCENE_PIECES) {
		static texture_pieces_t pieces;

		(void)tlist_pieces_make(&pieces, &_texture, VDP1_CMDT_CM_RGB_32768, 1, PIECE_ROWS, 0);
		tlist_pieces_set(&pieces, 1);
		render_subdivide_set(PIECE_FAR);
	}
}

static void
_camera_place(uint32_t place)
{
	const fix16_t x = fix16_int32_from(_places[place][0]);
	const camera_t camera = {
		.position = { .x = x, .y = FIX16(10.0f), .z = FIX16(0.0f) },
		.target = { .x = x + fix16_int32_from(_places[place][1]), .y = FIX16(2.0f), .z = FIX16(-24.0f) },
		.up = { .x = FIX16(0.0f), .y = FIX16(-1.0f), .z = FIX16(0.0f) }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);
}

static uint32_t
_hash_word(uint32_t hash, uint32_t word)
{
	return (hash ^ word) * 0x01000193UL;
}

// FNV-1a over the bytes of the command tables, as far as the frame's count and a few before it (the subroutine's link
// and what the SDK keeps first), and, in a check scene, of the Gouraud tables of libmic3d's pool
static uint32_t
_list_bytes(uint32_t commands)
{
	vdp1_vram_partitions_t partitions;

	vdp1_vram_partitions_get(&partitions);

	const volatile uint32_t * const words = (const volatile uint32_t *)partitions.cmdt_base;
	const uint32_t count = ((commands + 8) * sizeof(vdp1_cmdt_t)) / 4;
	const volatile uint32_t * const tables = (const volatile uint32_t *)partitions.gouraud_base;
	uint32_t hash = 0x811C9DC5UL;

	for (uint32_t w = 0; w < count; w++) {
		hash = _hash_word(hash, words[w]);
	}

	for (uint32_t w = 0; (MANY_SCENE != SCENE_PLAIN) && (w < ((POOL_TABLES * sizeof(vdp1_gouraud_table_t)) / 4));
		w++) {
		hash = _hash_word(hash, tables[w]);
	}

	return hash;
}

// FNV-1a over what the VDP1 draws from the list, command by command in the order it takes them: each one's words but
// where the next is, with its Gouraud table's entries in place of where the table is, and a character's words only
// where a character is drawn (mic3d_guard.py's list_drawn)
static uint32_t
_list_drawn(void)
{
	const volatile uint16_t * const vram = (const volatile uint16_t *)VDP1_VRAM(0);
	uint32_t hash = 0x811C9DC5UL;
	uint32_t at = 0;
	uint32_t back = 0;

	for (uint32_t n = 0; n < 4096; n++) {
		const volatile uint16_t * const cmdt = &vram[at / 2];
		const uint16_t ctrl = cmdt[0];

		if ((ctrl & 0x8000) != 0) {
			break;
		}

		if ((ctrl & 0x4000) == 0) {
			const uint32_t command = ctrl & 15;
			const uint16_t mode = cmdt[2];

			hash = _hash_word(hash, ((uint32_t)(ctrl & 0x8FFF) << 16) | mode);
			hash = _hash_word(hash, cmdt[3]);

			if (command < 4) {
				hash = _hash_word(hash, ((uint32_t)cmdt[4] << 16) | cmdt[5]);
			}

			for (uint32_t k = 6; k < 14; k += 2) {
				hash = _hash_word(hash, ((uint32_t)cmdt[k] << 16) | cmdt[k + 1]);
			}

			// CMDPMOD's bit 2 is Gouraud shading, of commands 0 to 6 (VDP1 User's Manual ST-013-R3, 6.4)
			if ((command < 8) && ((mode & 4) != 0)) {
				const volatile uint16_t * const table = &vram[cmdt[14] * 4];

				for (uint32_t k = 0; k < 4; k++) {
					hash = _hash_word(hash, table[k]);
				}
			}
		}

		// CMDCTRL's JP: bit 14 skips the command, and the two under it say where the next is: right after, at the
		// link, at the link as a subroutine, or back from it (6.2)
		const uint32_t jump = (ctrl >> 12) & 3;
		const uint32_t after = at + 32;
		const uint32_t link = (uint32_t)cmdt[1] * 8;

		at = (jump == 0) ? after : ((jump == 3) ? back : link);

		if (jump == 2) {
			back = after;
		}
	}

	return hash;
}

static void
_part_start(uint32_t mode, uint32_t part, bool timed)
{
	if (timed) {
		cpu_perf_start(&_parts[mode - MODE_POST][part]);
	}
}

static void
_part_stop(uint32_t mode, uint32_t part, bool timed)
{
	if (timed) {
		cpu_perf_stop(&_parts[mode - MODE_POST][part]);
	}
}

// The master's own work, which touches nothing of libmic3d's
static void
_master_busy(uint32_t loops)
{
	for (uint32_t i = 0; i < loops; i++) {
		__asm__ volatile ("nop");
	}
}

static void
_meshes_post(uint32_t mode, bool timed)
{
	render_cpus_set(RENDER_CPUS_SPLIT);
	render_meshes_memory_set((mode == MODE_POST) ? NULL : _taken_memory, sizeof(_taken_memory));

	_part_start(mode, PART_POST, timed);
	render_meshes_post(_instances, MESHES);
	_part_stop(mode, PART_POST, timed);

#ifdef MANY_CALL
	render_cull_set(RENDER_CULL_ALL);
#endif

	// MODE_POST waits for the slave by the job system's call, not libmic3d's: its wait finds nothing to take
	_part_start(mode, PART_FREE, timed);

	if (mode == MODE_POST) {
		cpu_jobs_wait();
	} else {
		_master_busy(_take_loops[mode - MODE_TAKE_0]);
	}

	_part_stop(mode, PART_FREE, timed);

	_part_start(mode, PART_WAIT, timed);
	render_meshes_wait();
	_part_stop(mode, PART_WAIT, timed);
}

static void
_meshes_draw(uint32_t mode, bool timed)
{
	// Meshes from this many points on are split, none for a mode that doesn't split
	static const uint16_t from[MODES] = { UINT16_MAX, 0, 15, 25, 35, UINT16_MAX, UINT16_MAX, UINT16_MAX,
		UINT16_MAX, UINT16_MAX, UINT16_MAX };

	if (mode >= MODE_POST) {
		_meshes_post(mode, timed);

		return;
	}

	if (mode == MODE_BATCH) {
		render_cpus_set(RENDER_CPUS_SPLIT);
		render_meshes_xform(_instances, MESHES);

		return;
	}

	for (uint32_t m = 0; m < MESHES; m++) {
		const mesh_t * const mesh = _order_mesh[m];

		render_cpus_set((mesh->points_count >= from[mode]) ? RENDER_CPUS_SPLIT : RENDER_CPUS_MASTER);
		render_mesh_xform(mesh, &_worlds[m]);
	}
}

static void
_frame_draw(uint32_t mode, bool timed)
{
	if (timed) {
		cpu_perf_start(&_master[mode]);
	}

	_meshes_draw(mode, timed);

	if (mode >= MODE_POST) {
		_part_start(mode, PART_END, timed);
		render_end();
		_part_stop(mode, PART_END, timed);
	} else {
		render_end();
	}

	if (timed) {
		cpu_perf_stop(&_master[mode]);
		_slave_ticks[mode] += cpu_perf_ticks_get(render_slave_perf_get());
		_commands[mode] += render_cmdt_count_get();
	}

	vdp1_sync_render();
	vdp1_sync();
	vdp2_sync();
	vdp2_sync_wait();
	vdp1_sync_wait();
}

static void
_table_show(uint32_t pass)
{
	static const char * const names[MODES] = { "alone", "split 0", "split 15", "split 25", "split 35", "whole",
		"alone 2", "posted", "take 0", "take 10", "take 40" };

	dbgio_printf("\x1B[H\x1B[2J#1125 scene %u pass %lu\n\n"
		"mode     master slave cmds    drawn\n"
		"             us ticks\n", MANY_SCENE, (unsigned long)pass);

	for (uint32_t mode = 0; mode < MODES; mode++) {
		dbgio_printf("%-8s %6lu %5lu %4lu %08lX\n", names[mode],
			(unsigned long)(cpu_perf_us_get(&_master[mode]) / PLACES),
			(unsigned long)(_slave_ticks[mode] / PLACES), (unsigned long)(_commands[mode] / PLACES),
			(unsigned long)_drawn[mode]);
	}

	dbgio_printf("\n#1140 #1158 us\nmode    post   work   wait    end\n");

	for (uint32_t mode = MODE_POST; mode < MODES; mode++) {
		const cpu_perf_t * const parts = _parts[mode - MODE_POST];

		dbgio_printf("%-7s %4lu %6lu %6lu %6lu\n", names[mode],
			(unsigned long)(cpu_perf_us_get(&parts[PART_POST]) / PLACES),
			(unsigned long)(cpu_perf_us_get(&parts[PART_FREE]) / PLACES),
			(unsigned long)(cpu_perf_us_get(&parts[PART_WAIT]) / PLACES),
			(unsigned long)(cpu_perf_us_get(&parts[PART_END]) / PLACES));
	}

	dbgio_flush();
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, BACK_COLOUR);
	vdp2_tvmd_display_set();
}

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
	cpu_jobs_init();
	cpu_perf_init();

	mic3d_init(&_workarea);
	render_perspective_set(FOV_ANGLE);
	render_near_level_set(NEAR_LEVEL);
	render_far_level_set(FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SORT_LISTS);

	_texture_make();
	_shapes_make();
	_scene_make();

	if (MANY_SCENE != SCENE_PLAIN) {
		_scene_set();
	}

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	vdp2_tvmd_display_set();

#ifdef MANY_HOLD
	// One place and one mode for ever, for a profile (chevoz_headless --profile)
	_camera_place(0);

	while (true) {
		_frame_draw(MANY_HOLD, false);
	}
#endif

	// Modes in the order of a place: a rotation of them, reversed in the second half of the places
	for (uint32_t pass = 1; true; pass++) {
		for (uint32_t mode = 0; mode < MODES; mode++) {
			cpu_perf_clear(&_master[mode]);
			_slave_ticks[mode] = 0;
			_commands[mode] = 0;
			_bytes[mode] = 0;
			_drawn[mode] = 0;
		}

		for (uint32_t m = 0; m < POSTED_MODES; m++) {
			for (uint32_t part = 0; part < PARTS; part++) {
				cpu_perf_clear(&_parts[m][part]);
			}
		}

		for (uint32_t p = 0; p < PLACES; p++) {
			_camera_place(p);

			for (uint32_t o = 0; o < MODES; o++) {
				const uint32_t turn = (p + o) % MODES;
				const uint32_t mode = (p < (PLACES / 2)) ? turn : (MODES - 1 - turn);

				const uint32_t before = cpu_perf_us_get(&_master[mode]);

				for (uint32_t i = 0; i < SETTLE; i++) {
					_frame_draw(mode, i == (SETTLE - 1));
				}

				_place_us[p][mode] = cpu_perf_us_get(&_master[mode]) - before;

				_bytes[mode] = _hash_word(_bytes[mode], _list_bytes(render_cmdt_count_get()));
				_drawn[mode] = _hash_word(_drawn[mode], _list_drawn());
			}
		}

		_table_show(pass);

		if (pass == 1) {
			for (uint32_t mode = 0; mode < MODES; mode++) {
				printf("mode %lu master %lu slave %lu commands %lu bytes %08lX drawn %08lX\n",
					(unsigned long)mode, (unsigned long)(cpu_perf_us_get(&_master[mode]) / PLACES),
					(unsigned long)(_slave_ticks[mode] / PLACES),
					(unsigned long)(_commands[mode] / PLACES), (unsigned long)_bytes[mode],
					(unsigned long)_drawn[mode]);
			}

			for (uint32_t p = 0; p < PLACES; p++) {
				printf("place %lu", (unsigned long)p);

				for (uint32_t mode = 0; mode < MODES; mode++) {
					printf(" %lu", (unsigned long)_place_us[p][mode]);
				}

				printf("\n");
			}

			for (uint32_t m = 0; m < POSTED_MODES; m++) {
				printf("parts %lu %lu %lu %lu %lu\n", (unsigned long)(MODE_POST + m),
					(unsigned long)(cpu_perf_us_get(&_parts[m][PART_POST]) / PLACES),
					(unsigned long)(cpu_perf_us_get(&_parts[m][PART_FREE]) / PLACES),
					(unsigned long)(cpu_perf_us_get(&_parts[m][PART_WAIT]) / PLACES),
					(unsigned long)(cpu_perf_us_get(&_parts[m][PART_END]) / PLACES));
			}

			printf("done\n");
		}
	}
}
