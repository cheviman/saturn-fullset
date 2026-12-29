/**
 *    Name:         main.c
 *    Description:  render_clear_end_set's test program (#1177): a floor over the screen's rows from FLOOR_TOP down and
 *                  a box that goes across the rows the V blank's erase reaches, a place a frame, for FRAMES_COUNT
 *                  frames, and the last one held. CLEAR_END is the row given to render_clear_end_set(), with no call
 *                  where it isn't defined, and CLEAR_LISTS how many lists there are. mic3d_clear.py reads the clear
 *                  polygon in the VDP1's memory and the picture.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>

#ifndef CLEAR_LISTS
#error "CLEAR_LISTS: 1 or 2"
#endif

#define FRAMES_COUNT 30

#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)
#define SPRITE_PRIORITY 6

// CMDPMOD with ECD and SPD on, as a part with no character needs (VDP1 User's Manual ST-013-R3, chapter 9, page 156).
#define POLYGON_PMOD 0x00C0

#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 224

// mic3d_clear.py has these.
#define FLOOR_TOP 190
#define FLOOR_COLOR RGB1555(1, 0, 24, 0)
#define BOX_TOP 40
#define BOX_SIDE 16
#define BOX_STEP 8
#define BOX_COLOR RGB1555(1, 31, 0, 0)

#define FLOOR_DEPTH 40
#define BOX_DEPTH 30
#define SORT_LIST_COUNT 256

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

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

// A rectangle from (x, y) in the screen's dots, from its top left corner.
static void
_box_insert(int16_t x, int16_t y, int16_t width, int16_t height, rgb1555_t color, int32_t depth)
{
	vdp1_cmdt_t cmdt = { 0 };

	const int16_t left = x - (SCREEN_WIDTH / 2);
	const int16_t top = y - (SCREEN_HEIGHT / 2);

	cmdt.cmd_ctrl = VDP1_CMDT_POLYGON;
	cmdt.cmd_pmod = POLYGON_PMOD;
	cmdt.cmd_colr = color.raw;
	cmdt.cmd_vertices[0].x = left;
	cmdt.cmd_vertices[0].y = top;
	cmdt.cmd_vertices[1].x = left + width - 1;
	cmdt.cmd_vertices[1].y = top;
	cmdt.cmd_vertices[2].x = left + width - 1;
	cmdt.cmd_vertices[2].y = top + height - 1;
	cmdt.cmd_vertices[3].x = left;
	cmdt.cmd_vertices[3].y = top + height - 1;

	render_cmdt_nocheck_insert(&cmdt, fix16_int32_from(-depth));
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
	vdp1_sync_interval_set(-1);
	render_sort_depth_set(_sort_lists, SORT_LIST_COUNT);

	if (CLEAR_LISTS == 2) {
		render_two_lists_set(true);
	}

	for (uint32_t frame = 0; frame < FRAMES_COUNT; frame++) {
		_box_insert(0, FLOOR_TOP, SCREEN_WIDTH, SCREEN_HEIGHT - FLOOR_TOP, FLOOR_COLOR, FLOOR_DEPTH);
		_box_insert(frame * BOX_STEP, BOX_TOP, BOX_SIDE, BOX_SIDE, BOX_COLOR, BOX_DEPTH);

		if (CLEAR_LISTS != 2) {
			vdp1_sync_wait();
		}

#ifdef CLEAR_END
		render_clear_end_set(CLEAR_END);
#endif

		render_end();
		vdp1_sync_render();
		vdp1_sync();
	}

	vdp1_sync_wait();

	while (true) {
	}
}
