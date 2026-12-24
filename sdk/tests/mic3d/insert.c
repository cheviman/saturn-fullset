/**
 *    Name:         insert.c
 *    Description:  render_cmdt_insert's test program (#335): inserts insert.h's commands, and nothing else, every
 *                  frame. insert.py checks the command list and the frame they leave against what the VDP1 User's
 *                  Manual says each command has and draws. A split disc (#375, MIC3D_SPLIT) sets libmic3d to split
 *                  the meshes' points with the slave, which these commands have none of, and must leave the same.
 *    Version:      0.2.2
 *    Created:      30-11-2026
 *    Modified:     24-12-2026 (0.2.2: one drawing a list, vdp1_sync_interval_set(-1), #890);
 *                  22-12-2026 (0.2.1: the workarea has no z_values, #955);
 *                  30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "insert.h"

// The back screen's colour word, the last word of bank B1, as main.c's.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

// As main.c's: libmic3d's polygons and sprites are RGB pixels, whose priority is sprite register 0's.
#define SPRITE_PRIORITY 6

// scene_commands's columns.
#define COMMAND_CTRL 0
#define COMMAND_COLR 1
#define COMMAND_GOURAUD 2
#define COMMAND_VERTICES 4
#define COMMAND_VERTEX_FIELDS 2
#define COMMAND_COUNT (sizeof(scene_commands) / sizeof(scene_commands[0]) / SCENE_COMMAND_FIELDS)

// A command table's four vertices, and a Gouraud table's four entries.
#define VERTEX_COUNT 4
#define GST_TABLE_WORDS 4

// The character's quarters: scene_quarters's index is the row's half times 2 plus the column's.
#define QUARTER_COLUMNS 2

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

// light_gst_set's pool.
static vdp1_gouraud_table_t _pool[SCENE_POOL_COUNT];

// The program's commands: built once and inserted every frame, so one libmic3d changed would show on the next.
static vdp1_cmdt_t _commands[COMMAND_COUNT];

void
user_init(void)
{
	// libmic3d draws 352x224, the VDP2's normal B horizontal mode, as main.c.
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

	mic3d_init(&_workarea);

	// One drawing a list: Janus's automatic interval draws it again every field, and the frame's list would come while
	// it does (#890).
	vdp1_sync_interval_set(-1);

	render_perspective_set(SCENE_FOV_ANGLE);
	render_far_level_set(SCENE_FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SCENE_SORT_LIST_COUNT);

	volatile uint16_t * const character = (volatile uint16_t *)VDP1_VRAM(SCENE_CHARACTER_VRAM);
	for (uint32_t y = 0; y < SCENE_CHARACTER_HEIGHT; y++) {
		for (uint32_t x = 0; x < SCENE_CHARACTER_WIDTH; x++) {
			const uint32_t quarter = ((y >= SCENE_CHARACTER_HEIGHT / 2) ? QUARTER_COLUMNS : 0) +
			    ((x >= SCENE_CHARACTER_WIDTH / 2) ? 1 : 0);

			character[(y * SCENE_CHARACTER_WIDTH) + x] = scene_quarters[quarter];
		}
	}

	volatile uint16_t * const gst = (volatile uint16_t *)VDP1_VRAM(SCENE_GST_VRAM);
	for (uint32_t i = 0; i < GST_TABLE_WORDS; i++) {
		gst[i] = SCENE_GST_ENTRY;
	}
	volatile uint16_t * const pool = (volatile uint16_t *)VDP1_VRAM(SCENE_POOL_VRAM);
	for (uint32_t i = 0; i < SCENE_POOL_COUNT * GST_TABLE_WORDS; i++) {
		pool[i] = SCENE_POOL_FILL;
	}
	light_gst_set(_pool, SCENE_POOL_COUNT, VDP1_VRAM(SCENE_POOL_VRAM));

	for (uint32_t i = 0; i < COMMAND_COUNT; i++) {
		const int32_t * const row = &scene_commands[i * SCENE_COMMAND_FIELDS];
		vdp1_cmdt_t * const cmdt = &_commands[i];

		cmdt->cmd_ctrl = row[COMMAND_CTRL];
		cmdt->cmd_colr = row[COMMAND_COLR];
		// A command with a character is one of the first three (Table 8.3, page 145).
		if ((row[COMMAND_CTRL] & 0x000F) <= VDP1_CMDT_DISTORTED_SPRITE) {
			cmdt->cmd_pmod = SCENE_SPRITE_PMOD;
			cmdt->cmd_srca = TEXTURE_VRAM_INDEX(VDP1_VRAM(SCENE_CHARACTER_VRAM));
			cmdt->cmd_size = TEXTURE_SIZE(SCENE_CHARACTER_WIDTH, SCENE_CHARACTER_HEIGHT);
		} else {
			cmdt->cmd_pmod = SCENE_PLAIN_PMOD;
		}
		if (row[COMMAND_GOURAUD] != 0) {
			cmdt->cmd_pmod |= SCENE_GOURAUD_PMOD;
			vdp1_cmdt_gouraud_base_set(cmdt, VDP1_VRAM(SCENE_GST_VRAM));
		}
		for (uint32_t k = 0; k < VERTEX_COUNT; k++) {
			const int32_t * const vertex = &row[COMMAND_VERTICES + (k * COMMAND_VERTEX_FIELDS)];

			cmdt->cmd_vertices[k].x = vertex[0];
			cmdt->cmd_vertices[k].y = vertex[1];
		}
	}

#ifdef MIC3D_SPLIT
	render_cpus_set(RENDER_CPUS_SPLIT);
#endif

	while (true) {
		for (uint32_t i = 0; i < COMMAND_COUNT; i++) {
			render_cmdt_insert(&_commands[i], fix16_int32_from(SCENE_DEPTH_Z));
		}
		render_end();

		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}
}
