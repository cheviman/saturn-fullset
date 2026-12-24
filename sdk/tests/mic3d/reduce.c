/**
 *    Name:         reduce.c
 *    Description:  The test disc of the levels of detail satasset makes (#1015): a model that LEVEL_FACES reduced, at the
 *                  sizes where each level takes its place, the whole model above and what render_levels_xform draws
 *                  below. The two rows must look nearly the same, the lower one in fewer faces. reduce.py checks them.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "reduce_cask.h"
#include "reduce.h"

#ifdef MIC3D_REDUCE_CONTROL
#define REDUCE_TITLE "mic3d_reduce 0.1.0 (#1015) CONTROL"
#else
#define REDUCE_TITLE "mic3d_reduce 0.1.0 (#1015)"
#endif

static_assert(REDUCE_CASK_LEVELS == REDUCE_LEVELS);

// The back screen's colour word, the last word of bank B1 (main.c's BACK_VRAM).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + REDUCE_RECORD_OFFSET))
#define SPRITE_PRIORITY 6
#define SORT_LISTS 512
#define NO_CHARACTER 0xFFFF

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

// The model's matrix, half_dots halves of a dot across, at a place of the page.
static void
_place(fix16_mat43_t *world, uint32_t half_dots, int32_t x, int32_t y)
{
	// A sphere of radius r at scale s is 2 r s dots across
	const fix16_t scale = (fix16_t)(((uint64_t)half_dots << 30) / (uint32_t)reduce_cask.bound.radius);
	fix16_mat33_t turned;

	fix16_mat43_identity(world);
	fix16_mat33_x_rotate(&world->rotation, DEG2ANGLE((float)REDUCE_TURN_X), &turned);
	fix16_mat33_y_rotate(&turned, DEG2ANGLE((float)REDUCE_TURN_Y), &world->rotation);
	for (uint32_t r = 0; r < 3; r++) {
		fix16_vec3_t * const row = &world->rotation.row[r];

		row->x = fix16_mul(row->x, scale);
		row->y = fix16_mul(row->y, scale);
		row->z = fix16_mul(row->z, scale);
	}
	world->translation.x = fix16_int32_from(x);
	// The world's y goes up and the screen's down
	world->translation.y = fix16_int32_from(-y);
	// Within the far distance of level 0, the view distance, 160
	world->translation.z = fix16_int32_from(-100);
}

static void
_level_xform(const fix16_mat43_t *world)
{
#ifdef MIC3D_REDUCE_CONTROL
	// The last level at every size: too far off the model at the first ones
	render_mesh_xform(reduce_cask_levels.levels[REDUCE_LEVELS - 1].mesh, world);
#else
	render_levels_xform(&reduce_cask_levels, world, NULL);
#endif
}

static uint32_t
_level_of(const mesh_t *mesh)
{
	uint32_t level = 0;

	while ((level < REDUCE_LEVELS) && (reduce_cask_levels.levels[level].mesh != mesh)) {
		level++;
	}

	return level;
}

static void
_page_draw(void)
{
	fix16_mat43_t world;

	for (uint32_t l = 1; l < REDUCE_LEVELS; l++) {
		const uint32_t half_dots = (reduce_cask_levels.levels[l - 1].dots * 2) - 1;
		const int32_t x = REDUCE_FIRST_X + ((int32_t)(l - 1) * REDUCE_STRIDE_X);

		_place(&world, half_dots, x, REDUCE_FIRST_Y);
		render_mesh_xform(&reduce_cask, &world);
		_place(&world, half_dots, x, REDUCE_FIRST_Y + REDUCE_STRIDE_Y);
		_level_xform(&world);
	}
	render_end();
}

void
main(void)
{
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H" REDUCE_TITLE);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	camera_type_set(CAMERA_TYPE_ORTHOGRAPHIC);
	render_orthographic_set(FIX16((float)(REDUCE_SCREEN_WIDTH * REDUCE_SCREEN_WIDTH) / REDUCE_SCREEN_HEIGHT));
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	cpu_perf_init();

	// One place for the characters and the tables of every level
	_words_copy(VDP1_VRAM(REDUCE_VRAM_CHARACTERS), reduce_cask_characters, REDUCE_CASK_CHARACTERS_SIZE);
	_words_copy(VDP1_VRAM(REDUCE_VRAM_GOURAUDS), reduce_cask_gourauds, sizeof(reduce_cask_gourauds));
	for (uint32_t t = 0; t < REDUCE_CASK_TEXTURES; t++) {
		reduce_cask_textures[t].vram_index += TEXTURE_VRAM_INDEX(VDP1_VRAM(REDUCE_VRAM_CHARACTERS));
	}
	tlist_set(reduce_cask_textures, REDUCE_CASK_TEXTURES);
	gst_set(VDP1_VRAM(REDUCE_VRAM_GOURAUDS));

	volatile uint32_t *to = &RECORD[REDUCE_RECORD_WORDS];

	for (uint32_t l = 0; l < REDUCE_LEVELS; l++) {
		const mesh_level_t * const level = &reduce_cask_levels.levels[l];
		fix16_mat43_t world;
		cpu_perf_t time;

		*to++ = level->dots;
		*to++ = level->mesh->polygons_count;
		*to++ = level->mesh->points_count;
		for (int32_t half = 1; half >= -1; half -= 2) {
			uint32_t taken = REDUCE_LEVELS;

			if (l > 0) {
				_place(&world, (uint32_t)((int32_t)(reduce_cask_levels.levels[l - 1].dots * 2) + half), 0, 0);
				taken = _level_of(render_levels_pick(&reduce_cask_levels, &world, NULL));
			}
			*to++ = taken;
		}

		_place(&world, REDUCE_BOX * 2, 0, 0);
		cpu_perf_clear(&time);
		cpu_perf_start(&time);
		render_mesh_xform(level->mesh, &world);
		render_end();
		cpu_perf_stop(&time);
		*to++ = render_cmdt_count_get();
		*to++ = cpu_perf_ticks_get(&time);
		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();

		dbgio_printf("\x1b[%lu;1H%lu: %3lu faces %3lu points %4lu ticks", (unsigned long)(2 + l), (unsigned long)l,
		    (unsigned long)level->mesh->polygons_count, (unsigned long)level->mesh->points_count,
		    (unsigned long)cpu_perf_ticks_get(&time));
		if (l > 0) {
			dbgio_printf(" <%u", reduce_cask_levels.levels[l - 1].dots);
		}
	}
	for (uint32_t f = 0; f < REDUCE_CASK_LEVELS_POLYGONS; f++) {
		const attribute_t * const attribute = &reduce_cask_attributes[f];
		const bool textured = reduce_cask_polygons[f].flags.use_texture;

		*to++ = ((uint32_t)attribute->control.raw << 16) | attribute->draw_mode.raw;
		*to++ = ((uint32_t)attribute->palette_data.raw << 16) |
		    (textured ? reduce_cask_textures[attribute->texture_slot].vram_index : NO_CHARACTER);
	}
	RECORD[1] = (uint32_t)reduce_cask.bound.radius;
	dbgio_flush();
	RECORD[0] = REDUCE_DONE;

	while (true) {
		_page_draw();
		vdp1_sync_render();
		vdp1_sync();
		vdp2_sync();
		vdp1_sync_wait();
		vdp2_sync_wait();
	}
}
