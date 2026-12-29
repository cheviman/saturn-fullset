/**
 *    Name:         main.c
 *    Description:  libmic3d's two lists' test program (#1142): draws ML_FRAMES_COUNT frames of lists.h's commands and a
 *                  lit mesh and holds the last, with one list (ML_DISC_ONE) or two (ML_DISC_TWO), and leaves in VDP2
 *                  VRAM the line each drawing started at and whether a list was being drawn when render_end() was
 *                  called and when it returned. The other discs ask for what libmic3d must stop on. mic3d_lists.py
 *                  runs and checks them.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "lists.h"

#ifndef ML_DISC
#error "ML_DISC: the disc, one of lists.h's"
#endif

#ifndef ML_FRAMES_COUNT
#define ML_FRAMES_COUNT 30
#endif

#define TWO_LISTS (ML_DISC != ML_DISC_ONE)
#define SPLIT (ML_DISC == ML_DISC_SPLIT)
// The split disc and its twin draw with no lighting, which the split has no place for.
#define LIT ((ML_DISC != ML_DISC_SPLIT) && (ML_DISC != ML_DISC_UNLIT))

#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define SPRITE_PRIORITY 6

// CMDPMOD with ECD and SPD on, as a part with no character needs (VDP1 User's Manual ST-013-R3, chapter 9, page 156).
#define POLYGON_PMOD 0x00C0

// The camera is the identity, in front of it is z < 0: the mesh stands 30 units away, the commands behind it.
#define MESH_DEPTH 30
#define MESH_HALF 8
#define COMMAND_DEPTH 40
#define SORT_LIST_COUNT 256
#define LIGHT_TABLES 32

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

static sort_list_t _sort_lists[SORT_LIST_COUNT];

#define MESH_POINTS ((ML_MESH_SIDE + 1) * (ML_MESH_SIDE + 1))

static fix16_vec3_t _points[MESH_POINTS];
static fix16_vec3_t _normals[MESH_POINTS];
static polygon_t _polygons[ML_MESH_FACES];
static attribute_t _attributes[ML_MESH_FACES];
static mesh_t _mesh;
static fix16_mat43_t _world;
static vdp1_gouraud_table_t _light_gouraud[LIGHT_TABLES];

static volatile uint32_t _fields;
// The split disc's: the line its drawing was started at, and the lists started
static volatile uint32_t _split_line;
static volatile uint32_t _split_calls;

// The lists whose drawing has ended: the render callback's.
static volatile uint32_t _drawn;

static void
_render_end_count(void *work __unused)
{
	_drawn++;
}

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

static void
_vblank_out(void *work __unused)
{
	if (vdp1_sync_busy()) {
		return;
	}

	render_list_call();
	vdp1_sync_render();

	/* VCNT holds what was last latched */
	vdp2_tvmd_extern_latch();

	const uint32_t line = vdp2_tvmd_vcount_get();

	vdp1_sync();

	/* A call that had a list to start */
	if (vdp1_sync_busy()) {
		/* At VBLANK-OUT itself VCNT still reads the frame's last line, 511 */
		_split_line = (line >= 0x1F0) ? 0 : line;
		_split_calls++;
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set((ML_DISC == ML_DISC_DOUBLE) ? VDP2_TVMD_INTERLACE_DOUBLE : VDP2_TVMD_INTERLACE_NONE,
	    VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

static void
_mesh_make(void)
{
	for (uint32_t y = 0; y <= ML_MESH_SIDE; y++) {
		for (uint32_t x = 0; x <= ML_MESH_SIDE; x++) {
			const uint32_t i = (y * (ML_MESH_SIDE + 1)) + x;
			const int32_t step = (2 * MESH_HALF) / ML_MESH_SIDE;

			_points[i].x = fix16_int32_from(((int32_t)x * step) - MESH_HALF);
			_points[i].y = fix16_int32_from(((int32_t)y * step) - MESH_HALF);
			_points[i].z = 0;
			_normals[i].z = FIX16(1.0f);
		}
	}

	for (uint32_t i = 0; i < ML_MESH_FACES; i++) {
		const uint32_t at = ((i / ML_MESH_SIDE) * (ML_MESH_SIDE + 1)) + (i % ML_MESH_SIDE);

		_polygons[i].flags.sort_type = SORT_TYPE_CENTER;
		_polygons[i].flags.plane_type = PLANE_TYPE_DOUBLE;
		_polygons[i].indices.p0 = at;
		_polygons[i].indices.p1 = at + 1;
		_polygons[i].indices.p2 = at + ML_MESH_SIDE + 2;
		_polygons[i].indices.p3 = at + ML_MESH_SIDE + 1;

		_attributes[i].control.command = COMMAND_TYPE_POLYGON;
		_attributes[i].control.link_type = LINK_TYPE_JUMP_ASSIGN;
		_attributes[i].draw_mode.raw = POLYGON_PMOD;
		_attributes[i].draw_mode.cc_mode = VDP1_CMDT_CC_GOURAUD;
		_attributes[i].palette_data.base_color = RGB1555(1, 16, 16, 16);
	}

	_mesh.points = _points;
	_mesh.points_count = MESH_POINTS;
	_mesh.normals = _normals;
	_mesh.polygons = _polygons;
	_mesh.attributes = _attributes;
	_mesh.polygons_count = ML_MESH_FACES;

	fix16_mat43_identity(&_world);
	_world.translation.z = fix16_int32_from(-MESH_DEPTH);
}

static void
_commands_insert(uint32_t frame, uint32_t count)
{
	vdp1_cmdt_t cmdt = { 0 };

	cmdt.cmd_ctrl = VDP1_CMDT_POLYGON;
	cmdt.cmd_pmod = POLYGON_PMOD;

	for (uint32_t i = 0; i < count; i++) {
		int16_t x = -(ML_SCREEN_WIDTH / 2);
		int16_t y = -(ML_SCREEN_HEIGHT / 2);
		int16_t width = ML_SCREEN_WIDTH;
		int16_t height = ML_SCREEN_HEIGHT;

		if (i >= ML_BIG) {
			x += ((i - ML_BIG) % ML_COLUMNS) * ML_PITCH;
			y += ((i - ML_BIG) / ML_COLUMNS) * ML_PITCH;
			width = ML_SIDE;
			height = ML_SIDE;
		}

		cmdt.cmd_colr = 0x8000 | ((i * 397) + (frame * 1057));
		cmdt.cmd_vertices[0].x = x;
		cmdt.cmd_vertices[0].y = y;
		cmdt.cmd_vertices[1].x = x + width - 1;
		cmdt.cmd_vertices[1].y = y;
		cmdt.cmd_vertices[2].x = x + width - 1;
		cmdt.cmd_vertices[2].y = y + height - 1;
		cmdt.cmd_vertices[3].x = x;
		cmdt.cmd_vertices[3].y = y + height - 1;

		/* The big ones behind, so that the small ones show */
		render_cmdt_nocheck_insert(&cmdt, fix16_int32_from(-((i < ML_BIG) ? (COMMAND_DEPTH + 1) : COMMAND_DEPTH)));
	}
}

static void
_frame_make(uint32_t frame)
{
	/* The light turns a little every frame: the tables change with it */
	const fix16_vec3_t dir = {
		.x = fix16_int32_from((int32_t)(frame % 8) - 4) / 8,
		.y = 0,
		.z = FIX16(-1.0f)
	};

	light_dir_set(0, &dir);

	_commands_insert(frame, (ML_DISC == ML_DISC_LONG) ? (ML_HALF + 1) : ML_COMMANDS);

	if (ML_DISC != ML_DISC_LONG) {
		render_mesh_xform(&_mesh, &_world);
	}
}

static void
_record_write(const uint32_t *record)
{
	volatile uint32_t * const vram = (volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + ML_RECORD_OFFSET);

	for (uint32_t i = 0; i <= ML_W_DONE; i++) {
		vram[i] = record[i];
	}
}

int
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

	if (ML_DISC != ML_DISC_DOUBLE) {
		vdp1_sync_interval_set((ML_DISC == ML_DISC_AUTO) ? 0 : -1);
	}

	render_sort_depth_set(_sort_lists, SORT_LIST_COUNT);

	vdp1_vram_partitions_t partitions;
	vdp1_vram_partitions_get(&partitions);
	light_gst_set(_light_gouraud, LIGHT_TABLES, (vdp1_vram_t)partitions.gouraud_base);
	light_color_set(0, RGB1555(1, 31, 31, 31));
	light_toggle(0, true);

	if (LIT) {
		render_enable(RENDER_FLAGS_LIGHTING);
	}

	_mesh_make();

	if (TWO_LISTS) {
		render_two_lists_set(true);
	}

	vdp_sync_vblank_in_set(_vblank_in, NULL);
	vdp1_sync_render_set(_render_end_count, NULL);

	if (SPLIT) {
		vdp_sync_vblank_out_set(_vblank_out, NULL);
	}

	uint32_t record[ML_W_DONE + 1] = {
		[ML_W_MAGIC] = ML_MAGIC,
		[ML_W_DISC] = ML_DISC,
		[ML_W_LINE_MIN] = UINT32_MAX,
		[ML_W_DONE] = ML_DONE
	};

	uint32_t fields = 0;

	for (uint32_t frame = 0; frame < ML_FRAMES_COUNT; frame++) {
		if (frame == ML_SKIP) {
			fields = _fields;
		}

		_frame_make(frame);

		if (!TWO_LISTS) {
			vdp1_sync_wait();
		}

		/* The list before, its drawing not ended: no callback of it yet, and CEF, which the change clears, at 0 */
		const bool drawing = (_drawn < frame) && (vdp1_transfer_status_get().cef == 0);

		// The loop has nothing else to do: the wait for the list before to be called is left out of the time, as a
		// program that has its next frame to make would leave it.
		while (SPLIT && (_split_calls < frame)) {
		}

		const uint16_t start = cpu_frt_count_get();

		if (SPLIT) {
			render_list_send();
		} else {
			render_end();
		}

		const uint16_t took = (uint16_t)(cpu_frt_count_get() - start);
		const bool idle = (vdp1_transfer_status_get().cef != 0);

		uint32_t line;

		if (SPLIT) {
			/* The line of the last list started, the one before this */
			line = _split_line;
		} else {
			vdp1_sync_render();

			/* VCNT holds what was last latched */
			vdp2_tvmd_extern_latch();
			line = vdp2_tvmd_vcount_get();

			vdp1_sync();
		}

		if (frame >= ML_SKIP) {
			record[ML_W_LINE_MIN] = min(record[ML_W_LINE_MIN], line);
			record[ML_W_LINE_MAX] = max(record[ML_W_LINE_MAX], line);
			record[ML_W_LINE_SUM] += line;
			record[ML_W_CALLED_DRAWING] += drawing ? 1 : 0;
			record[ML_W_RETURNED_IDLE] += idle ? 1 : 0;
			record[ML_W_SEND_MAX] = max(record[ML_W_SEND_MAX], (uint32_t)took);
			record[ML_W_SEND_SUM] += took;
		}

		record[ML_W_FRAMES]++;
	}

	record[ML_W_FIELDS] = _fields - fields;

	/* The split disc's last list is started by the handler */
	while (SPLIT && (_split_calls < ML_FRAMES_COUNT)) {
	}

	vdp1_sync_wait();
	_record_write(record);

	while (true) {
	}
}
