/**
 *    Name:         texture_colors.c
 *    Description:  The test disc of satasset's 3D textures in 16 and 256 colours (#704): texture_colors.obj converted in
 *                  RGB, in 16 colours, in 256 and mixed, the four beside each other, so on a console they must look the
 *                  same. First each is drawn alone and the VDP1 timed. texture_colors.py checks the command list, the
 *                  characters and the frame.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "texture_rgb.h"
#include "texture_lookup.h"
#include "texture_bank.h"
#include "texture_mixed.h"
#include "texture_colors.h"

#ifdef MIC3D_TEXTURE_COLORS_CONTROL
#define COLORS_TITLE "mic3d_texture_colors 0.1.0 (#704) CONTROL"
#else
#define COLORS_TITLE "mic3d_texture_colors 0.1.0 (#704)"
#endif

// The back screen's colour word, the last word of bank B1 (main.c's BACK_VRAM).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + COLORS_RECORD_OFFSET))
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
static fix16_mat43_t _worlds[COLORS_MODELS];

// One of the four, as satasset's headers give it; attributes NULL for the RGB one, whose are const.
typedef struct {
	const char *name;
	const mesh_t *mesh;
	const uint16_t *characters;
	uint32_t characters_size;
	texture_t *textures;
	uint32_t textures_count;
	attribute_t *attributes;
	const uint16_t *palette;
	uint32_t palette_count;
} colors_model_t;

static const colors_model_t _models[COLORS_MODELS] = {
	{ "rgb", &texture_rgb, texture_rgb_characters, TEXTURE_RGB_CHARACTERS_SIZE, texture_rgb_textures,
	    TEXTURE_RGB_TEXTURES, NULL, NULL, 0 },
	{ "16", &texture_lookup, texture_lookup_characters, TEXTURE_LOOKUP_CHARACTERS_SIZE, texture_lookup_textures,
	    TEXTURE_LOOKUP_TEXTURES, texture_lookup_attributes, NULL, 0 },
	{ "256", &texture_bank, texture_bank_characters, TEXTURE_BANK_CHARACTERS_SIZE, texture_bank_textures,
	    TEXTURE_BANK_TEXTURES, texture_bank_attributes, texture_bank_palette, TEXTURE_BANK_PALETTE_COLORS },
	{ "mixed", &texture_mixed, texture_mixed_characters, TEXTURE_MIXED_CHARACTERS_SIZE, texture_mixed_textures,
	    TEXTURE_MIXED_TEXTURES, texture_mixed_attributes, texture_mixed_palette, TEXTURE_MIXED_PALETTE_COLORS }
};

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 4, 12));
	vdp2_cram_mode_set(VDP2_CRAM_MODE_1);
	vdp2_tvmd_display_set();
}

static void
_model_place(uint32_t m)
{
	const colors_model_t * const model = &_models[m];
	const vdp1_vram_t vram = VDP1_VRAM(COLORS_VRAM + (m * COLORS_VRAM_STRIDE));
	const uint16_t bank = m * COLORS_BANK_STRIDE;

	for (uint32_t w = 0; w < (model->characters_size / sizeof(uint16_t)); w++) {
		((volatile uint16_t *)vram)[w] = model->characters[w];
	}
	for (uint32_t c = 0; c < model->palette_count; c++) {
		((volatile uint16_t *)VDP2_CRAM(0))[bank + c] = model->palette[c];
	}

	uint32_t faces;
	faces = (model->attributes != NULL) ? model->mesh->polygons_count : 0;
#ifdef MIC3D_TEXTURE_COLORS_CONTROL
	// The faces' lookup tables and banks not given their places
	faces = 0;
#endif
	tlist_mesh_place(model->textures, model->textures_count, model->attributes, faces, vram, bank);

	fix16_mat33_t turned;

	fix16_mat43_identity(&_worlds[m]);
	fix16_mat33_x_rotate(&_worlds[m].rotation, DEG2ANGLE(24.0f), &turned);
	fix16_mat33_y_rotate(&turned, DEG2ANGLE(33.0f), &_worlds[m].rotation);
	_worlds[m].translation.x = fix16_int32_from(COLORS_FIRST_X + (int32_t)(m * COLORS_STRIDE_X));
	_worlds[m].translation.z = fix16_int32_from(-100);
}

static void
_model_draw(uint32_t m)
{
	tlist_set(_models[m].textures, _models[m].textures_count);
	render_mesh_xform(_models[m].mesh, &_worlds[m]);
}

static void
_frame_end(void)
{
	vdp1_sync();
	vdp1_sync_wait();
}

// The counts from the list's start to the draw end command.
static uint32_t
_draw_time(uint32_t m)
{
	_model_draw(m);
	render_end();
	vdp1_sync_render();

	const uint16_t start = cpu_frt_count_get();

	while (!DRAW_ENDED()) {
	}

	const uint16_t end = cpu_frt_count_get();

	_frame_end();

	return (uint16_t)(end - start);
}

void
main(void)
{
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	// The drawing starts when the list is there, so it is the list's time that is counted
	vdp1_sync_interval_set(-1);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H" COLORS_TITLE);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	camera_type_set(CAMERA_TYPE_ORTHOGRAPHIC);
	render_orthographic_set(FIX16((float)(COLORS_SCREEN_WIDTH * COLORS_SCREEN_WIDTH) / COLORS_SCREEN_HEIGHT));
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	gst_set(VDP1_VRAM(COLORS_VRAM - 0x8000));

	dbgio_printf("\x1b[3;1Hmode   bytes  VDP1: least  most");

	for (uint32_t m = 0; m < COLORS_MODELS; m++) {
		_model_place(m);

		uint32_t least;
		uint32_t most;
		least = UINT32_MAX;
		most = 0;

		for (uint32_t i = 0; i < COLORS_TIMES; i++) {
			const uint32_t time = _draw_time(m);

			least = min(least, time);
			most = max(most, time);
		}

		volatile uint32_t * const row = &RECORD[1 + (m * COLORS_ROW_WORDS)];

		row[0] = _models[m].characters_size;
		row[1] = least;
		row[2] = most;
		dbgio_printf("\x1b[%lu;1H%-6s %5lu        %5lu %5lu", (unsigned long)(4 + m), _models[m].name,
		    (unsigned long)row[0], (unsigned long)least, (unsigned long)most);
	}

	dbgio_printf("\x1b[26;1Hthe four must look the same");
	dbgio_flush();
	RECORD[0] = COLORS_DONE;

	while (true) {
		for (uint32_t m = 0; m < COLORS_MODELS; m++) {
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
