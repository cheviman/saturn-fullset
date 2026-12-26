/**
 *    Name:         times.c
 *    Description:  The performance meter's test of its figures (#29): the steps of perf_meter_test.h, each a known
 *                  load on each SH-2 and for the VDP1. It leaves what the meter said of every frame in VDP2 VRAM,
 *                  and marks that the emulator prints with its own cycles, which sdk/tests/perf_meter.py compares.
 *                  Built with TEST_CONSOLE, the same steps go round with the meter shown, for a console.
 *    Version:      0.2.4
 *    Created:      30-11-2026
 *    Modified:     26-12-2026 (0.2.4: a mark in the sprite draw end's handler, and the control of the VDP1's time,
 *                  #1069);
 *                  26-12-2026 (0.2.3: the VDP1's change held for the commit, #1068);
 *                  24-12-2026 (0.2.2: a mark on each side of every wait, not of each pair, #555);
 *                  08-12-2026 (#29: TEST_CART_WAIT_OFF, the console control with CS0's external wait off)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <stdlib.h>
#include <string.h>

#include <mm/dram_cart_heap.h>
#include <mm/lwram.h>
#include <perf_meter.h>
#include <scroll_plane.h>
#include <sprite_vram.h>

#include "perf_meter_test.h"

#ifndef TEST_CONSOLE
#define TEST_CONSOLE		0
#endif
// The control where the load changes and the meter doesn't see it: every frame's record has the first one's times,
// and the memory's are read before the program takes any.
#ifndef TEST_CONTROL_STALE
#define TEST_CONTROL_STALE	0
#endif
// #29's console control: the cartridge read with CS0's external wait off, as 904837ad's dram_cart_init left it.
#ifndef TEST_CART_WAIT_OFF
#define TEST_CART_WAIT_OFF	0
#endif
// #1068: the change held for the VDP2's commit, with Janus's handler in the sprite draw end's place, over the meter's.
#ifndef TEST_CHANGE_COMMIT
#define TEST_CHANGE_COMMIT	0
#endif

// #1069's control: the VDP1's times TEST_VDP1_OFF_TICKS over what the meter says.
#ifndef TEST_CONTROL_VDP1
#define TEST_CONTROL_VDP1	0
#endif

// Each step's frames on a console, about 10 seconds at two fields a frame.
#define CONSOLE_FRAMES		300
// The row with the step's name on a console, under the meter's, as dbgio's escapes count it.
#define CONSOLE_ROW		(TEST_SCREEN_ROW + PERF_METER_ROWS + 3)

#define RECORD			((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + TEST_RECORD_OFFSET))

// The slave's SCI, as sdk/tests/sci sets it (SH7604 hardware manual, section 13): asynchronous, 8 bits, no parity,
// one stop bit, at BRR 0: 128 cycles a bit (13.2.8), as sdk/tests/sci works it out. A
// character takes 1280, and two marks have to be further apart.
#define SCI_SMR			0x00
#define SCI_BRR			0x00
#define SCR_TE			0x20
#define SSR_TDRE		0x80
// More than a character's time, which is more than the bit's the SCI needs before TE is set (13.3.2, figure 13.4).
#define SCI_WAIT_ITERATIONS	400

// The invalid command of the CUT list (the codes go up to BH: ST-013-R3, Table 6.1).
#define CMD_INVALID		0x000C
#define POLYGON_SIDE		16
#define POLYGON_COLUMNS		20
#define SCREEN_LAST_X		319
#define SCREEN_LAST_Y		223

// frt_perf's loop (loops.sx): at least one iteration.
void frt_perf_loop_nops(uint32_t iterations);

// Janus's own call, which libmeter's times (janus_vdp_sync.h), to measure what that adds.
void __janus_vdp2_sync_wait(void);

typedef enum list {
	LIST_NOTHING,
	LIST_END,
	LIST_FEW,
	LIST_MANY,
	LIST_CUT,
	LIST_COUNT
} list_t;

typedef enum slave {
	SLAVE_NONE,
	SLAVE_MARKED,
	SLAVE_IDLE,
	SLAVE_JOB
} slave_t;

typedef struct step {
	const char *name;
	int8_t interval;
	list_t list;
	uint32_t before;
	uint32_t after;
	slave_t slave;
	uint32_t iterations;
	bool shown;
	uint32_t frames;
} step_t;

#define STEP(name, interval, list, before, after, slave, iterations, shown, frames) \
	{ #name, interval, LIST_##list, before, after, SLAVE_##slave, iterations, shown, frames },
static const step_t _steps[] = { TEST_STEPS(STEP) };
#define STEPS			(sizeof(_steps) / sizeof(_steps[0]))

static vdp1_cmdt_t _cmdts[TEST_TABLES_MAX] __aligned(32);
static uint16_t _cmdts_count;

static uint32_t _frame;
static uint32_t _torn;
#if !TEST_CONSOLE
static perf_meter_frame_t _frames[TEST_FRAMES_MAX];
static perf_meter_memory_t _memory[PERF_METER_ZONE_COUNT];
#endif

static volatile uint32_t _slave_iterations __uncached;
static volatile uint32_t _slave_done __uncached;

static scu_ic_ihr_t _janus_vblank_in;
static scu_ic_ihr_t _janus_vblank_out;

static inline void __always_inline
_mark(uint32_t kind, uint32_t number)
{
	MEMORY_WRITE(32, SCU(T0C), (kind << TEST_MARK_SHIFT) | number);
}

// The reads of FRC that go back (TEST_TORN_READS).
static uint32_t
_torn_count(void)
{
	const uint8_t sr_mask = cpu_intc_mask_get();
	uint32_t torn = 0;

	cpu_intc_mask_set(15);

	uint16_t last = cpu_frt_count_get();

	for (uint32_t i = 0; i < TEST_TORN_READS; i++) {
		const uint16_t now = cpu_frt_count_get();

		if ((int16_t)(now - last) < 0) {
			torn++;
		}
		last = now;
	}

	cpu_intc_mask_set(sr_mask);

	return torn;
}

// Set before perf_meter_init, so the meter's handlers call these, and the marks are just outside Janus's.
static void
_vblank_in(void)
{
	_mark(TEST_MARK_IRQ_IN, 0);
	_janus_vblank_in();
	_mark(TEST_MARK_IRQ_OUT, 0);
}

static void
_vblank_out(void)
{
	_mark(TEST_MARK_IRQ_IN, 0);
	_janus_vblank_out();
	_mark(TEST_MARK_IRQ_OUT, 0);
}

// The program's own, which the meter's calls after it has read the count (#1069).
static void
_draw_end(void)
{
	_mark(TEST_MARK_DRAW_END, TEST_DRAW_END_NUMBER);
}

static void
_sci_send(uint8_t character)
{
	MEMORY_WRITE(8, CPU(TDR), character);
	MEMORY_WRITE(8, CPU(SSR), MEMORY_READ(8, CPU(SSR)) & ~SSR_TDRE);
}

static void
_slave_sci_entry(void)
{
	MEMORY_WRITE(8, CPU(SCR), 0);
	MEMORY_WRITE(8, CPU(SMR), SCI_SMR);
	MEMORY_WRITE(8, CPU(BRR), SCI_BRR);
	frt_perf_loop_nops(SCI_WAIT_ITERATIONS);
	MEMORY_WRITE(8, CPU(SCR), SCR_TE);

	_slave_done = 1;
}

static void
_slave_load(void)
{
	_sci_send(TEST_SCI_BEGIN);
	frt_perf_loop_nops(_slave_iterations);
	_sci_send(TEST_SCI_END);
}

static void
_slave_cost_entry(void)
{
	_sci_send(TEST_SCI_COST);
	frt_perf_loop_nops(SCI_WAIT_ITERATIONS);
	_sci_send(TEST_SCI_COST);
	frt_perf_loop_nops(SCI_WAIT_ITERATIONS);
	perf_meter_slave_begin();
	perf_meter_slave_end();
	_sci_send(TEST_SCI_COST);

	_slave_done = 1;
}

static void
_slave_marked_entry(void)
{
	perf_meter_slave_begin();
	_slave_load();
	perf_meter_slave_end();

	_slave_done = 1;
}

static void
_slave_job(void *arg __unused)
{
	_slave_load();
}

static void
_slave_start(const step_t *step)
{
	static const cpu_job_t job = {
		.run = _slave_job,
		.where = CPU_JOB_SLAVE
	};

	_slave_iterations = step->iterations;

	if (step->slave == SLAVE_MARKED) {
		_slave_done = 0;
		cpu_dual_slave_notify();
	} else if (step->slave == SLAVE_JOB) {
		(void)cpu_jobs_post(&job);
	}
}

static void
_slave_join(const step_t *step)
{
	if (step->slave == SLAVE_MARKED) {
		while (_slave_done == 0) {
		}
	} else if (step->slave == SLAVE_JOB) {
		cpu_jobs_wait();
	}
}

static void
_polygon_make(vdp1_cmdt_t *cmdt, uint32_t n)
{
	const int16_t x = (int16_t)((n % POLYGON_COLUMNS) * POLYGON_SIDE);
	const int16_t y = (int16_t)(((n / POLYGON_COLUMNS) * POLYGON_SIDE) % (SCREEN_LAST_Y + 1 - POLYGON_SIDE));
	const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(x, y),
		INT16_VEC2_INITIALIZER(x + POLYGON_SIDE - 1, y),
		INT16_VEC2_INITIALIZER(x + POLYGON_SIDE - 1, y + POLYGON_SIDE - 1),
		INT16_VEC2_INITIALIZER(x, y + POLYGON_SIDE - 1)
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };

	vdp1_cmdt_polygon_set(cmdt);
	vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
	vdp1_cmdt_color_set(cmdt, RGB1555(1, 31, n & 31, 8));
	vdp1_cmdt_vtx_set(cmdt, points);
}

static void
_list_make(list_t list)
{
	uint32_t polygons = 0;

	(void)memset(_cmdts, 0, sizeof(_cmdts));
	_cmdts_count = 0;

	switch (list) {
	case LIST_NOTHING:
		return;
	case LIST_FEW:
		polygons = TEST_FEW;
		break;
	case LIST_MANY:
		polygons = TEST_MANY;
		break;
	default:
		break;
	}

	if (list != LIST_END) {
		const vdp1_env_coords_t coords = {
			.system_clip = INT16_VEC2_INITIALIZER(SCREEN_LAST_X, SCREEN_LAST_Y),
			.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
			.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_LAST_X, SCREEN_LAST_Y),
			.local = INT16_VEC2_INITIALIZER(0, 0)
		};

		vdp1_env_preamble_populate(&_cmdts[0], &coords);
		_cmdts_count = 3;
	}

	if (list == LIST_CUT) {
		_cmdts[_cmdts_count].cmd_ctrl = CMD_INVALID;
		_cmdts_count++;

		vdp1_cmdt_t * const loop = &_cmdts[_cmdts_count];

		_polygon_make(loop, 0);
		vdp1_cmdt_link_type_set(loop, VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN);
		vdp1_cmdt_link_set(loop, _cmdts_count);
		_cmdts_count++;
	}

	for (uint32_t n = 0; n < polygons; n++) {
		_polygon_make(&_cmdts[_cmdts_count], n);
		_cmdts_count++;
	}

	vdp1_cmdt_end_set(&_cmdts[_cmdts_count]);
	_cmdts_count++;
}

static void
_load(uint32_t iterations)
{
	if (iterations != 0) {
		frt_perf_loop_nops(iterations);
	}
}

// Between the two calls of a wait the master is in the program, and the interrupts it takes there are the program's
// time for the meter: marked, they are for the reference too (#555: the list's DMA end interrupt, some 500 cycles, is
// taken there or in the second call by how long the DMA is).
static inline void __always_inline
_wait_between(void)
{
	_mark(TEST_MARK_WAIT_OUT, 0);
	_mark(TEST_MARK_WAIT_IN, 0);
}

static void
_step_frame(const step_t *step)
{
	_slave_start(step);
	_load(step->before);

	_mark(TEST_MARK_WAIT_IN, 0);
	vdp1_sync_cmdt_put(_cmdts, _cmdts_count, 0);
	_wait_between();
	vdp1_sync_put_wait();
	_mark(TEST_MARK_WAIT_OUT, 0);
	vdp1_sync_render();
	vdp1_sync();

	_load(step->after);
	_slave_join(step);

	vdp2_sync();
	_mark(TEST_MARK_WAIT_IN, 0);
	vdp1_sync_wait();
	_wait_between();
	vdp2_sync_wait();
	_mark(TEST_MARK_WAIT_OUT, 0);

#if TEST_CONSOLE
	input_update();
#endif

	_mark(TEST_MARK_UPDATE_IN, _frame & 0x7F);
	perf_meter_update();
	_mark(TEST_MARK_UPDATE_OUT, 0);

#if !TEST_CONSOLE
	perf_meter_frame_get(&_frames[_frame]);
	if (TEST_CONTROL_STALE) {
		_frames[_frame] = _frames[0];
	}
	if (TEST_CONTROL_VDP1) {
		_frames[_frame].vdp1.ticks += TEST_VDP1_OFF_TICKS;
	}
	_frame++;
#endif
}

static void
_step_run(const step_t *step)
{
	static slave_t slave = SLAVE_NONE;

	_list_make(step->list);
	vdp1_sync_interval_set(step->interval);

	if (slave != step->slave) {
		if (step->slave == SLAVE_MARKED) {
			cpu_dual_slave_set(_slave_marked_entry);
		} else if (step->slave == SLAVE_JOB) {
			// Again in the last step, so the meter has to find its counters off.
			cpu_jobs_init();
		}
		slave = step->slave;
	}

#if TEST_CONSOLE
	char row[PERF_METER_COLUMNS];

	(void)memset(row, ' ', sizeof(row));
	(void)memcpy(row, step->name, strlen(step->name));
	row[sizeof(row) - 1] = '\0';
	dbgio_printf("\x1b[%u;3H%s", (unsigned int)CONSOLE_ROW, row);
	dbgio_printf("\x1b[%u;3Hloops %5lu + %5lu, slave %5lu", (unsigned int)(CONSOLE_ROW + 1),
	    (unsigned long)step->before, (unsigned long)step->after, (unsigned long)step->iterations);
	dbgio_printf("\x1b[%u;3HFRC reads that go back %5lu", (unsigned int)(CONSOLE_ROW + 2), (unsigned long)_torn);
#else
	perf_meter_shown_set(step->shown);
#endif

	const uint32_t frames = TEST_CONSOLE ? CONSOLE_FRAMES : step->frames;

	for (uint32_t f = 0; f < frames; f++) {
		_step_frame(step);
	}
}

#if !TEST_CONSOLE
static void
_memory_read(void)
{
	for (uint32_t zone = 0; zone < PERF_METER_ZONE_COUNT; zone++) {
		perf_meter_memory_get((perf_meter_zone_t)zone, &_memory[zone]);
	}
}

// A statement between a cost's two marks, with the interrupts masked.
#define COST(number, statement)	do {				\
	for (uint32_t r = 0; r < TEST_COST_REPEATS; r++) {	\
		_mark(TEST_MARK_COST, number);			\
		statement;					\
		_mark(TEST_MARK_COST, (number) + TEST_COST_END); \
	}							\
} while (false)

static void
_costs_run(void)
{
	// Volatile, so that the calls aren't left out with their results.
	volatile perf_meter_frame_t frame;
	volatile uint32_t us;
	perf_meter_memory_t memory;

	// Nothing is waited for: the last step's waits are over.
	const uint8_t sr_mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	COST(TEST_COST_EMPTY, );
	COST(TEST_COST_LOOP, frt_perf_loop_nops(TEST_COST_LOOP_ITERATIONS));
	COST(TEST_COST_COUNT_GET, (void)cpu_perf_count_get());
	COST(TEST_COST_WAIT_PAIR, perf_meter_wait_begin(); perf_meter_wait_end());
	COST(TEST_COST_FRAME_GET, perf_meter_frame_get((perf_meter_frame_t *)&frame));
	COST(TEST_COST_US_GET, us = perf_meter_us_get((const perf_meter_time_t *)&frame.total));
	COST(TEST_COST_HWRAM, perf_meter_memory_get(PERF_METER_ZONE_HWRAM, &memory));
	COST(TEST_COST_LWRAM, perf_meter_memory_get(PERF_METER_ZONE_LWRAM, &memory));
	COST(TEST_COST_VDP1_VRAM, perf_meter_memory_get(PERF_METER_ZONE_VDP1_VRAM, &memory));
	COST(TEST_COST_SYNC_WAIT, vdp2_sync_wait());
	COST(TEST_COST_SYNC_WAIT_REAL, __janus_vdp2_sync_wait());
	COST(TEST_COST_SHOWN_PAIR, perf_meter_shown_set(false); perf_meter_shown_set(true));

	(void)us;

	cpu_intc_mask_set(sr_mask);

	// The second time, with the code in the slave's cache.
	for (uint32_t r = 0; r < 2; r++) {
		_slave_done = 0;
		cpu_dual_slave_set(_slave_cost_entry);
		cpu_dual_slave_notify();
		while (_slave_done == 0) {
		}
	}
}

static void
_time_write(volatile uint32_t *record, const perf_meter_time_t *time)
{
	record[0] = time->ticks;
	record[1] = ((uint32_t)time->mark << 8) | time->clock_div;
}

static void
_record_write(void)
{
	for (uint32_t zone = 0; zone < PERF_METER_ZONE_COUNT; zone++) {
		volatile uint32_t * const record = &RECORD[TEST_W_ZONES + (TEST_ZONE_WORDS * zone)];

		record[0] = _memory[zone].size;
		record[1] = _memory[zone].used;
		record[2] = _memory[zone].free;
		record[3] = (_memory[zone].present ? 2 : 0) + (_memory[zone].known ? 1 : 0);
	}
	for (uint32_t f = 0; f < _frame; f++) {
		volatile uint32_t * const record = &RECORD[TEST_W_TIMES + (TEST_FRAME_WORDS * f)];
		const perf_meter_frame_t * const frame = &_frames[f];
		const perf_meter_time_t * const times[TEST_TIMES] = {
			&frame->total, &frame->work, &frame->sync, &frame->wait, &frame->meter, &frame->slave, &frame->vdp1
		};

		for (uint32_t t = 0; t < TEST_TIMES; t++) {
			_time_write(&record[2 * t], times[t]);
		}
		record[2 * TEST_TIMES] = frame->fields;
	}
	RECORD[TEST_W_FRAMES] = _frame;
	RECORD[TEST_W_TORN] = _torn;
	RECORD[TEST_W_DONE] = TEST_DONE;
}
#endif

// Not an assert: a program's Release build has none.
static void
_check(bool ok)
{
	if (!ok) {
		abort();
	}
}

// #388: NBG0's bit map, left at 0, and its palette, whose colours nothing shows.
static const uint16_t _palette[16];
static const plane_t _bitmap = {
	.screen = VDP2_SCRN_NBG0,
	.colours = PLANE_BANKS_COLOURS_16,
	.bitmap = true,
	.picture = NULL,
	.picture_width = TEST_BITMAP_WIDTH,
	.picture_height = TEST_BITMAP_HEIGHT,
	.palettes = _palette,
	.palette_count = 1,
	.priority = 1,
	.pn_bank = PLANE_BANKS_ANY,
	.cg_bank = TEST_BITMAP_BANK
};
static plane_layer_t _layer;
// The owner of the program's own ranges (vdp2/usage.h).
static const uint8_t _own;

static void
_vdp2_take(void)
{
	plane_layer_set(&_layer, &_bitmap, 1, &PLANE_LAYER_CONFIG_DEFAULT);
	_check(plane_layer_usage_add(&_layer));
	_check(vdp2_usage_add(&_own, VDP2_USAGE_VRAM, TEST_RECORD_OFFSET, 4 * TEST_RECORD_WORDS));
	_check(vdp2_usage_add(&_own, VDP2_USAGE_VRAM, TEST_BACK_OFFSET, TEST_BACK_BYTES));
	_check(vdp2_usage_add(&_own, VDP2_USAGE_VRAM, TEST_VDP2_OWN_OFFSET, TEST_VDP2_OWN));
	_check(vdp2_usage_add(&_own, VDP2_USAGE_CRAM, TEST_CRAM_OWN_OFFSET, TEST_CRAM_OWN));
}

// #388: the driver, and 8-bit samples until nothing is free, which is what tells a full sound RAM from one with no
// driver. The samples are high work RAM's first bytes: what they sound like doesn't matter.
static void
_sound_fill(void)
{
	scsp_sound_sample_t sample;

	scsp_sound_init();
	_check(scsp_sound_loaded());
	for (uint32_t left = scsp_sound_free_get(); left != 0; left = scsp_sound_free_get()) {
		const uint32_t length = (left < SCSP_SOUND_SAMPLES_MAX) ? left : SCSP_SOUND_SAMPLES_MAX;

		_check(scsp_sound_sample_load(&sample, (const void *)HWRAM(0), length, true) == SCSP_SOUND_OK);
	}
}

static void
_memory_take(void)
{
	void * const a = malloc(TEST_HEAP_A);
	void * const hole = malloc(TEST_HEAP_HOLE);
	void * const b = malloc(TEST_HEAP_B);

	_check((a != NULL) && (hole != NULL) && (b != NULL));
	free(hole);
	_check(lwram_malloc(TEST_LWRAM) != NULL);

	vdp1_vram_partitions_set(TEST_VDP1_CMDTS, TEST_VDP1_TEXTURES, TEST_VDP1_GOURAUDS, TEST_VDP1_CLUTS);
	_check(sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT) == 0);
	_check(sprite_vram_alloc(SPRITE_VRAM_CHAR, TEST_VDP1_CHARS, NULL) != NULL);
	for (uint32_t i = 0; i < TEST_VDP1_LUTS; i++) {
		_check(sprite_vram_alloc(SPRITE_VRAM_LUT, SPRITE_VRAM_LUT_SIZE, NULL) != NULL);
	}
	for (uint32_t i = 0; i < TEST_VDP1_TABLES; i++) {
		_check(sprite_vram_alloc(SPRITE_VRAM_GOURAUD, SPRITE_VRAM_GOURAUD_SIZE, NULL) != NULL);
	}

	_vdp2_take();
	_sound_fill();
	// With no RAM cartridge in the slot this takes nothing and the meter shows none; perf_meter.py runs it with
	// the one its --cart names (#388).
	dram_cart_init();
#if TEST_CART_WAIT_OFF
	MEMORY_WRITE(32, SCU(ASR0), TEST_CART_ASR0_WAIT_OFF);
#endif
	if (dram_cart_size_get() != 0) {
		_check(dram_cart_malloc(TEST_CART) != NULL);
	}
}

void
main(void)
{
	const perf_meter_config_t config = {
		.buttons = TEST_CONSOLE ? INPUT_START : 0,
		.shown = TEST_CONSOLE,
		.row = TEST_SCREEN_ROW
	};

#if TEST_CONSOLE
	input_init();
#endif

	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), RGB1555(1, 0, 0, 8));
	vdp1_env_default_set();
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	_janus_vblank_in = scu_ic_ihr_get(SCU_IC_INTERRUPT_VBLANK_IN);
	_janus_vblank_out = scu_ic_ihr_get(SCU_IC_INTERRUPT_VBLANK_OUT);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_IN, _vblank_in);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_OUT, _vblank_out);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_SPRITE_END, _draw_end);

	_torn = _torn_count();

	// Some fields with Janus's handlers alone: how long their interrupts take to come, without the meter.
	for (uint32_t i = 0; i < TEST_FIELDS_BEFORE; i++) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	_mark(TEST_MARK_COST, TEST_COST_INIT);
	perf_meter_init(&config);
	_mark(TEST_MARK_COST, TEST_COST_INIT + TEST_COST_END);
#if TEST_CHANGE_COMMIT
	vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT);
#endif

	_slave_done = 0;
	cpu_dual_slave_set(_slave_sci_entry);
	cpu_dual_slave_notify();
	while (_slave_done == 0) {
	}

#if !TEST_CONSOLE
	if (TEST_CONTROL_STALE) {
		_memory_read();
	}
#endif
	_memory_take();

	_mark(TEST_MARK_UPDATE_IN, 0x7F);
	perf_meter_update();
	_mark(TEST_MARK_UPDATE_OUT, 0);

	do {
		for (uint32_t s = 0; s < STEPS; s++) {
			_step_run(&_steps[s]);
		}
	} while (TEST_CONSOLE);

#if !TEST_CONSOLE
	if (!TEST_CONTROL_STALE) {
		_memory_read();
	}
	_costs_run();
	_record_write();

	while (true) {
	}
#endif
}
