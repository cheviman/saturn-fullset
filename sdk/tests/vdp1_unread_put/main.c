/**
 *    Name:         main.c
 *    Description:  The unread put discs (#1106): each picture's list is written to VRAM while the one before is being
 *                  drawn, then the command that jumps to it is put, as vdp1_unread_put_test.h has them. Every picture
 *                  is read back from its frame buffer (nothing is erased, and every list covers the screen), and the
 *                  put's time is taken. Shown on the screen for a console and left in VDP2 VRAM for
 *                  sdk/tests/vdp1_unread_put.py.
 *    Version:      0.2.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026 (0.2.0: vdp1_sync_put_wait() after the sync's end, #1126)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "vdp1_unread_put_test.h"

#define VERSION "vdp1_unread_put 0.2.0 (#1106)"

// The frame buffer's row, in dots
#define FB_WIDTH	512

#define STRINGIFY(x)	#x
#define AT(row, col)	"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR		"\x1b[2J"

static volatile uint32_t _fields;
static volatile uint32_t _renders;
static volatile uint32_t _puts;

static uint32_t _record[VU_RECORD_WORDS];
static vdp1_cmdt_t _lists[2][VU_LIST_COUNT];
static vdp1_cmdt_t _preamble[VU_JUMP_INDEX + 1];

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

static void
_render(void *work __unused)
{
	_renders++;
}

static void
_put(void *work __unused)
{
	_puts++;
}

static rgb1555_t
_color(uint32_t picture)
{
	return (rgb1555_t)RGB1555(1, (picture + 1) & 31, (picture * 7) & 31, 31 - (picture & 31));
}

static void
_list_init(vdp1_cmdt_t *list)
{
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };
	vdp1_cmdt_t *cmdt = list;

	for (uint32_t stripe = 0; stripe < VU_STRIPES; stripe++) {
		const int16_t top = stripe * VU_STRIPE_ROWS;
		const int16_t bottom = top + VU_STRIPE_ROWS - 1;
		const int16_vec2_t points[] = {
			INT16_VEC2_INITIALIZER(0, top),
			INT16_VEC2_INITIALIZER(VU_SCREEN_WIDTH - 1, top),
			INT16_VEC2_INITIALIZER(VU_SCREEN_WIDTH - 1, bottom),
			INT16_VEC2_INITIALIZER(0, bottom)
		};

		for (uint32_t layer = 0; layer < VU_LAYERS; layer++) {
			vdp1_cmdt_polygon_set(cmdt);
			vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
			vdp1_cmdt_vtx_set(cmdt, points);
			cmdt++;
		}
	}

	vdp1_cmdt_end_set(cmdt);
}

static void
_list_color(vdp1_cmdt_t *list, uint32_t picture)
{
	for (uint32_t i = 0; i < (VU_LIST_COUNT - 1); i++) {
		vdp1_cmdt_color_set(&list[i], _color(picture));
	}
}

static void
_preamble_put(uint16_t first, uint16_t count)
{
	vdp1_sync_cmdt_put(&_preamble[first], count, first);
}

static void
_jump_set(uint16_t place)
{
	/* The preamble's fourth table is its end, and the link type's setter keeps the end bit */
	_preamble[VU_JUMP_INDEX] = (vdp1_cmdt_t){0};
	vdp1_cmdt_link_type_set(&_preamble[VU_JUMP_INDEX], VDP1_CMDT_LINK_TYPE_SKIP_ASSIGN);
	vdp1_cmdt_link_set(&_preamble[VU_JUMP_INDEX], place);
}

// The buffer now drawn on holds the picture two changes ago, until the next list is started
static void
_picture_check(uint32_t *result, uint32_t picture)
{
	static const uint16_t columns[] = { 4, 100, 200, VU_SCREEN_WIDTH - 5 };

	const uint16_t expected = _color(picture).raw;
	uint16_t first = 0;
	bool wrong = false;
	bool torn = false;

	for (uint32_t stripe = 0; stripe < VU_STRIPES; stripe++) {
		const uint32_t y = (stripe * VU_STRIPE_ROWS) + (VU_STRIPE_ROWS / 2);

		for (uint32_t i = 0; i < 4; i++) {
			const uint16_t dot = *(volatile uint16_t *)VDP1_FB(((y * FB_WIDTH) + columns[i]) * sizeof(uint16_t));

			if ((stripe == 0) && (i == 0)) {
				first = dot;
			}

			wrong |= (dot != expected);
			torn |= (dot != first);
		}
	}

	result[VU_S_CHECKED]++;
	result[VU_S_WRONG] += wrong ? 1 : 0;
	result[VU_S_TORN] += torn ? 1 : 0;
}

static uint16_t
_list_put(const vdp1_cmdt_t *list, uint16_t place)
{
	const uint16_t start = cpu_frt_count_get();

#if VU_DISC == VU_DISC_BEFORE
	vdp1_sync_cmdt_put(list, VU_LIST_COUNT, place);
#else
	vdp1_sync_cmdt_unread_put(list, VU_LIST_COUNT, place);
#endif

	return (uint16_t)(cpu_frt_count_get() - start);
}

static void
_step_run(uint32_t step)
{
	uint32_t * const result = &_record[VU_W_STEPS + (step * VU_STEP_WORDS)];
	const bool around = (step == VU_STEP_AROUND);
	const bool after = (step == VU_STEP_AFTER);

	vdp1_sync_interval_set((step == VU_STEP_FIXED) ? 2 : -1);
	vdp1_sync_change_set((step == VU_STEP_COMMIT) ? VDP1_SYNC_CHANGE_COMMIT : VDP1_SYNC_CHANGE_DRAWN);
	vdp2_tvmd_vblank_in_next_wait(2);
	vdp2_tvmd_vblank_out_wait();

	_renders = 0;
	_puts = 0;
	result[VU_S_PUT_MIN] = UINT32_MAX;

	const uint32_t fields = _fields;
	uint16_t started = cpu_frt_count_get();
	uint32_t sync_puts = 0;

	for (uint32_t picture = 0; picture < VU_PICTURES; picture++) {
#if VU_DISC == VU_DISC_OVER
		const uint16_t place = VU_PLACE_0;
#else
		const uint16_t place = ((picture & 1) != 0) ? VU_PLACE_1 : VU_PLACE_0;
#endif
		vdp1_cmdt_t * const list = _lists[picture & 1];

		/* The source of the put two pictures ago is free */
		vdp1_sync_put_wait();
		_list_color(list, picture);

		uint16_t took = 0;

		if (!around && !after) {
			if (picture > 0) {
				while ((uint16_t)(cpu_frt_count_get() - started) < VU_DELAY_TICKS) {
				}

				result[VU_S_DRAWING] += (vdp1_transfer_status_get().cef == 0) ? 1 : 0;
			}

			took = _list_put(list, place);
#if VU_DISC == VU_DISC_BEFORE
			sync_puts++;
#endif
		}

		vdp1_sync_wait();

		if (picture >= 2) {
			_picture_check(result, picture - 2);
		}

		if (after) {
			took = _list_put(list, place);
#if VU_DISC == VU_DISC_BEFORE
			sync_puts++;
#endif
		}

		_jump_set(place);

		const uint16_t jump_start = cpu_frt_count_get();

		_preamble_put(VU_JUMP_INDEX, 1);

		const uint16_t jump_took = (uint16_t)(cpu_frt_count_get() - jump_start);

		sync_puts++;

		if (around) {
			took = _list_put(list, place);
#if VU_DISC == VU_DISC_BEFORE
			sync_puts++;
#endif
		}

		vdp1_sync_render();
		started = cpu_frt_count_get();
		vdp1_sync();

		if (step == VU_STEP_COMMIT) {
			vdp2_sync();
		}

		/* The first one has no list being drawn */
		if (picture > 0) {
			result[VU_S_PUT_MIN] = (took < result[VU_S_PUT_MIN]) ? took : result[VU_S_PUT_MIN];
			result[VU_S_PUT_MAX] = (took > result[VU_S_PUT_MAX]) ? took : result[VU_S_PUT_MAX];
			result[VU_S_PUT_SUM] += took;
			result[VU_S_JUMP_MAX] = (jump_took > result[VU_S_JUMP_MAX]) ? jump_took : result[VU_S_JUMP_MAX];
		}
	}

	vdp1_sync_wait();

	result[VU_S_FIELDS] = _fields - fields;
	result[VU_S_RENDERS] = _renders;
	/* Over the sync's own: an unread put calls none */
	result[VU_S_PUTS] = _puts - sync_puts;
}

static void
_put_wait_check(void)
{
	vdp1_sync_interval_set(0);

	for (uint32_t trial = 0; trial < VU_WAIT_TRIALS; trial++) {
		_preamble_put(VU_JUMP_INDEX, 1);
		vdp1_sync_put_wait();

		const uint32_t renders = _renders;

		vdp1_sync_render();
		vdp1_sync();

		/* The V-blank-in: the list is ended, and its sync goes on until the VBLANK-OUT */
		while (_renders == renders) {
		}

		const uint16_t start = cpu_frt_count_get();

		while ((uint16_t)(cpu_frt_count_get() - start) < (trial * VU_WAIT_TICKS)) {
		}

		vdp1_sync_cmdt_put(_lists[0], VU_WAIT_COUNT, VU_WAIT_PLACE);

		const bool inside = vdp1_sync_busy();

		vdp1_sync_wait();

		if (inside && (scu_dma_level_busy(0) != 0)) {
			_record[VU_W_WAIT_ACROSS]++;
			vdp1_sync_put_wait();
			_record[VU_W_WAIT_EARLY] += (scu_dma_level_busy(0) != 0) ? 1 : 0;
		}
	}
}

static void
_vdp2_busy_check(void)
{
	_record[VU_W_VDP2_IDLE] = vdp2_sync_busy() ? 1 : 0;

	vdp2_tvmd_vcount_wait(100);

	const uint32_t fields = _fields;

	vdp2_sync();
	_record[VU_W_VDP2_ASKED] = vdp2_sync_busy() ? 1 : 0;

	uint32_t turns = 0;

	while (vdp2_sync_busy()) {
		turns++;
	}

	_record[VU_W_VDP2_TURNS] = turns;
	_record[VU_W_VDP2_FIELDS] = _fields - fields;
	_record[VU_W_VDP2_DONE] = vdp2_sync_busy() ? 1 : 0;
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf(CLEAR AT(5, 1) VERSION AT(6, 1) "measuring...");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	vdp_sync_vblank_in_set(_vblank_in, NULL);
	vdp1_sync_render_set(_render, NULL);
	vdp1_sync_put_set(_put, NULL);

	_record[VU_W_MAGIC] = VU_MAGIC;
	_record[VU_W_DISC] = VU_DISC;

	_vdp2_busy_check();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);

	const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(VU_SCREEN_WIDTH - 1, VU_SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(VU_SCREEN_WIDTH - 1, VU_SCREEN_HEIGHT - 1),
		.local        = INT16_VEC2_INITIALIZER(0, 0)
	};

	vdp1_env_preamble_populate(_preamble, &env_coords);
	_list_init(_lists[0]);
	_list_init(_lists[1]);

	/* Nothing is erased: a frame buffer keeps its picture until a list is drawn on it */
	vdp1_sync_mode_set(VDP1_SYNC_MODE_CHANGE_ONLY);

	/* The preamble and the jump, with an end where the jump goes: VRAM holds nothing to run into */
	vdp1_sync_interval_set(-1);
	_jump_set(VU_PLACE_0);
	_preamble_put(0, VU_JUMP_INDEX + 1);
	vdp1_sync_put_wait();
	vdp1_cmdt_end_set((vdp1_cmdt_t *)VDP1_VRAM(VU_PLACE_0 * sizeof(vdp1_cmdt_t)));
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();

	for (uint32_t step = 0; step < VU_STEPS; step++) {
		_step_run(step);
	}

	_put_wait_check();

	vdp1_sync_change_set(VDP1_SYNC_CHANGE_DRAWN);
	vdp1_sync_mode_set(VDP1_SYNC_MODE_ERASE_CHANGE);
	_record[VU_W_DONE] = VU_DONE;

	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, VU_RECORD_OFFSET);

	for (uint32_t w = 0; w < VU_RECORD_WORDS; w++) {
		record[w] = _record[w];
	}

	dbgio_printf(CLEAR AT(5, 1) VERSION AT(6, 1) "disc %u, ticks of phi/32", VU_DISC);

	for (uint32_t step = 0; step < VU_STEPS; step++) {
		const uint32_t * const result = &_record[VU_W_STEPS + (step * VU_STEP_WORDS)];

		dbgio_printf("\nstep %lu: wrong %lu of %lu, put %lu-%lu, %lu fields", (unsigned long)step,
		    (unsigned long)result[VU_S_WRONG], (unsigned long)result[VU_S_CHECKED],
		    (unsigned long)result[VU_S_PUT_MIN], (unsigned long)result[VU_S_PUT_MAX],
		    (unsigned long)result[VU_S_FIELDS]);
	}

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 12));
	vdp2_sprite_priority_set(0, 1);
	vdp1_env_default_set();
	vdp2_tvmd_display_set();
}
