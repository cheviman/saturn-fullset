/**
 *    Name:         main.c
 *    Description:  The view distance (#1210): math3d_view_distance_calc for every angle it takes and both widths, and
 *                  where render_point_xform puts a point with the projection set by render_view_distance_set and by
 *                  render_perspective_set, all in VDP2 VRAM for mic3d_view_distance.py.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "view_distance.h"

#define SORT_LIST_COUNT 16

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

static uint32_t _record[VD_W_DONE + 1];

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

static void
_point_record(uint32_t n)
{
	const fix16_vec3_t point = {
		.x = fix16_int32_from(VD_POINT_X),
		.y = fix16_int32_from(VD_POINT_Y),
		.z = fix16_int32_from(-VD_GIVEN)
	};
	fix16_mat43_t world;
	xform_t xform;

	fix16_mat43_identity(&world);
	render_point_xform(&world, &point, &xform);

	_record[VD_W_POINTS + (2 * n)] = (uint32_t)(int32_t)xform.screen_point.x;
	_record[VD_W_POINTS + (2 * n) + 1] = (uint32_t)(int32_t)xform.screen_point.y;
}

static void
_distances_write(void)
{
	volatile uint32_t *table = (volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + VD_TABLE_OFFSET);
	static const int16_t widths[VD_WIDTHS] = { VD_WIDTH_0, VD_WIDTH_1 };

	for (uint32_t w = 0; w < VD_WIDTHS; w++) {
		for (uint32_t angle = VD_ANGLE_FIRST; angle <= VD_ANGLE_LAST; angle++) {
			*table++ = (uint32_t)math3d_view_distance_calc(widths[w], (angle_t)angle);
		}
	}
}

static void
_points_run(void)
{
	const fix16_t distance_90 = math3d_view_distance_calc(VD_WIDTH_0, DEG2ANGLE(90.0));

	render_view_distance_set(fix16_int32_from(VD_GIVEN));
	_point_record(VD_CASE_GIVEN);
	render_perspective_set(VD_GIVEN_ANGLE);
	_point_record(VD_CASE_ANGLE);
	render_perspective_set(DEG2ANGLE(90.0));
	_point_record(VD_CASE_90);
	render_view_distance_set(distance_90);
	_point_record(VD_CASE_90_GIVEN);
	render_view_distance_set(fix16_int32_from(VD_PAST_NEAREST));
	_point_record(VD_CASE_NEAREST);
	render_perspective_set(DEG2ANGLE(120.0));
	_point_record(VD_CASE_120);
	render_view_distance_set(fix16_int32_from(VD_PAST_FARTHEST));
	_point_record(VD_CASE_FARTHEST);
	render_perspective_set(DEG2ANGLE(20.0));
	_point_record(VD_CASE_20);
	render_view_distance_set(fix16_int32_from(VD_GIVEN));
	render_perspective_set(DEG2ANGLE(90.0));
	_point_record(VD_CASE_BACK);
}

int
main(void)
{
	mic3d_init(&_workarea);
	render_sort_depth_set(_sort_lists, SORT_LIST_COUNT);

	_distances_write();
	_points_run();

	_record[VD_W_MAGIC] = VD_MAGIC;
	_record[VD_W_DONE] = VD_DONE;

	volatile uint32_t * const vram = (volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + VD_RECORD_OFFSET);

	for (uint32_t i = 0; i <= VD_W_DONE; i++) {
		vram[i] = _record[i];
	}

	while (true) {
	}
}
