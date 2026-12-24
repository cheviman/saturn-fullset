/**
 *    Name:         baked.c
 *    Description:  The test disc of the light a model carries (#957): one room twice, side by side, its light in the
 *                  Gouraud tables satasset made from the glTF's vertex colours and from a list of lamps, so on a console
 *                  the two must look the same. First each is drawn alone with its light and without, the same faces from
 *                  the same place in memory, and the two CPUs and the VDP1 timed: the light costs the CPUs nothing.
 *                  baked.py checks the lists, the tables and the frame.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include <string.h>
#include "baked_vertex.h"
#include "baked_lamps.h"
#include "baked.h"

#ifdef MIC3D_BAKED_CONTROL
#define BAKED_TITLE "mic3d_baked 0.1.0 (#957) CONTROL"
// Bit 3 of each channel of every entry changed
#define BAKED_CHANGE 0x2108
#else
#define BAKED_TITLE "mic3d_baked 0.1.0 (#957)"
#define BAKED_CHANGE 0x0000
#endif

// The back screen's colour word, the last word of bank B1 (main.c's BACK_VRAM).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + BAKED_RECORD_OFFSET))
#define SPRITE_PRIORITY 6
#define SORT_LISTS 512
#define FACES_MAX 128

// CMDPMOD's Gouraud shading (ST-013-R3 p. 92).
#define PMOD_GOURAUD 0x0004
// EDSR's CEF: the draw end command was fetched since the last drawing began (ST-013-R3 4.6, p. 53).
#define EDSR_ADDRESS 0x25D00010
#define DRAW_ENDED() ((*(volatile uint16_t *)EDSR_ADDRESS & 0x0002) != 0)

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
static mesh_t _meshes[BAKED_MODELS];
static fix16_mat43_t _worlds[BAKED_MODELS];
// Each model's attributes, with the light or without: the same place for both, so the cache sees the same.
static attribute_t _attributes[BAKED_MODELS][FACES_MAX];

typedef struct {
	const char *name;
	const mesh_t *mesh;
	const uint16_t *characters;
	uint32_t characters_size;
	texture_t *textures;
	uint32_t textures_count;
	const vdp1_gouraud_table_t *gourauds;
	uint32_t gourauds_count;
} baked_model_t;

static const baked_model_t _models[BAKED_MODELS] = {
	{ "vertex", &baked_vertex, baked_vertex_characters, BAKED_VERTEX_CHARACTERS_SIZE, baked_vertex_textures,
	    BAKED_VERTEX_TEXTURES, baked_vertex_gourauds, BAKED_VERTEX_GOURAUDS },
	{ "lamps", &baked_lamps, baked_lamps_characters, BAKED_LAMPS_CHARACTERS_SIZE, baked_lamps_textures,
	    BAKED_LAMPS_TEXTURES, baked_lamps_gourauds, BAKED_LAMPS_GOURAUDS }
};

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

static vdp1_vram_t
_vram_of(uint32_t m)
{
	return VDP1_VRAM(BAKED_VRAM + (m * BAKED_VRAM_STRIDE));
}

static void
_words_copy(vdp1_vram_t to, const void *from, uint32_t size, uint16_t change)
{
	for (uint32_t w = 0; w < (size / sizeof(uint16_t)); w++) {
		((volatile uint16_t *)to)[w] = ((const uint16_t *)from)[w] ^ change;
	}
}

static void
_model_place(uint32_t m)
{
	const baked_model_t * const model = &_models[m];
	fix16_mat43_t * const world = &_worlds[m];
	fix16_mat33_t turned;

	_words_copy(_vram_of(m), model->characters, model->characters_size, 0x0000);
	_words_copy(_vram_of(m) + BAKED_VRAM_GOURAUDS, model->gourauds,
	    model->gourauds_count * sizeof(vdp1_gouraud_table_t), BAKED_CHANGE);
	tlist_mesh_place(model->textures, model->textures_count, NULL, 0, _vram_of(m), 0);

	assert(model->mesh->polygons_count <= FACES_MAX);
	_meshes[m] = *model->mesh;
	_meshes[m].attributes = _attributes[m];

	fix16_mat43_identity(world);
	fix16_mat33_x_rotate(&world->rotation, DEG2ANGLE((float)BAKED_TURN_X), &turned);
	fix16_mat33_y_rotate(&turned, DEG2ANGLE((float)BAKED_TURN_Y), &world->rotation);
	world->translation.x = fix16_int32_from((m == 0) ? -BAKED_X : BAKED_X);
	// The world's y goes up and the screen's down
	world->translation.y = fix16_int32_from(-BAKED_Y);
	world->translation.z = fix16_int32_from(-100);
}

static void
_model_light(uint32_t m, bool light)
{
	(void)memcpy(_attributes[m], _models[m].mesh->attributes, _meshes[m].polygons_count * sizeof(attribute_t));
	for (uint32_t f = 0; !light && (f < _meshes[m].polygons_count); f++) {
		_attributes[m][f].draw_mode.raw &= (uint16_t)~PMOD_GOURAUD;
		_attributes[m][f].shading_slot = 0;
	}
}

static void
_model_draw(uint32_t m)
{
	tlist_set(_models[m].textures, _models[m].textures_count);
	gst_set(_vram_of(m) + BAKED_VRAM_GOURAUDS);
	render_mesh_xform(&_meshes[m], &_worlds[m]);
}

// One frame of model m alone: the master's ticks, the slave's and the VDP1's counts, each the least so far.
static void
_model_time(uint32_t m, uint32_t *least)
{
	cpu_perf_t master;

	cpu_cache_purge();
	cpu_perf_clear(&master);
	cpu_perf_start(&master);
	_model_draw(m);
	render_end();
	cpu_perf_stop(&master);

	const uint16_t made = cpu_frt_count_get();

	vdp1_sync_render();
	while (!DRAW_ENDED()) {
	}

	const uint16_t drawn = cpu_frt_count_get();

	vdp1_sync();
	vdp1_sync_wait();

	least[0] = min(least[0], cpu_perf_ticks_get(&master));
	least[2] = min(least[2], cpu_perf_ticks_get(render_slave_perf_get()));
	least[4] = min(least[4], (uint32_t)(uint16_t)(drawn - made));
}

void
main(void)
{
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	vdp1_env_set(&env);
	// The drawing starts when the list is there, so it is the list's time that is counted
	vdp1_sync_interval_set(-1);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H" BAKED_TITLE);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	camera_type_set(CAMERA_TYPE_ORTHOGRAPHIC);
	render_orthographic_set(FIX16((float)(BAKED_SCREEN_WIDTH * BAKED_SCREEN_WIDTH) / BAKED_SCREEN_HEIGHT));
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	cpu_perf_init();
	render_cpus_set(RENDER_CPUS_SPLIT);

	for (uint32_t m = 0; m < BAKED_MODELS; m++) {
		uint32_t least[6] = { UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX };

		_model_place(m);
		// With the light and without, by turns, each first as often as the other
		for (uint32_t i = 0; i < (2 * BAKED_TIMES); i++) {
			const uint32_t plain = ((i & 1) ^ ((i >> 1) & 1));

			_model_light(m, plain == 0);
			_model_time(m, &least[plain]);
		}
		_model_light(m, true);

		volatile uint32_t * const row = &RECORD[1 + (m * BAKED_ROW_WORDS)];

		row[0] = render_cmdt_count_get();
		row[1] = _models[m].gourauds_count;
		for (uint32_t i = 0; i < 6; i++) {
			row[2 + i] = least[i];
		}
		dbgio_printf("\x1b[%lu;1H%s\n M%5lu %5lu S%5lu %5lu\n V%5lu %5lu", (unsigned long)(3 + (3 * m)), _models[m].name,
		    (unsigned long)least[0], (unsigned long)least[1], (unsigned long)least[2], (unsigned long)least[3],
		    (unsigned long)least[4], (unsigned long)least[5]);
	}
	dbgio_printf("\x1b[2;1Hticks: lit, plain");

	dbgio_flush();
	RECORD[0] = BAKED_DONE;

	while (true) {
		for (uint32_t m = 0; m < BAKED_MODELS; m++) {
			_model_draw(m);
		}
		render_end();
		vdp1_sync_render();
		vdp1_sync();
		vdp2_sync();
		vdp1_sync_wait();
		vdp2_sync_wait();
	}
}
