/**
 *    Name:         main.c
 *    Description:  Faces of meshes made in code, drawn in the sort's order whatever their attribute's link_type says
 *                  (#1174): a red square, a blue one behind it, a green floor the near plane cuts and a yellow square
 *                  between the two drawn from a fixed list, given to libmic3d in that order (red, blue, floor, yellow),
 *                  which is the pool's and not the sort's. After the frame the list in VDP1 VRAM is walked as the VDP1
 *                  walks it, and the report goes by the SCI, for mic3d_link.py: the faces in the order they are drawn,
 *                  how many of their tables aren't a jump assign, but for the return of the last, whether the walk reaches
 *                  the list's end, and a hash of what is drawn.
 *                  LINK_MODE is what the attributes say: 0 leaves link_type at 0 (mic3d_link), 1 sets
 *                  LINK_TYPE_JUMP_ASSIGN (mic3d_link_assign), which must give the same list, and 2 sets
 *                  LINK_TYPE_SKIP_ASSIGN in the red square (mic3d_link_skip), which must then not be drawn.
 *    Version:      0.1.1
 *    Created:      29-12-2026
 *    Modified:     29-12-2026 (0.1.1: the fixed list's mesh with a centre, without which it was before the near plane, and
 *                  the last table's return, which is libmic3d's)
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>
#include <mic3d.h>

#ifndef LINK_MODE
#define LINK_MODE		0
#endif

#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x1FFFE)
#define SPRITE_PRIORITY		4

#define FOV_ANGLE		DEG2ANGLE(90.0f)
#define NEAR_LEVEL		5
#define FAR_LEVEL		2
#define SORT_LISTS		256

// Equal frames drawn: the list of the last is read
#define SETTLE			2

#define CORNERS			4

enum {
	FACE_RED,
	FACE_BLUE,
	FACE_FLOOR,
	FACE_YELLOW,
	FACES
};

#define COLOR_RED		RGB1555_INITIALIZER(1, 31, 0, 0)
#define COLOR_BLUE		RGB1555_INITIALIZER(1, 0, 0, 31)
#define COLOR_GREEN		RGB1555_INITIALIZER(1, 0, 31, 0)
#define COLOR_YELLOW		RGB1555_INITIALIZER(1, 31, 31, 0)

// The most tables walked: the pool's partition has as many (VDP1_VRAM_DEFAULT_CMDT_COUNT)
#define WALK_MAX		2048
// The most letters of the order
#define ORDER_MAX		16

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

// Each face's corners, in view space: the camera is at the origin and looks to -z, y down the screen
static const fix16_vec3_t _points[FACES][CORNERS] = {
	[FACE_RED] = {
		FIX16_VEC3_INITIALIZER(-20.0, -20.0, -100.0), FIX16_VEC3_INITIALIZER(20.0, -20.0, -100.0),
		FIX16_VEC3_INITIALIZER(20.0, 20.0, -100.0), FIX16_VEC3_INITIALIZER(-20.0, 20.0, -100.0)
	},
	[FACE_BLUE] = {
		FIX16_VEC3_INITIALIZER(-60.0, -60.0, -200.0), FIX16_VEC3_INITIALIZER(60.0, -60.0, -200.0),
		FIX16_VEC3_INITIALIZER(60.0, 60.0, -200.0), FIX16_VEC3_INITIALIZER(-60.0, 60.0, -200.0)
	},
	// Its last two corners behind the eye
	[FACE_FLOOR] = {
		FIX16_VEC3_INITIALIZER(-30.0, 20.0, -80.0), FIX16_VEC3_INITIALIZER(30.0, 20.0, -80.0),
		FIX16_VEC3_INITIALIZER(30.0, 20.0, 10.0), FIX16_VEC3_INITIALIZER(-30.0, 20.0, 10.0)
	},
	[FACE_YELLOW] = {
		FIX16_VEC3_INITIALIZER(-30.0, -30.0, -150.0), FIX16_VEC3_INITIALIZER(30.0, -30.0, -150.0),
		FIX16_VEC3_INITIALIZER(30.0, 30.0, -150.0), FIX16_VEC3_INITIALIZER(-30.0, 30.0, -150.0)
	}
};

static const rgb1555_t _face_colors[FACES] = {
	[FACE_RED] = COLOR_RED,
	[FACE_BLUE] = COLOR_BLUE,
	[FACE_FLOOR] = COLOR_GREEN,
	[FACE_YELLOW] = COLOR_YELLOW
};

static const char _face_letters[FACES] = { 'R', 'B', 'G', 'Y' };

static const polygon_t _polygons[1] = {
	{
		.flags = { .sort_type = SORT_TYPE_CENTER, .plane_type = PLANE_TYPE_DOUBLE },
		.indices = { .p = { 0, 1, 2, 3 } }
	}
};

static attribute_t _attributes[FACES];
static mesh_t _meshes[FACES];
static fix16_mat43_t _still;

// The yellow square's list, right from anywhere: a turn of no size taken the long way round
static mesh_fixed_face_t _fixed_faces[1];
static const mesh_fixed_list_t _fixed_lists[1] = {
	{ .faces = _fixed_faces, .count = 1 }
};
static const fix16_vec3_t _fixed_centre = FIX16_VEC3_INITIALIZER(0.0, 0.0, -150.0);
static const mesh_fixed_t _fixed = {
	.lists = _fixed_lists,
	.count = 1,
	.distance = { 0, FIX16(1000.0) },
	.height = { FIX16(-1000.0), FIX16(1000.0) },
	.wide = true
};

static void
_meshes_make(void)
{
	for (uint32_t f = 0; f < FACES; f++) {
		_attributes[f].control.command = COMMAND_TYPE_POLYGON;
		_attributes[f].palette_data.base_color = _face_colors[f];

		if (LINK_MODE == 1) {
			_attributes[f].control.link_type = LINK_TYPE_JUMP_ASSIGN;
		}

		_meshes[f] = (mesh_t){
			.points = _points[f],
			.points_count = CORNERS,
			.polygons = _polygons,
			.attributes = &_attributes[f],
			.polygons_count = 1,
			.bound = { .radius = MESH_BOUND_NONE }
		};
	}

	if (LINK_MODE == 2) {
		_attributes[FACE_RED].control.link_type = LINK_TYPE_SKIP_ASSIGN;
	}

	// A list's mesh is sorted whole by its bound's centre
	_meshes[FACE_YELLOW].bound.center = _fixed_centre;
	_fixed_faces[0] = (mesh_fixed_face_t){ .polygon = 0, .color = _face_colors[FACE_YELLOW].raw };
}

static void
_frame_draw(void)
{
	render_mesh_xform(&_meshes[FACE_RED], &_still);
	render_mesh_xform(&_meshes[FACE_BLUE], &_still);
	render_mesh_xform(&_meshes[FACE_FLOOR], &_still);
	render_fixed_xform(&_meshes[FACE_YELLOW], &_fixed, 0, &_still);

	render_end();

	vdp1_sync_render();
	vdp1_sync();
	vdp2_sync();
	vdp2_sync_wait();
	vdp1_sync_wait();
}

// The face a polygon command's colour is of, or FACES
static uint32_t
_face_find(uint16_t color)
{
	uint32_t f = 0;

	while ((f < FACES) && (_face_colors[f].raw != color)) {
		f++;
	}

	return f;
}

static void
_list_report(void)
{
	const volatile uint16_t * const vram = (const volatile uint16_t *)VDP1_VRAM(0);

	char order[ORDER_MAX + 1];
	uint32_t length = 0;
	uint32_t not_assign = 0;
	uint32_t hash = 0x811C9DC5UL;
	bool end = false;
	bool last_returns = false;

	uint32_t at = 0;
	uint32_t back = 0;

	for (uint32_t n = 0; n < WALK_MAX; n++) {
		const volatile uint16_t * const cmdt = &vram[at / 2];
		const uint16_t ctrl = cmdt[0];

		if ((ctrl & 0x8000) != 0) {
			end = true;
			break;
		}

		// CMDCTRL's JP (ST-013-R3): bit 14 skips the command, bits 13 and 12 say where the next is
		if (((ctrl & 0x4000) == 0) && ((ctrl & 15) == VDP1_CMDT_POLYGON)) {
			const uint32_t face = _face_find(cmdt[3]);

			if (face < FACES) {
				if ((ctrl & 0x7000) != VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN) {
					not_assign++;
				}

				// The sorted faces are a subroutine, and libmic3d ends it in the last one's table
				last_returns = ((ctrl & 0x7000) == VDP1_CMDT_LINK_TYPE_JUMP_RETURN);

				// A cut face's quads are one after another
				if ((length < ORDER_MAX) && ((length == 0) || (order[length - 1] != _face_letters[face]))) {
					order[length++] = _face_letters[face];
				}

				// Every word of the table that the VDP1 reads for a polygon but the link
				hash = (hash ^ (((uint32_t)ctrl << 16) | cmdt[2])) * 0x01000193UL;
				hash = (hash ^ cmdt[3]) * 0x01000193UL;

				for (uint32_t k = 6; k < 14; k++) {
					hash = (hash ^ cmdt[k]) * 0x01000193UL;
				}
			}
		}

		const uint32_t jump = (ctrl >> 12) & 3;
		const uint32_t after = at + 32;
		const uint32_t link = (uint32_t)cmdt[1] * 8;

		at = (jump == 0) ? after : ((jump == 3) ? back : link);

		if (jump == 2) {
			back = after;
		}
	}

	order[length] = '\0';

	if (last_returns) {
		not_assign--;
	}

	printf("order %s modes %lu end %u drawn %08lX\n", order, (unsigned long)not_assign, end ? 1 : 0,
	    (unsigned long)hash);
	dbgio_printf("\x1B[H\x1B[2J#1174: %s, %lu, end %u\n", order, (unsigned long)not_assign, end ? 1 : 0);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

int
main(void)
{
	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp1_sync_interval_set(-1);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);

	mic3d_init(&_workarea);
	render_perspective_set(FOV_ANGLE);
	render_near_level_set(NEAR_LEVEL);
	render_far_level_set(FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	fix16_mat43_identity(&_still);
	fix16_mat43_identity(camera_matrix_get());

	_meshes_make();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	vdp2_tvmd_display_set();

	for (uint32_t i = 0; i < SETTLE; i++) {
		_frame_draw();
	}

	_list_report();

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	printf("done\n");

	while (true) {
	}
}
