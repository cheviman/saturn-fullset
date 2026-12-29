/**
 *    Name:         main.c
 *    Description:  render_list_call() called with the interrupts masked (#1209). Each trial sends a list of one polygon,
 *                  waits for a VBLANK-OUT to be pending with the mask at 15, calls render_list_call() and brings the mask
 *                  down, counting the V-blank-out handlers that ran inside the call and after it: with no sync running,
 *                  with the sync of the list before running (the VBLANK-OUT ends it), and with a put of the program's own
 *                  whose transfer's end isn't taken. mic3d_call_mask.py runs and checks it.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include "call_mask.h"

#define SPRITE_PRIORITY 6
// CMDPMOD with ECD and SPD on, as a part with no character needs (VDP1 User's Manual ST-013-R3, chapter 9, page 156)
#define POLYGON_PMOD 0x00C0
// The polygon, a few dots each side of the centre, in front of the camera at z < 0
#define POLYGON_SIDE 8
#define POLYGON_DEPTH 40
#define SORT_LIST_COUNT 16
// Ticks of phi/8 spent past the V blank's end, for its interrupt to be latched, and past a put's start, for its DMA to
// end: a line is about 455 of them
#define SETTLE_TICKS 1000

#define CM_STAGE_IDLE 1
#define CM_STAGE_BUSY 2
#define CM_STAGE_PUT 3
#define CM_STAGE_END 4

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

static volatile uint32_t _vblank_ins;
static volatile uint32_t _vblank_outs;
// Lists whose drawing has ended: the render callback's
static volatile uint32_t _drawn;

static uint32_t _record[CM_W_DONE + 1];

static void
_vblank_in(void *work __unused)
{
	_vblank_ins++;
}

static void
_vblank_out(void *work __unused)
{
	_vblank_outs++;
}

static void
_render_end_count(void *work __unused)
{
	_drawn++;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

static void
_record_write(uint32_t stage)
{
	volatile uint32_t * const vram = (volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + CM_RECORD_OFFSET);

	_record[CM_W_STAGE] = stage;

	for (uint32_t i = 0; i <= CM_W_DONE; i++) {
		vram[i] = _record[i];
	}
}

static void
_ticks_spin(uint16_t ticks)
{
	const uint16_t start = cpu_frt_count_get();

	while ((uint16_t)(cpu_frt_count_get() - start) < ticks) {
	}
}

static void
_vblank_out_next_wait(void)
{
	const uint32_t outs = _vblank_outs;

	while (_vblank_outs == outs) {
	}
}

// From inside a V blank whose V-blank-in handler has run: masks everything and waits for the blank to end, so that its
// V-blank-out is pending when this returns
static void
_vblank_out_pending(void)
{
	const uint32_t ins = _vblank_ins;

	while (_vblank_ins == ins) {
	}

	cpu_intc_mask_set(15);

	vdp2_tvmd_vblank_out_wait();

	_ticks_spin(SETTLE_TICKS);
}

static void
_list_send(uint32_t trial)
{
	vdp1_cmdt_t cmdt = { 0 };

	cmdt.cmd_ctrl = VDP1_CMDT_POLYGON;
	cmdt.cmd_pmod = POLYGON_PMOD;
	cmdt.cmd_colr = 0x8000 | ((trial + 1) * 397);
	cmdt.cmd_vertices[0].x = -POLYGON_SIDE;
	cmdt.cmd_vertices[0].y = -POLYGON_SIDE;
	cmdt.cmd_vertices[1].x = POLYGON_SIDE;
	cmdt.cmd_vertices[1].y = -POLYGON_SIDE;
	cmdt.cmd_vertices[2].x = POLYGON_SIDE;
	cmdt.cmd_vertices[2].y = POLYGON_SIDE;
	cmdt.cmd_vertices[3].x = -POLYGON_SIDE;
	cmdt.cmd_vertices[3].y = POLYGON_SIDE;

	render_cmdt_insert(&cmdt, fix16_int32_from(-POLYGON_DEPTH));
	render_list_send();
}

// Starts the list render_list_call() put, if it did, and waits for its sync
static void
_list_draw(void)
{
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();
}

// The call with the mask at 15 and what ran in it and after it; false when it changed the mask
static bool
_call_masked(uint32_t *inside, uint32_t *after)
{
	const uint32_t before = _vblank_outs;

	render_list_call();

	const uint32_t mask = cpu_intc_mask_get();
	const uint32_t returned = _vblank_outs;

	cpu_intc_mask_set(0);
	_ticks_spin(SETTLE_TICKS);

	*inside += returned - before;
	*after += _vblank_outs - returned;

	return (mask == 15);
}

static void
_idle_run(void)
{
	for (uint32_t trial = 0; trial < CM_TRIALS; trial++) {
		const uint32_t drawn = _drawn;

		_vblank_out_next_wait();
		_list_send(trial);
		_vblank_out_pending();

		if (!_call_masked(&_record[CM_W_IDLE_INSIDE], &_record[CM_W_IDLE_AFTER])) {
			_record[CM_W_IDLE_MASK]++;
		}

		_list_draw();
		_record[CM_W_IDLE_DRAWN] += _drawn - drawn;
		_record_write(CM_STAGE_IDLE);
	}
}

static void
_busy_run(void)
{
	for (uint32_t trial = 0; trial < CM_TRIALS; trial++) {
		const uint32_t drawn = _drawn;

		// A list being synced, its change asked for at the next V-blank-in
		_vblank_out_next_wait();
		_list_send(trial);
		render_list_call();
		vdp1_sync_render();
		vdp1_sync();

		// The one after, sent while it runs
		_list_send(trial + CM_TRIALS);
		_vblank_out_pending();

		if (!_call_masked(&_record[CM_W_BUSY_INSIDE], &_record[CM_W_BUSY_AFTER])) {
			_record[CM_W_BUSY_MASK]++;
		}

		vdp1_sync_wait();
		_record[CM_W_BUSY_DRAWN_EARLY] += _drawn - drawn;

		render_list_call();
		_list_draw();
		_record[CM_W_BUSY_DRAWN] += _drawn - drawn;
		_record_write(CM_STAGE_BUSY);
	}
}

static void
_put_run(void)
{
	// A table of the program's own, ended, put in the texture partition, where no list of libmic3d's is
	static vdp1_cmdt_t end_cmdt __aligned(16);

	vdp1_vram_partitions_t partitions;

	vdp1_vram_partitions_get(&partitions);

	const uint16_t index = (uint16_t)(((uintptr_t)partitions.texture_base - VDP1_VRAM(0)) / sizeof(vdp1_cmdt_t));

	vdp1_cmdt_end_set(&end_cmdt);

	for (uint32_t trial = 0; trial < CM_TRIALS; trial++) {
		const uint32_t drawn = _drawn;

		_vblank_out_next_wait();
		_list_send(trial);

		cpu_intc_mask_set(15);
		vdp1_sync_cmdt_put(&end_cmdt, 1, index);
		_ticks_spin(SETTLE_TICKS);

		render_list_call();

		if (cpu_intc_mask_get() != 15) {
			_record[CM_W_PUT_MASK]++;
		}

		cpu_intc_mask_set(0);
		_ticks_spin(SETTLE_TICKS);
		_record[CM_W_PUT_DRAWN_EARLY] += _drawn - drawn;

		render_list_call();
		_list_draw();
		_record[CM_W_PUT_DRAWN] += _drawn - drawn;
		_record_write(CM_STAGE_PUT);
	}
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
	render_two_lists_set(true);

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);

	vdp_sync_vblank_in_set(_vblank_in, NULL);
	vdp_sync_vblank_out_set(_vblank_out, NULL);
	vdp1_sync_render_set(_render_end_count, NULL);

	_record[CM_W_MAGIC] = CM_MAGIC;
	_record[CM_W_DONE] = CM_DONE;

	_idle_run();
	_busy_run();
	_put_run();
	_record_write(CM_STAGE_END);

	while (true) {
	}
}
