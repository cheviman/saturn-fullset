/**
 *    Name:         fixed.c
 *    Description:  The test disc of a model drawn from its lists (#1048): asks mesh_fixed_camera_test about cameras all round
 *                  the walker, near and far, high and low, with the model turned and moved in the world too, and draws the
 *                  list wherever it says yes. fixed.py works out the answers again in floating point. MIC3D_FIXED_REFUSED
 *                  draws it from the first place out of the range, where the call must stop on its assert.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "walk.h"
#include "fixed.h"

#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define RECORD_WORDS ((volatile uint32_t *)VDP2_VRAM_ADDR(0, FIXED_RECORD_OFFSET))
#define SPRITE_PRIORITY 6
#define SORT_LISTS 256
#define TEXTURE_VRAM 0x20000
#define GST_VRAM 0x40000
#define TARGET_HEIGHT 30
#define PLACES (FIXED_RANGES * FIXED_WORLDS * FIXED_DISTANCES * FIXED_HEIGHTS * FIXED_TURNS)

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
static fix16_vec3_t _vectors[WALK_VECTORS];
static uint8_t _answers[PLACES] __aligned(4);

static angle_t
_angle(int32_t degrees)
{
	return (angle_t)(((degrees % 360) * 65536) / 360);
}

// A point of the model's axes in the world's.
static fix16_vec3_t
_placed(const fix16_mat43_t *world, int32_t x, int32_t y, int32_t z, angle_t turn, int32_t distance)
{
	const fix16_vec3_t p = {
		.x = (fix16_sin(turn) * distance) + fix16_int32_from(x),
		.y = fix16_int32_from(y),
		.z = (fix16_cos(turn) * distance) + fix16_int32_from(z)
	};
	fix16_vec3_t out;

	fix16_mat43_pos3_mul(world, &p, &out);

	return out;
}

static void
_camera_place(const fix16_mat43_t *world, int32_t distance, int32_t height, int32_t turn)
{
	const camera_t camera = {
		.position = _placed(world, 0, height, 0, _angle(turn), distance),
		.target = _placed(world, 0, TARGET_HEIGHT, 0, 0, 0),
		.up = { .x = FIX16(0), .y = FIX16(-1), .z = FIX16(0) }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);
}

static void
_world_make(uint32_t world, fix16_mat43_t *matrix)
{
	static const int32_t turns[FIXED_WORLDS] = { 0, 90, 205 };
	static const fix16_vec3_t places[FIXED_WORLDS] = {
		{ FIX16(0), FIX16(0), FIX16(0) }, { FIX16(30), FIX16(12), FIX16(-20) }, { FIX16(-65), FIX16(-7), FIX16(44) }
	};

	fix16_mat43_identity(matrix);
	fix16_mat33_y_rotate(&matrix->rotation, _angle(turns[world]), &matrix->rotation);
	matrix->translation = places[world];
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 4, 6, 10));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	static const int32_t distances[FIXED_DISTANCES] = FIXED_DISTANCE_LIST;
	static const int32_t heights[FIXED_HEIGHTS] = FIXED_HEIGHT_LIST;
	static fix16_mat43_t world;

	RECORD_WORDS[0] = 0;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	vdp1_sync_interval_set(-1);

	const vdp1_vram_t characters = VDP1_VRAM(TEXTURE_VRAM);

	for (uint32_t w = 0; w < (WALK_CHARACTERS_SIZE / sizeof(uint16_t)); w++) {
		((volatile uint16_t *)characters)[w] = walk_characters[w];
	}
	tlist_mesh_place(walk_textures, WALK_TEXTURES, NULL, 0, characters, 0);
	tlist_set(walk_textures, WALK_TEXTURES);
	gst_set(VDP1_VRAM(GST_VRAM));
	render_perspective_set(DEG2ANGLE(90.0));
	render_sort_depth_set(_sort_lists, SORT_LISTS);

#ifdef MIC3D_FIXED_REFUSED
	_world_make(0, &world);
	_camera_place(&world, 120, 56, 64);
	render_frame_fixed_xform(&walk, &walk_fixed, 0, _vectors, &world);
	dbgio_printf("mic3d_fixed: a camera out of the range was taken\n");
	dbgio_flush();
	vdp2_sync();
#else
	// The same lists for a range of more than half a turn
	mesh_fixed_t ranges[FIXED_RANGES] = { walk_fixed, walk_fixed };

	ranges[1].turn[0][0] = fix16_sin(_angle(FIXED_WIDE_FIRST));
	ranges[1].turn[0][1] = fix16_cos(_angle(FIXED_WIDE_FIRST));
	ranges[1].turn[1][0] = fix16_sin(_angle(FIXED_WIDE_LAST));
	ranges[1].turn[1][1] = fix16_cos(_angle(FIXED_WIDE_LAST));
	ranges[1].wide = true;

	uint32_t place = 0;
	uint32_t drawn = 0;
	uint32_t other = 0;

	// A list with no model in it: libjanus's own commands
	render_end();

	const uint32_t empty = render_cmdt_count_get();

	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();

	for (uint32_t r = 0; r < FIXED_RANGES; r++) {
		for (uint32_t w = 0; w < FIXED_WORLDS; w++) {
			_world_make(w, &world);

			for (uint32_t d = 0; d < FIXED_DISTANCES; d++) {
				for (uint32_t h = 0; h < FIXED_HEIGHTS; h++) {
					for (uint32_t t = 0; t < FIXED_TURNS; t++) {
						const uint32_t frame = place % WALK_FRAMES;

						_camera_place(&world, distances[d], heights[h], FIXED_TURN_FIRST + (int32_t)(t * FIXED_TURN_STEP));
						_answers[place] = mesh_fixed_camera_test(&ranges[r], &world) ? 1 : 0;

						if ((r == 0) && (_answers[place] != 0)) {
							render_frame_fixed_xform(&walk, &walk_fixed, frame, _vectors, &world);
							render_end();
							drawn++;
							other += ((render_cmdt_count_get() - empty) != walk_fixed.lists[frame].count) ? 1 : 0;
							vdp1_sync_render();
							vdp1_sync();
							vdp1_sync_wait();
						}
						place++;
					}
				}
			}
		}
	}

	for (uint32_t w = 0; w < (PLACES / sizeof(uint32_t)); w++) {
		RECORD_WORDS[FIXED_WORDS + w] = ((const uint32_t *)_answers)[w];
	}
	RECORD_WORDS[1] = drawn;
	RECORD_WORDS[2] = other;
	RECORD_WORDS[0] = FIXED_DONE;
	dbgio_printf("mic3d_fixed 0.1.0 (#1048): %lu places, %lu drawn\n", (unsigned long)PLACES, (unsigned long)drawn);
	dbgio_flush();
	vdp2_sync();
#endif

	while (true) {
	}
}
