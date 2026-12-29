/**
 *    Name:         main.c
 *    Description:  The test of the VDP1's time (#1178): lists of a known number of polygons, and twice as long, in
 *                  every interval and every vdp1_sync_change_set(), and one with no end. Each frame's figure of
 *                  vdp1_sync_time_get and, with TEST_METER, of the performance meter goes to VDP2 VRAM, which
 *                  sdk/tests/vdp1_time.py reads from the emulator's dump.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <string.h>

#if TEST_METER
#include <perf_meter.h>
#endif

#ifndef TEST_METER
#define TEST_METER		0
#endif
// The meter's text on dbgio, for the control of what nm shows.
#ifndef TEST_METER_DBGIO
#define TEST_METER_DBGIO	0
#endif
// Asks for no figure at all, for what nm shows.
#ifndef TEST_NONE
#define TEST_NONE		0
#endif

// The polygons of a step's list, and their side: an area the VDP1 draws well within a field, twice over.
#define TEST_POLYGONS		12
#define TEST_SIDE		48
#define TEST_COLUMNS		6
#define TEST_FRAMES		8
#define TEST_CMDTS_MAX		(3 + (2 * TEST_POLYGONS) + 1)

// STEP(interval, change, polygons, endless). An endless list is an invalid command and a polygon linked to itself
// (#608), which only the fixed interval gets past, by cutting it.
#define TEST_STEPS(STEP)							\
	STEP(-1, VDP1_SYNC_CHANGE_DRAWN, TEST_POLYGONS, 0)			\
	STEP(-1, VDP1_SYNC_CHANGE_DRAWN, 2 * TEST_POLYGONS, 0)			\
	STEP(1, VDP1_SYNC_CHANGE_DRAWN, TEST_POLYGONS, 0)			\
	STEP(1, VDP1_SYNC_CHANGE_DRAWN, 2 * TEST_POLYGONS, 0)			\
	STEP(0, VDP1_SYNC_CHANGE_DRAWN, TEST_POLYGONS, 0)			\
	STEP(0, VDP1_SYNC_CHANGE_DRAWN, 2 * TEST_POLYGONS, 0)			\
	STEP(-1, VDP1_SYNC_CHANGE_COMMIT, TEST_POLYGONS, 0)			\
	STEP(-1, VDP1_SYNC_CHANGE_COMMIT, 2 * TEST_POLYGONS, 0)			\
	STEP(-1, VDP1_SYNC_CHANGE_TOGETHER, TEST_POLYGONS, 0)			\
	STEP(-1, VDP1_SYNC_CHANGE_TOGETHER, 2 * TEST_POLYGONS, 0)		\
	STEP(1, VDP1_SYNC_CHANGE_DRAWN, 1, 1)

typedef struct step {
	int8_t interval;
	uint8_t change;
	uint8_t polygons;
	uint8_t endless;
} step_t;

#define TEST_STEP(interval, change, polygons, endless)	{ interval, change, polygons, endless },
static const step_t _steps[] = { TEST_STEPS(TEST_STEP) };

#define STEPS			(sizeof(_steps) / sizeof(_steps[0]))

// The record: the done marker, written last, and the frames; then TEST_WORDS words a frame from the third:
//	0, 1, 2	vdp1_sync_time_get's ticks, mark * 256 + clock_div and drawings before perf_meter_update
//	3, 4	the meter's VDP1 ticks and mark * 256 + clock_div
//	5, 6	vdp1_sync_time_get's ticks and drawings after it
#define TEST_RECORD		VDP2_VRAM_ADDR(2, 0x10000)
#define TEST_DONE		0x1178D07EUL
#define TEST_WORDS		7

static vdp1_cmdt_t _cmdts[TEST_CMDTS_MAX] __aligned(32);

static uint32_t
_list_make(const step_t *step)
{
	const int16_vec2_t clip = INT16_VEC2_INITIALIZER(319, 223);
	const int16_vec2_t origin = INT16_VEC2_INITIALIZER(0, 0);
	uint32_t count = 0;

	(void)memset(_cmdts, 0, sizeof(_cmdts));

	vdp1_cmdt_system_clip_coord_set(&_cmdts[count]);
	vdp1_cmdt_vtx_system_clip_coord_set(&_cmdts[count++], clip);
	vdp1_cmdt_local_coord_set(&_cmdts[count]);
	vdp1_cmdt_vtx_local_coord_set(&_cmdts[count++], origin);

	if (step->endless) {
		// Command code CH, which is none (ST-013-R3 6.1).
		_cmdts[count++].cmd_ctrl = 0x000C;
	}

	for (uint32_t n = 0; n < step->polygons; n++) {
		const int16_t x = (int16_t)((n % TEST_COLUMNS) * TEST_SIDE);
		const int16_t y = (int16_t)((n / TEST_COLUMNS) * TEST_SIDE);
		const int16_vec2_t points[] = {
			INT16_VEC2_INITIALIZER(x, y),
			INT16_VEC2_INITIALIZER(x + TEST_SIDE - 1, y),
			INT16_VEC2_INITIALIZER(x + TEST_SIDE - 1, y + TEST_SIDE - 1),
			INT16_VEC2_INITIALIZER(x, y + TEST_SIDE - 1)
		};
		vdp1_cmdt_t * const cmdt = &_cmdts[count];

		vdp1_cmdt_polygon_set(cmdt);
		vdp1_cmdt_draw_mode_set(cmdt, (vdp1_cmdt_draw_mode_t){ .raw = 0x0000 });
		vdp1_cmdt_color_set(cmdt, RGB1555(1, 31, n & 31, 8));
		vdp1_cmdt_vtx_set(cmdt, points);
		if (step->endless) {
			vdp1_cmdt_link_type_set(cmdt, VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN);
			vdp1_cmdt_link_set(cmdt, count);
		}
		count++;
	}

	vdp1_cmdt_end_set(&_cmdts[count++]);

	return count;
}

int
main(void)
{
	volatile uint32_t * const record = (volatile uint32_t *)TEST_RECORD;
	uint32_t frames = 0;

	record[0] = 0;

	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), RGB1555(1, 0, 0, 8));
	vdp1_env_default_set();
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

#if TEST_METER
	static const perf_meter_config_t config = {
		.output = TEST_METER_DBGIO ? PERF_METER_OUTPUT_DBGIO : PERF_METER_OUTPUT_PROGRAM
	};

	perf_meter_init(&config);
#elif !TEST_NONE
	vdp1_sync_time_init();
#endif

	for (uint32_t s = 0; s < STEPS; s++) {
		const step_t * const step = &_steps[s];
		const uint32_t count = _list_make(step);

		vdp1_sync_interval_set(step->interval);
		vdp1_sync_change_set((vdp1_sync_change_t)step->change);

		for (uint32_t f = 0; f < TEST_FRAMES; f++) {
			vdp1_sync_cmdt_put(_cmdts, count, 0);
			vdp1_sync_render();
			vdp1_sync();
			vdp2_sync();
			vdp1_sync_wait();
			vdp2_sync_wait();

			volatile uint32_t * const frame __unused = &record[2 + (TEST_WORDS * frames)];

#if !TEST_NONE
			vdp1_sync_time_t time;

			vdp1_sync_time_get(&time);
			frame[0] = time.ticks;
			frame[1] = (time.mark << 8) | time.clock_div;
			frame[2] = time.drawings;
#endif
#if TEST_METER
			perf_meter_update();

			perf_meter_frame_t meter;

			perf_meter_frame_get(&meter);
			frame[3] = meter.vdp1.ticks;
			frame[4] = (meter.vdp1.mark << 8) | meter.vdp1.clock_div;
#endif
#if !TEST_NONE
			vdp1_sync_time_get(&time);
			frame[5] = time.ticks;
			frame[6] = time.drawings;
#endif
			frames++;
		}
	}

	record[1] = frames;
	record[0] = TEST_DONE;

	while (true) {
	}
}
