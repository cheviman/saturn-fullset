/**
 *    Name:         optimize.c
 *    Description:  The test disc of satasset's --optimize (#699): one model from its quads, a command each, and from its
 *                  triangles in a textured glTF, paired and merged, the first above the second in four poses, so on a
 *                  console the two rows must look the same. First each row is drawn alone, its commands counted, and the
 *                  master and the VDP1 timed. optimize.py checks the two pictures and the commands.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "optimize_quads.h"
#include "optimize_triangles.h"
#include "optimize.h"

#ifdef MIC3D_OPTIMIZE_CONTROL
#define OPTIMIZE_TITLE "mic3d_optimize 0.1.0 (#699) CONTROL"
#else
#define OPTIMIZE_TITLE "mic3d_optimize 0.1.0 (#699)"
#endif

// The back screen's colour word, the last word of bank B1 (main.c's BACK_VRAM).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + OPTIMIZE_RECORD_OFFSET))
#define SPRITE_PRIORITY 6
#define SORT_LISTS 512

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
static mesh_t _meshes[OPTIMIZE_MODELS];
static fix16_mat43_t _worlds[OPTIMIZE_MODELS][OPTIMIZE_POSES];

static const int16_t _turns[OPTIMIZE_POSES][2] = OPTIMIZE_TURNS;

typedef struct {
	const char *name;
	const mesh_t *mesh;
	const uint16_t *characters;
	uint32_t characters_size;
	texture_t *textures;
	uint32_t textures_count;
} optimize_model_t;

static const optimize_model_t _models[OPTIMIZE_MODELS] = {
	{ "quads", &optimize_quads, optimize_quads_characters, OPTIMIZE_QUADS_CHARACTERS_SIZE, optimize_quads_textures,
	    OPTIMIZE_QUADS_TEXTURES },
	{ "optimized", &optimize_triangles, optimize_triangles_characters, OPTIMIZE_TRIANGLES_CHARACTERS_SIZE,
	    optimize_triangles_textures, OPTIMIZE_TRIANGLES_TEXTURES }
};

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 4, 12));
	vdp2_tvmd_display_set();
}

static void
_model_place(uint32_t m)
{
	const optimize_model_t * const model = &_models[m];
	const vdp1_vram_t vram = VDP1_VRAM(OPTIMIZE_VRAM + (m * OPTIMIZE_VRAM_STRIDE));

	for (uint32_t w = 0; w < (model->characters_size / sizeof(uint16_t)); w++) {
		((volatile uint16_t *)vram)[w] = model->characters[w];
	}
	tlist_mesh_place(model->textures, model->textures_count, NULL, 0, vram, 0);

	_meshes[m] = *model->mesh;
#ifdef MIC3D_OPTIMIZE_CONTROL
	// The optimized model without its last face
	_meshes[m].polygons_count -= m;
#endif

	for (uint32_t p = 0; p < OPTIMIZE_POSES; p++) {
		fix16_mat43_t * const world = &_worlds[m][p];
		fix16_mat33_t turned;

		fix16_mat43_identity(world);
		fix16_mat33_x_rotate(&world->rotation, DEG2ANGLE((float)_turns[p][0]), &turned);
		fix16_mat33_y_rotate(&turned, DEG2ANGLE((float)_turns[p][1]), &world->rotation);
		world->translation.x = fix16_int32_from(OPTIMIZE_FIRST_X + (int32_t)(p * OPTIMIZE_STRIDE_X));
		// The world's y goes up and the screen's down
		world->translation.y = fix16_int32_from(-(OPTIMIZE_FIRST_Y + (int32_t)(m * OPTIMIZE_STRIDE_Y)));
		world->translation.z = fix16_int32_from(-100);
	}
}

static void
_model_draw(uint32_t m)
{
	tlist_set(_models[m].textures, _models[m].textures_count);
	for (uint32_t p = 0; p < OPTIMIZE_POSES; p++) {
		render_mesh_xform(&_meshes[m], &_worlds[m][p]);
	}
}

// One frame of model m alone: the counts of the master's work and of the VDP1's.
static void
_model_time(uint32_t m, uint32_t *work, uint32_t *draw)
{
	const uint16_t start = cpu_frt_count_get();

	_model_draw(m);
	render_end();

	const uint16_t made = cpu_frt_count_get();

	vdp1_sync_render();
	while (!DRAW_ENDED()) {
	}

	const uint16_t drawn = cpu_frt_count_get();

	vdp1_sync();
	vdp1_sync_wait();

	*work = min(*work, (uint32_t)(uint16_t)(made - start));
	*draw = min(*draw, (uint32_t)(uint16_t)(drawn - made));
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
	dbgio_printf("\x1b[2J\x1b[1;1H" OPTIMIZE_TITLE);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	camera_type_set(CAMERA_TYPE_ORTHOGRAPHIC);
	render_orthographic_set(FIX16((float)(OPTIMIZE_SCREEN_WIDTH * OPTIMIZE_SCREEN_WIDTH) / OPTIMIZE_SCREEN_HEIGHT));
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	gst_set(VDP1_VRAM(OPTIMIZE_VRAM - 0x8000));

	for (uint32_t m = 0; m < OPTIMIZE_MODELS; m++) {
		uint32_t work;
		uint32_t draw;
		work = UINT32_MAX;
		draw = UINT32_MAX;

		_model_place(m);
		for (uint32_t i = 0; i < OPTIMIZE_TIMES; i++) {
			_model_time(m, &work, &draw);
		}

		volatile uint32_t * const row = &RECORD[1 + (m * OPTIMIZE_ROW_WORDS)];

		row[0] = render_cmdt_count_get();
		row[1] = work;
		row[2] = draw;
		dbgio_printf("\x1b[%lu;1H%-9s %3lu cmds SH2 %5lu VDP1 %5lu", (unsigned long)(2 + m), _models[m].name,
		    (unsigned long)row[0], (unsigned long)work, (unsigned long)draw);
	}

	dbgio_flush();
	RECORD[0] = OPTIMIZE_DONE;

	while (true) {
		for (uint32_t m = 0; m < OPTIMIZE_MODELS; m++) {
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
