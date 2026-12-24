/**
 *    Name:         table_limit.c
 *    Description:  The command table limit's test program (#372): puts a texture at the start of the texture region,
 *                  right after the command tables, and inserts as many commands a frame as its row of table_limit.h
 *                  says, the most that fit or one more. table_limit.py checks the texture, the list and the frame,
 *                  or the assert libmic3d must stop on.
 *    Version:      0.1.2
 *    Created:      30-11-2026
 *    Modified:     24-12-2026 (0.1.2: one drawing a list, vdp1_sync_interval_set(-1), #890);
 *                  22-12-2026 (0.1.1: the workarea has no z_values, #955);
 *                  30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "table_limit.h"

#ifndef TABLE_LIMIT_CASE
#error "TABLE_LIMIT_CASE: the row of table_limit.h's scene_limit_cases this disc draws"
#endif

#define LIMIT_CASE(column) scene_limit_cases[(TABLE_LIMIT_CASE * SCENE_LIMIT_CASE_FIELDS) + (column)]
#define CASE_TABLES 0
#define CASE_AFTER_INIT 1
#define CASE_COMMANDS 2

// The back screen's colour word, the last word of bank B1, as main.c's.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

// As main.c's: libmic3d's polygons are RGB pixels, whose priority is sprite register 0's.
#define SPRITE_PRIORITY 6

// CMDPMOD with ECD and SPD on, as a part with no character needs (VDP1 User's Manual ST-013-R3, chapter 9, page
// 156), and the RGB colour mode (§6.3, page 89, mode 5) with SPD on for the texture, whose words are never 0.
#define POLYGON_PMOD 0x00C0
#define TEXTURE_PMOD 0x00E8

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

static sort_list_t _sort_lists[SCENE_SORT_LIST_COUNT];

static void _partitions_set(void);

void
user_init(void)
{
	// libmic3d's 352x224, the VDP2's normal B horizontal mode, as main.c.
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B,
	    VDP2_TVMD_VERT_224);
	const rgb1555_t back_color = { .raw = SCENE_BACK_COLOR };
	vdp2_scrn_back_color_set(BACK_VRAM, back_color);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);

	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	if (LIMIT_CASE(CASE_AFTER_INIT) == 0) {
		_partitions_set();
	}
	mic3d_init(&_workarea);

	// One drawing a list: Janus's automatic interval draws it again every field, and the frame's list would come while
	// it does (#890).
	vdp1_sync_interval_set(-1);

	if (LIMIT_CASE(CASE_AFTER_INIT) != 0) {
		_partitions_set();
	}
	render_sort_depth_set(_sort_lists, SCENE_SORT_LIST_COUNT);

	// The first texture, at the start of its region: the word after the last command table.
	vdp1_vram_partitions_t partitions;
	vdp1_vram_partitions_get(&partitions);
	volatile uint16_t * const texture = partitions.texture_base;
	for (uint32_t i = 0; i < SCENE_TEXTURE_WIDTH * SCENE_TEXTURE_HEIGHT; i++) {
		texture[i] = SCENE_TEXTURE_WORD + i;
	}

	uint16_t width;
	uint16_t height;
	vdp2_tvmd_display_res_get(&width, &height);

	vdp1_cmdt_t cmdt;
	const uint32_t count = LIMIT_CASE(CASE_COMMANDS);

	while (true) {
		for (uint32_t i = 0; i < count; i++) {
			(void)memset(&cmdt, 0, sizeof(cmdt));

			// libmic3d's origin is the display's centre.
			int16_t x = -(width / 2);
			int16_t y = -(height / 2);

			if (i < (count - 1)) {
				x += (i % SCENE_CELL_COLUMNS) * SCENE_CELL;
				y += (i / SCENE_CELL_COLUMNS) * SCENE_CELL;

				cmdt.cmd_ctrl = VDP1_CMDT_POLYGON;
				cmdt.cmd_pmod = POLYGON_PMOD;
				cmdt.cmd_colr = 0x8000 | (i + SCENE_COLOR_FIRST);
				cmdt.cmd_vertices[0].x = x;
				cmdt.cmd_vertices[0].y = y;
				cmdt.cmd_vertices[1].x = x + SCENE_POLYGON_SIDE - 1;
				cmdt.cmd_vertices[1].y = y;
				cmdt.cmd_vertices[2].x = x + SCENE_POLYGON_SIDE - 1;
				cmdt.cmd_vertices[2].y = y + SCENE_POLYGON_SIDE - 1;
				cmdt.cmd_vertices[3].x = x;
				cmdt.cmd_vertices[3].y = y + SCENE_POLYGON_SIDE - 1;
			} else {
				cmdt.cmd_ctrl = VDP1_CMDT_NORMAL_SPRITE;
				cmdt.cmd_pmod = TEXTURE_PMOD;
				cmdt.cmd_srca = TEXTURE_VRAM_INDEX(partitions.texture_base);
				cmdt.cmd_size = TEXTURE_SIZE(SCENE_TEXTURE_WIDTH, SCENE_TEXTURE_HEIGHT);
				cmdt.cmd_vertices[0].x = x + SCENE_TEXTURE_X;
				cmdt.cmd_vertices[0].y = y + SCENE_TEXTURE_Y;
			}

			render_cmdt_nocheck_insert(&cmdt, fix16_int32_from(SCENE_DEPTH_Z));
		}
		render_end();

		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}
}

// The case's own regions, if it has them: its command tables, and after them the texture's.
static void
_partitions_set(void)
{
	if (LIMIT_CASE(CASE_TABLES) == SCENE_REGION_DEFAULT) {
		return;
	}

	vdp1_vram_partitions_set(LIMIT_CASE(CASE_TABLES), SCENE_OWN_TEXTURE_SIZE, 0, 0);
}
