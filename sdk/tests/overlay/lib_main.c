/**
 *    Name:         lib_main.c
 *    Description:  sdk/tests/overlay's program with a library in its overlays (#1155): the resident code sets
 *                  libmic3d's texture table, then loads LIBA, LIBB and LIBA again, each of which sets its own, and checks that
 *                  each copy holds its own. Each check's line goes out over the master's SCI and the screen, as main.c's. With
 *                  OVERLAY_TEST_SHARED the overlays have no LIBRARIES and call the program's one copy: the control, whose checks
 *                  of copies must fail. Without OVERLAY_TEST_RESIDENT the resident code calls no libmic3d, for the programs whose
 *                  resident size is compared, which are only linked.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <mm/overlay.h>

#include "lib_test.h"

// The region, the link's (janus.x's copy saturn.cmake writes).
extern uint8_t __janus_overlay_region_start[];
extern uint8_t __janus_overlay_region_end[];

#define COLOR_RUNNING			RGB1555(1, 0, 0, 16)
#define COLOR_PASSED			RGB1555(1, 0, 20, 0)
#define COLOR_FAILED			RGB1555(1, 20, 0, 0)
#define BACK_COLOR_ADDR			VDP2_VRAM_ADDR(3, 0x01FFFE)

// The work area every copy of libmic3d is given: one runs at a time, and what a copy keeps of its own is in its .bss.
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

// Read at run time, so the calls it guards stay in the link.
static volatile bool _draw = false;

static uint32_t _row = 1;
static bool _failed = false;

static void
_line(const char *line)
{
	printf("%s\n", line);
	dbgio_printf("\x1b[%lu;1H%s", (unsigned long)_row, line);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
	_row++;
}

static void
_check(const char *name, bool ok, uint32_t value)
{
	char line[64];

	snprintf(line, sizeof(line), "overlay: %s %s %08lX", name, ok ? "PASS" : "FAIL", (unsigned long)value);
	_line(line);
	_failed = _failed || !ok;
}

static int
_load(const char *name)
{
	const int ret = overlay_load(name);
	char line[64];

	snprintf(line, sizeof(line), "overlay: load %s %d", name, ret);
	_line(line);
	_failed = _failed || (ret != 0);

	return ret;
}

static bool
_in_region(uintptr_t address)
{
	return (address >= (uintptr_t)__janus_overlay_region_start) && (address < (uintptr_t)__janus_overlay_region_end);
}

#ifdef OVERLAY_TEST_RESIDENT
// The resident code's texture table, which no overlay's copy may replace.
static const texture_t _textures[1];
#endif

static void
_resident_set(void)
{
#ifdef OVERLAY_TEST_RESIDENT
	mic3d_init(&_workarea);
	tlist_set(_textures, 1);
	cpu_divu_ovfi_clear();
#endif
}

static bool
_resident_kept(void)
{
#ifdef OVERLAY_TEST_RESIDENT
	return tlist_get() == _textures;
#else
	return true;
#endif
}

// An overlay's checks: what its copy holds, where its copy is, and the resident code's table after it.
static void
_checks(const char *own, const char *copy, const char *kept, const lib_test_seen_t *seen)
{
	_check(own, seen->got == seen->set, (uint32_t)(uintptr_t)seen->got);
	_check(copy, _in_region(seen->function), (uint32_t)seen->function);
	_check(kept, _resident_kept(), (uint32_t)(uintptr_t)seen->set);
}

int
main(void)
{
	lib_test_seen_t seen;
	int16_vec2_t corners[4] = { 0 };

	vdp2_sync();
	vdp2_sync_wait();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	_resident_set();
	_check("resident_set", _resident_kept(), 0);

	if (_load("LIBA") == 0) {
		liba_run(&_workarea, _draw, &seen);
		_checks("a_own", "a_copy", "a_kept", &seen);
	}
	if (_load("LIBB") == 0) {
		libb_run(&_workarea, _draw, &seen, corners);
		_checks("b_own", "b_copy", "b_kept", &seen);
		// The 16 dots of the sprite across and down, whichever way the last corners are rounded.
		_check("b_layer2d", corners[1].x > corners[0].x && corners[3].y > corners[0].y,
		    ((uint32_t)(uint16_t)corners[0].x << 16) | (uint16_t)corners[1].x);
	}
	// LIBA over LIBB: its library's state is the file's again.
	if (_load("LIBA") == 0) {
		liba_run(&_workarea, _draw, &seen);
		_checks("again_own", "again_copy", "again_kept", &seen);
	}

	_line("overlay: end");
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, _failed ? COLOR_FAILED : COLOR_PASSED);

	while (true) {
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();
}
