/**
 *    Name:         lamps.c
 *    Description:  The test disc of the baked lamps that change (#1010): one room twice, side by side, as satasset baked it
 *                  and with one of its two lamps switched off and the other turned down by lamp_group_set. First the
 *                  lamp is switched every frame, and each frame's room is read from the frame buffer: it must be the
 *                  lit one or the unlit one, whole. lamps.py checks the tables, the words and the frame.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include <string.h>
#include "lamps_room.h"
#include "lamps.h"

#ifdef MIC3D_LAMPS_CONTROL
#define LAMPS_TITLE "mic3d_lamps 0.1.0 (#1010) CONTROL"
// The torch's switch writes the other group's tables
#define TORCH lamps_room_lamps_cold
#define TORCH_TABLES LAMPS_ROOM_LAMPS_COLD_TABLES
#else
#define LAMPS_TITLE "mic3d_lamps 0.1.0 (#1010)"
#define TORCH lamps_room_lamps_torch
#define TORCH_TABLES LAMPS_ROOM_LAMPS_TORCH_TABLES
#endif

// The back screen's colour word, the last word of bank B1 (main.c's BACK_VRAM).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + LAMPS_RECORD_OFFSET))
#define SPRITE_PRIORITY 6
#define SORT_LISTS 512

// EDSR's CEF: the draw end command was fetched since the last drawing began (ST-013-R3 4.6, p. 53).
#define EDSR_ADDRESS 0x25D00010
#define DRAW_ENDED() ((*(volatile uint16_t *)EDSR_ADDRESS & 0x0002) != 0)

// The right room in the frame buffer: 512 words a line (ST-013-R3 1.2), the screen's right half under the text.
#define FB_LINE_WORDS 512
#define ROOM_FIRST_LINE 72
#define FNV_OFFSET 0x811C9DC5UL
#define FNV_PRIME 0x01000193UL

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
static mesh_t _meshes[LAMPS_ROOMS];
static fix16_mat43_t _worlds[LAMPS_ROOMS];
// Each room its own characters and lookup tables, so its own textures and attributes.
static texture_t _textures[LAMPS_ROOMS][LAMPS_ROOM_TEXTURES];
static attribute_t _attributes[LAMPS_ROOMS][LAMPS_ROOM_POLYGONS];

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
	return VDP1_VRAM(LAMPS_VRAM + (room * LAMPS_VRAM_STRIDE));
}

static void
_words_copy(vdp1_vram_t to, const void *from, uint32_t size)
{
	for (uint32_t w = 0; w < (size / sizeof(uint16_t)); w++) {
		((volatile uint16_t *)to)[w] = ((const uint16_t *)from)[w];
	}
}

static void
_room_place(uint32_t room)
{
	fix16_mat43_t * const world = &_worlds[room];
	fix16_mat33_t turned;

	_words_copy(_vram_of(room), lamps_room_characters, LAMPS_ROOM_CHARACTERS_SIZE);
	(void)memcpy(_textures[room], lamps_room_textures, sizeof(_textures[room]));
	(void)memcpy(_attributes[room], lamps_room_attributes, sizeof(_attributes[room]));
	tlist_mesh_place(_textures[room], LAMPS_ROOM_TEXTURES, _attributes[room], LAMPS_ROOM_POLYGONS, _vram_of(room), 0);

	_meshes[room] = lamps_room;
	_meshes[room].attributes = _attributes[room];

	fix16_mat43_identity(world);
	fix16_mat33_x_rotate(&world->rotation, DEG2ANGLE((float)LAMPS_TURN_X), &turned);
	fix16_mat33_y_rotate(&turned, DEG2ANGLE((float)LAMPS_TURN_Y), &world->rotation);
	world->translation.x = fix16_int32_from((room == 0) ? -LAMPS_X : LAMPS_X);
	// The world's y goes up and the screen's down
	world->translation.y = fix16_int32_from(-LAMPS_Y);
	world->translation.z = fix16_int32_from(-100);
}

static void
_rooms_draw(void)
{
	for (uint32_t room = 0; room < LAMPS_ROOMS; room++) {
		tlist_set(_textures[room], LAMPS_ROOM_TEXTURES);
		render_mesh_xform(&_meshes[room], &_worlds[room]);
	}
	render_end();
}

// The group's level in the right room, and the master's ticks it took.
static uint32_t
_level_set(const lamp_table_t *tables, uint32_t count, uint32_t level)
{
	cpu_perf_t time;

	cpu_perf_clear(&time);
	cpu_perf_start(&time);
	lamp_group_set(tables, count, _vram_of(1), level);
	cpu_perf_stop(&time);

	return cpu_perf_ticks_get(&time);
}

// The frame that is ready to draw: its drawing in FRT counts, and the hash of the right room in the buffer it was drawn
// on, before the change. With a count in late, the torch goes to its most that many counts into the drawing.
static uint32_t
_frame_hash(uint16_t *drawn, uint16_t late)
{
	const uint16_t start = cpu_frt_count_get();

	vdp1_sync_render();
	if (late > 0) {
		while ((uint16_t)(cpu_frt_count_get() - start) < late) {
		}
		lamp_group_set(TORCH, TORCH_TABLES, _vram_of(1), LAMP_LEVEL_MAX);
	}
	while (!DRAW_ENDED()) {
	}
	*drawn = (uint16_t)(cpu_frt_count_get() - start);

	uint32_t hash = FNV_OFFSET;
	for (uint32_t y = ROOM_FIRST_LINE; y < LAMPS_SCREEN_HEIGHT; y++) {
		const volatile uint16_t * const line = &((const volatile uint16_t *)VDP1_FB(0))[y * FB_LINE_WORDS];

		for (uint32_t x = LAMPS_SCREEN_WIDTH / 2; x < LAMPS_SCREEN_WIDTH; x++) {
			hash = (hash ^ line[x]) * FNV_PRIME;
		}
	}

	vdp1_sync();
	vdp1_sync_wait();

	return hash;
}

static volatile uint32_t *
_tables_record(volatile uint32_t *to, const lamp_table_t *tables, uint32_t count)
{
	for (uint32_t t = 0; t < count; t++) {
		*to++ = ((uint32_t)tables[t].vram_index << 16) | tables[t].light.raw;
	}
	*to++ = 0;
	return to;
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
	dbgio_printf("\x1b[2J\x1b[1;1H" LAMPS_TITLE);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	camera_type_set(CAMERA_TYPE_ORTHOGRAPHIC);
	render_orthographic_set(FIX16((float)(LAMPS_SCREEN_WIDTH * LAMPS_SCREEN_WIDTH) / LAMPS_SCREEN_HEIGHT));
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	cpu_perf_init();

	_words_copy(VDP1_VRAM(LAMPS_VRAM_GOURAUDS), lamps_room_gourauds, sizeof(lamps_room_gourauds));
	gst_set(VDP1_VRAM(LAMPS_VRAM_GOURAUDS));
	for (uint32_t room = 0; room < LAMPS_ROOMS; room++) {
		_room_place(room);
	}

	const uint32_t cold_ticks = _level_set(lamps_room_lamps_cold, LAMPS_ROOM_LAMPS_COLD_TABLES, LAMPS_LEVEL_COLD);

	uint32_t torch_ticks = 0;
	uint32_t wrong = 0;
	uint32_t hashes[2] = { 0, 0 };
	uint16_t drawn = 0;

	// After vdp1_sync_wait(), and before the next vdp1_sync_render(): lamp_group_set's time (mic3d.h)
	for (uint32_t i = 0; i < LAMPS_SWITCHES; i++) {
		const uint32_t off = i & 1;
		const uint32_t ticks = _level_set(TORCH, TORCH_TABLES, (off == 0) ? LAMP_LEVEL_MAX : LAMPS_LEVEL_TORCH);

		torch_ticks = max(torch_ticks, ticks);
		_rooms_draw();

		const uint32_t hash = _frame_hash(&drawn, 0);

		if (i < 2) {
			hashes[off] = hash;
		} else if (hash != hashes[off]) {
			wrong++;
		}
	}

	// And in the middle of the drawing, which is what the time is for: a room of both
	(void)_level_set(TORCH, TORCH_TABLES, LAMPS_LEVEL_TORCH);
	_rooms_draw();
	const uint32_t late_hash = _frame_hash(&drawn, drawn * 3 / 4);

	(void)_level_set(TORCH, TORCH_TABLES, LAMPS_LEVEL_TORCH);

	RECORD[1] = LAMPS_ROOM_LAMPS_TORCH_WORDS;
	RECORD[2] = LAMPS_ROOM_LAMPS_COLD_WORDS;
	RECORD[3] = torch_ticks;
	RECORD[4] = cold_ticks;
	RECORD[5] = wrong;
	RECORD[6] = hashes[0];
	RECORD[7] = hashes[1];
	RECORD[8] = late_hash;
	(void)_tables_record(
	    _tables_record(&RECORD[LAMPS_RECORD_WORDS], lamps_room_lamps_torch, LAMPS_ROOM_LAMPS_TORCH_TABLES),
	    lamps_room_lamps_cold, LAMPS_ROOM_LAMPS_COLD_TABLES);

	dbgio_printf("\x1b[2;1Hbaked, and torch %u cold %u of %u\n torch %3u words %4lu ticks\n cold  %3u words %4lu ticks\n"
	    " %lu of %u frames mixed; drawn late, %s", LAMPS_LEVEL_TORCH, LAMPS_LEVEL_COLD, LAMP_LEVEL_MAX,
	    LAMPS_ROOM_LAMPS_TORCH_WORDS, (unsigned long)torch_ticks, LAMPS_ROOM_LAMPS_COLD_WORDS, (unsigned long)cold_ticks,
	    (unsigned long)wrong, LAMPS_SWITCHES,
	    ((late_hash != hashes[0]) && (late_hash != hashes[1])) ? "mixed" : "whole");
	dbgio_flush();
	RECORD[0] = LAMPS_DONE;

	while (true) {
		_rooms_draw();
		vdp1_sync_render();
		vdp1_sync();
		vdp2_sync();
		vdp1_sync_wait();
		vdp2_sync_wait();
	}
}
