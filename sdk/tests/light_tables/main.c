/**
 *    Name:         main.c
 *    Description:  One lit room of textured faces of 16 colours, drawn twice (#1245): as satasset makes it with --lamps on
 *                  the left, and on the right with the options its disc adds (CMakeLists.txt). Each room is drawn alone
 *                  first and the VDP1's time of it kept, then both are shown. light_tables.py reads the record.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Author:       Sebastian Toyos
 */

#include <string.h>

#include <dbgio.h>
#include <mic3d.h>
#include <vdp2.h>

#include "room_left.h"
#include "room_right.h"

#define SCREEN_WIDTH	320
#define SCREEN_HEIGHT	224
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)
// Turned and seen as sdk/tests/mic3d/lamps.c's room, which this is.
#define TURN_X		28
#define TURN_Y		(-38)
#define ROOM_X		80
#define ROOM_Y		14
#define ROOM_Z		(-100)
#define SPRITE_PRIORITY	6
#define SORT_LISTS	512
#define ROOMS		2
// Each room's characters and tables, and its Gouraud tables, from here on in VDP1 VRAM.
#define ROOM_VRAM	0x20000
#define ROOM_STRIDE	0x10000
#define ROOM_GOURAUDS	0x8000
#define DRAWS		8
// EDSR's CEF: the draw end command was fetched since the last drawing began (ST-013-R3 4.6, p. 53).
#define EDSR_ADDRESS	0x25D00010
#define DRAW_ENDED()	((*(volatile uint16_t *)EDSR_ADDRESS & 0x0002) != 0)
// The record, in VDP2 VRAM's bank A0, 32-bit words: DONE; then a room each: the VDP1's time of its drawing in
// microseconds, the most of DRAWS; its characters and tables' bytes; its Gouraud tables' bytes; its lookup tables.
#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(0, 0))
#define RECORD_DONE	0x4C544142UL
#define RECORD_ROOM	4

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
static mesh_t _meshes[ROOMS];
static fix16_mat43_t _worlds[ROOMS];
static texture_t _left_textures[ROOM_LEFT_TEXTURES];
static attribute_t _left_attributes[ROOM_LEFT_POLYGONS];
static texture_t _right_textures[ROOM_RIGHT_TEXTURES];
static attribute_t _right_attributes[ROOM_RIGHT_POLYGONS];

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

static vdp1_vram_t
_vram_of(uint32_t room)
{
	return VDP1_VRAM(ROOM_VRAM + (room * ROOM_STRIDE));
}

static void
_words_copy(vdp1_vram_t to, const void *from, uint32_t size)
{
	for (uint32_t w = 0; w < (size / sizeof(uint16_t)); w++) {
		((volatile uint16_t *)to)[w] = ((const uint16_t *)from)[w];
	}
}

static void
_world_set(uint32_t room)
{
	fix16_mat43_t * const world = &_worlds[room];
	fix16_mat33_t turned;

	fix16_mat43_identity(world);
	fix16_mat33_x_rotate(&world->rotation, DEG2ANGLE((float)TURN_X), &turned);
	fix16_mat33_y_rotate(&turned, DEG2ANGLE((float)TURN_Y), &world->rotation);
	world->translation.x = fix16_int32_from((room == 0) ? -ROOM_X : ROOM_X);
	// The world's y goes up and the screen's down
	world->translation.y = fix16_int32_from(-ROOM_Y);
	world->translation.z = fix16_int32_from(ROOM_Z);
}

static void
_room_draw(uint32_t room)
{
	gst_set(_vram_of(room) + ROOM_GOURAUDS);
	if (room == 0) {
		tlist_set(_left_textures, ROOM_LEFT_TEXTURES);
	} else {
		tlist_set(_right_textures, ROOM_RIGHT_TEXTURES);
	}
	render_mesh_xform(&_meshes[room], &_worlds[room]);
}

// The VDP1's time of a drawing of one room alone, the most of DRAWS.
static uint32_t
_room_time(uint32_t room)
{
	uint32_t most = 0;

	for (uint32_t i = 0; i < DRAWS; i++) {
		cpu_perf_t time;

		_room_draw(room);
		render_end();

		cpu_perf_clear(&time);
		cpu_perf_start(&time);
		vdp1_sync_render();
		while (!DRAW_ENDED()) {
		}
		cpu_perf_stop(&time);

		most = max(most, cpu_perf_us_get(&time));

		vdp1_sync();
		vdp1_sync_wait();
	}

	return most;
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
	dbgio_printf("\x1b[2J");
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	camera_type_set(CAMERA_TYPE_ORTHOGRAPHIC);
	render_orthographic_set(FIX16((float)(SCREEN_WIDTH * SCREEN_WIDTH) / SCREEN_HEIGHT));
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	cpu_perf_init();

	_words_copy(_vram_of(0), room_left_characters, ROOM_LEFT_CHARACTERS_SIZE);
	_words_copy(_vram_of(0) + ROOM_GOURAUDS, room_left_gourauds, sizeof(room_left_gourauds));
	(void)memcpy(_left_textures, room_left_textures, sizeof(_left_textures));
	(void)memcpy(_left_attributes, room_left_attributes, sizeof(_left_attributes));
	tlist_mesh_place(_left_textures, ROOM_LEFT_TEXTURES, _left_attributes, ROOM_LEFT_POLYGONS, _vram_of(0), 0);
	_meshes[0] = room_left;
	_meshes[0].attributes = _left_attributes;

	_words_copy(_vram_of(1), room_right_characters, ROOM_RIGHT_CHARACTERS_SIZE);
	_words_copy(_vram_of(1) + ROOM_GOURAUDS, room_right_gourauds, sizeof(room_right_gourauds));
	(void)memcpy(_right_textures, room_right_textures, sizeof(_right_textures));
	(void)memcpy(_right_attributes, room_right_attributes, sizeof(_right_attributes));
	tlist_mesh_place(_right_textures, ROOM_RIGHT_TEXTURES, _right_attributes, ROOM_RIGHT_POLYGONS, _vram_of(1), 0);
	_meshes[1] = room_right;
	_meshes[1].attributes = _right_attributes;

	_world_set(0);
	_world_set(1);

	const uint32_t times[ROOMS] = { _room_time(0), _room_time(1) };
	const uint32_t characters[ROOMS] = { ROOM_LEFT_CHARACTERS_SIZE, ROOM_RIGHT_CHARACTERS_SIZE };
	const uint32_t gourauds[ROOMS] = { sizeof(room_left_gourauds), sizeof(room_right_gourauds) };
	const uint32_t tables[ROOMS] = { ROOM_LEFT_LOOKUP_TABLES, ROOM_RIGHT_LOOKUP_TABLES };

	for (uint32_t room = 0; room < ROOMS; room++) {
		volatile uint32_t * const record = &RECORD[1 + (room * RECORD_ROOM)];

		record[0] = times[room];
		record[1] = characters[room];
		record[2] = gourauds[room];
		record[3] = tables[room];
		dbgio_printf("\x1b[%lu;%luH%5lu us\n", 2UL, (unsigned long)(1 + (room * 20)), (unsigned long)times[room]);
		dbgio_printf("\x1b[%lu;%luH%lu+%lu B", 3UL, (unsigned long)(1 + (room * 20)), (unsigned long)characters[room],
		    (unsigned long)gourauds[room]);
	}
	dbgio_flush();
	RECORD[0] = RECORD_DONE;

	while (true) {
		_room_draw(0);
		_room_draw(1);
		render_end();
		vdp1_sync_render();
		vdp1_sync();
		vdp2_sync();
		vdp1_sync_wait();
		vdp2_sync_wait();
	}
}
