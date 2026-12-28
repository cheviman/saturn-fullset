/**
 *    Name:         perf_meter.c
 *    Description:  The on-screen performance meter (#29): perf_meter.h says what it counts and what it needs.
 *    Version:      0.2.4
 *    Created:      30-11-2026
 *    Modified:     28-12-2026 (0.2.4: vdp1_sync_cmdt_unread_put is a wait, as the puts, #1106);
 *                  26-12-2026 (0.2.3: the VDP1's time with the change held for the commit, #1068);
 *                  25-12-2026 (0.2.2: LATE_TICKS by the FRT's divisor, #1055);
 *                  24-12-2026 (0.2.1: a memory row walks its own heap alone, #605);
 *                  24-12-2026 (0.2.0: vdp1_sync_draw_wait is a wait, #890);
 *                  03-12-2026 (#29: a frame of more than 999 fields shows ">999")
 *    Author:       Sebastian Toyos
 *
 *    It measures with what Janus has: the FRT counters (cpu/perf.h, #114), the job system's (cpu/job.h, #49), the
 *    heaps' walk (mm/mm_stats.h), sprite_vram's blocks (#121), the sound driver's (scsp/sound.h) and dbgio's text
 *    beside the program's planes (#345).
 */

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include <cpu/cache.h>
#include <cpu/dual.h>
#include <cpu/intc.h>
#include <cpu/job.h>
#include <cpu/map.h>
#include <cpu/perf.h>

#include <dbgio.h>
#include <dram-cart.h>
#include <mm/mm_stats.h>
#include <scsp.h>
#include <scsp/sound.h>
#include <scu/dma.h>
#include <scu/ic.h>
#include <scu/map.h>
#include <vdp.h>

#include "../liblayer2d/sprite_vram.h"

#include "janus_vdp_sync.h"
#include "perf_meter.h"

// What only some programs use: a weak reference links none of it, and is NULL in a program without it.
extern __typeof__(cpu_jobs_started) cpu_jobs_started __weak;
extern __typeof__(cpu_jobs_perf_set) cpu_jobs_perf_set __weak;
extern __typeof__(cpu_jobs_perf_enabled) cpu_jobs_perf_enabled __weak;
extern __typeof__(cpu_jobs_perf_get) cpu_jobs_perf_get __weak;
extern __typeof__(cpu_jobs_count_get) cpu_jobs_count_get __weak;
extern __typeof__(dram_cart_size_get) dram_cart_size_get __weak;
extern __typeof__(input_count) input_count __weak;
extern __typeof__(input_get) input_get __weak;
extern __typeof__(scsp_sound_free_get) scsp_sound_free_get __weak;
extern __typeof__(scsp_sound_loaded) scsp_sound_loaded __weak;
extern __typeof__(sprite_vram_free_get) sprite_vram_free_get __weak;

// The counter everything on the master is measured with. sdk/tests/perf_meter's control builds this file with
// another one, and its check has to find it.
#ifndef PERF_METER_COUNT
#define PERF_METER_COUNT	cpu_perf_count_get
#endif

// Whether hiding the text gives the program its colours back. The control sets it to 0.
#ifndef PERF_METER_COLOURS_RESTORE
#define PERF_METER_COLOURS_RESTORE	1
#endif

// TCR's CKS1-0 (11.2.6, p. 302). 3 counts an external clock, which has no time.
#define TCR_CKS_MASK		0x03
#define TCR_CKS_EXTERNAL	0x03

// The master's mask at which no interrupt comes (5.1, p. 79).
#define MASK_ALL		15

// A sprite draw end interrupt taken less than this after one of Janus's handlers returned was waiting for it. The
// return goes through the BIOS's exit of one interrupt and its entry to the other, some tens of instructions. These
// are 512 cycles, in ticks at phi/8: another divisor makes them fewer (#1055). A drawing that really ends in them is
// also marked '<', with its time right.
#define LATE_TICKS		64

// The SCU DMA level dbgio_flush copies its page with (kernel/dbgio/devices/vdp2.inc). Janus's commit of the VDP2's
// registers uses it in the same handler, before, and waits for it.
#define DBGIO_DMA_LEVEL		2

// dbgio's colours with its default parameters: DEFAULT_NBGX_PAL (kernel/dbgio/devices/vdp2.c), the font's palette.
//? dbgio has no macro for them, and colour RAM's modes 0 and 2 look for them somewhere else (#355).
#define DBGIO_CRAM		VDP2_CRAM_MODE_0_OFFSET(0, 127, 0)
#define DBGIO_COLOURS		16

// The text's columns, and the widths of its numbers.
#define COLUMN_FIRST		11
#define COLUMN_SECOND_LABEL	20
#define COLUMN_SECOND		25
#define COLUMN_UNIT		21
#define COLUMN_FIELDS		24
#define COLUMN_FIELDS_LABEL	28
#define FIELDS_WIDTH		3
// The most the field's digits hold: a longer frame shows ">999", its '>' in the column before them, as a time that is
// at least the one shown does.
#define FIELDS_MAX		999
// A mark and the digits.
#define TIME_WIDTH		9
#define BYTES_WIDTH		9
#define NUMBER_MAX		99999999UL
#define NUMBER_BASE		10
// dbgio's text starts at this column of the screen (from 1, as its escapes count), away from a television's edge.
#define SCREEN_COLUMN		3
// ESC [ row ; column H, with three digits each.
#define ESCAPE_SIZE		16

static_assert(PERF_METER_PERIOD > PERF_METER_ROWS);
static_assert((COLUMN_SECOND + TIME_WIDTH) == PERF_METER_COLUMNS);

// What the master is doing.
typedef enum part {
	PART_WORK,
	PART_SYNC,
	PART_WAIT,
	PART_METER,
	PART_COUNT
} part_t;

// The parts' ticks since the last update. Written by the program and by the handlers, always at MASK_ALL.
static volatile struct {
	uint32_t ticks[PART_COUNT];
	// The count when the master went into part.
	uint32_t last;
	part_t part;
	uint32_t fields;
} _time;

static volatile struct {
	// A drawing started, and neither its end nor the change that cuts it has been seen.
	bool drawing;
	// The change of frame buffers started it (PTMR 10B), and the next one starts it again.
	bool automatic;
	uint32_t start;
	// The last VBLANK-IN in which it wasn't over.
	uint32_t seen;
	// The last drawing's time, until an update takes it.
	bool fresh;
	uint32_t ticks;
	perf_meter_mark_t mark;
} _vdp1;

static struct {
	bool started;
	perf_meter_config_t config;
	uint8_t clock_div;
	// The handlers it calls: Janus's, and the program's for the draw end, or NULL.
	scu_ic_ihr_t vblank_in;
	scu_ic_ihr_t vblank_out;
	scu_ic_ihr_t sprite_end;
	perf_meter_frame_t frame;
	// The frame in the text, and the update in PERF_METER_PERIOD.
	perf_meter_frame_t shot;
	uint32_t phase;
} _meter;

// When the last of Janus's handlers returned.
static volatile uint32_t _handler_exit;

// perf_meter_slave_begin and _end: the time, and how many of each. Only the slave writes them.
static cpu_perf_t _slave_perf;
static volatile struct {
	uint32_t begins;
	uint32_t ends;
} _slave __uncached;

// What the last update had read of them, and of the job system.
static struct {
	uint32_t begins;
	uint32_t ends;
	uint32_t ticks;
	uint32_t jobs;
	uint32_t jobs_ticks;
} _slave_read;

static char _rows[PERF_METER_ROWS][PERF_METER_COLUMNS + 1];

// The text on the VDP2. The program sets shown, text and colours, and VBLANK-IN's handler does what they ask.
static volatile struct {
	bool shown;
	// A whole text is in dbgio's page, to copy.
	bool text;
	// Whether colour RAM has dbgio's colours.
	bool colours;
} _screen;
static uint16_t _colours_text[DBGIO_COLOURS];
static uint16_t _colours_program[DBGIO_COLOURS];

static const char * const _zone_names[PERF_METER_ZONE_COUNT] = {
	[PERF_METER_ZONE_HWRAM]     = "WRAM-H",
	[PERF_METER_ZONE_LWRAM]     = "WRAM-L",
	[PERF_METER_ZONE_VDP1_VRAM] = "VDP1",
	[PERF_METER_ZONE_VDP2_VRAM] = "VDP2",
	[PERF_METER_ZONE_CRAM]      = "COLOUR",
	[PERF_METER_ZONE_SOUND_RAM] = "SOUND",
	[PERF_METER_ZONE_CART]      = "CART"
};

static inline uint8_t __always_inline
_mask_all(void)
{
	const uint8_t sr_mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	return sr_mask;
}

// Gives the ticks since the last call to the part the master was in, and puts it in another one. Returns the part
// it was in, and in at, if not NULL, the count of the change.
static part_t
_part_set(part_t part, uint32_t *at)
{
	const uint8_t sr_mask = _mask_all();
	const uint32_t now = PERF_METER_COUNT();
	const part_t from = _time.part;

	_time.ticks[from] += now - _time.last;
	_time.last = now;
	_time.part = part;

	cpu_intc_mask_set(sr_mask);

	if (at != NULL) {
		*at = now;
	}

	return from;
}

// Calls what may start the master's count again from 0 wraps (cpu_perf_init, or cpu_jobs_perf_set, which calls it
// when the master's wraps aren't counted), and moves the counts kept by as much. What the call takes isn't counted.
static void
_count_restart(void (*restart)(void))
{
	const uint8_t sr_mask = _mask_all();
	const uint32_t before = PERF_METER_COUNT();

	restart();

	const uint32_t moved = PERF_METER_COUNT() - before;

	_time.last += moved;
	_vdp1.start += moved;
	_vdp1.seen += moved;
	_handler_exit += moved;

	cpu_intc_mask_set(sr_mask);
}

static void
_jobs_perf_on(void)
{
	cpu_jobs_perf_set(true);
}

// The drawing's end and its start, both at MASK_ALL.
static void
_drawing_end(uint32_t at, perf_meter_mark_t mark)
{
	_vdp1.ticks = at - _vdp1.start;
	_vdp1.mark = mark;
	_vdp1.fresh = true;
	_vdp1.drawing = false;
}

static void
_drawing_start(uint32_t at, bool automatic)
{
	if (_vdp1.drawing) {
		_drawing_end(_vdp1.seen, PERF_METER_AT_LEAST);
	}
	_vdp1.drawing = true;
	_vdp1.automatic = automatic;
	_vdp1.start = at;
	_vdp1.seen = at;
}

// What VBLANK-IN's handler writes, after Janus's and timed as the meter's own.
static void
_screen_write(void)
{
	if (_screen.shown != _screen.colours) {
		volatile uint16_t * const cram = (volatile uint16_t *)DBGIO_CRAM;

		for (uint32_t i = 0; i < DBGIO_COLOURS; i++) {
			if (_screen.shown) {
				_colours_program[i] = cram[i];
				cram[i] = _colours_text[i];
			} else if (PERF_METER_COLOURS_RESTORE && (cram[i] == _colours_text[i])) {
				cram[i] = _colours_program[i];
			}
		}
		_screen.colours = _screen.shown;
	}

	if (_screen.text) {
		dbgio_flush();
		// The copy takes the bus from the master, so it is waited for here, where it is counted.
		scu_dma_transfer_wait(DBGIO_DMA_LEVEL);
		_screen.text = false;
	}
}

static void
_vblank_in(void)
{
	uint32_t now;
	const part_t from = _part_set(PART_SYNC, &now);

	_time.fields++;
	if (_vdp1.drawing) {
		if (vdp1_transfer_status_get().cef) {
			// In one of Janus's handlers, the draw end interrupt could have been waiting for a while.
			_drawing_end(now, (from == PART_SYNC) ? PERF_METER_AT_MOST : PERF_METER_EXACT);
		} else if (from != PART_SYNC) {
			// VBLANK-OUT's handler, when this one comes inside it (#357), could be waiting after the change
			// that cut the drawing, which stopped then.
			_vdp1.seen = now;
		}
	}

	_meter.vblank_in();

	if (_screen.text || (_screen.shown != _screen.colours)) {
		(void)_part_set(PART_METER, NULL);
		_screen_write();
	}

	(void)_part_set(from, &now);
	_handler_exit = now;
}

static void
_vblank_out(void)
{
	uint32_t now;
	const part_t from = _part_set(PART_SYNC, &now);

	// MODR's PTM1, PTMR's bit 1 (ST-013-R3 4.9): PTMR itself can't be read.
	if (vdp1_mode_status_get().ptm1) {
		const uint8_t sr_mask = _mask_all();

		_drawing_start(now, true);

		cpu_intc_mask_set(sr_mask);
	}

	_meter.vblank_out();

	// Janus's handler forgets the list once its frame buffers have changed. A drawing of it with no end was cut.
	const uint8_t sr_mask = _mask_all();

	if (_vdp1.drawing && !_vdp1.automatic && !__janus_vdp1_list_started()) {
		_drawing_end(_vdp1.seen, PERF_METER_AT_LEAST);
	}

	cpu_intc_mask_set(sr_mask);

	(void)_part_set(from, &now);
	_handler_exit = now;
}

static void
_sprite_end(void)
{
	uint32_t now;
	const part_t from = _part_set(PART_METER, &now);
	const uint8_t sr_mask = _mask_all();

	if (_vdp1.drawing) {
		const uint32_t late_ticks = LATE_TICKS >> (2 * _meter.clock_div);
		const bool late = ((now - _handler_exit) < late_ticks) && ((int32_t)(_handler_exit - _vdp1.start) > 0);

		_drawing_end(now, late ? PERF_METER_AT_MOST : PERF_METER_EXACT);
	}

	cpu_intc_mask_set(sr_mask);

	// The program's handler isn't the meter's time.
	(void)_part_set(from, NULL);

	if (_meter.sprite_end != NULL) {
		_meter.sprite_end();
	}
}

// The calls the meter times, around Janus's (janus_vdp_sync.c). They only call them before perf_meter_init.
static part_t
_wait_begin(void)
{
	return _meter.started ? _part_set(PART_WAIT, NULL) : PART_WORK;
}

static void
_wait_end(part_t from)
{
	if (_meter.started) {
		(void)_part_set(from, NULL);
	}
}

void
vdp1_sync_wait(void)
{
	const part_t from = _wait_begin();

	__janus_vdp1_sync_wait();
	_wait_end(from);
}

bool
vdp1_sync_draw_wait(uint16_t count)
{
	const part_t from = _wait_begin();
	const bool idle = __janus_vdp1_sync_draw_wait(count);

	_wait_end(from);

	return idle;
}

void
vdp1_sync_put_wait(void)
{
	const part_t from = _wait_begin();

	__janus_vdp1_sync_put_wait();
	_wait_end(from);
}

void
vdp2_sync_wait(void)
{
	const part_t from = _wait_begin();

	__janus_vdp2_sync_wait();
	_wait_end(from);
}

void
vdp1_sync_interval_set(int8_t interval)
{
	// A negative one waits for the next VBLANK-IN and for line 0.
	const part_t from = _wait_begin();

	__janus_vdp1_sync_interval_set(interval);
	_wait_end(from);
}

void
vdp1_sync_render(void)
{
	// Janus's waits for the list to be in VDP1 VRAM. Here that is done before, so nothing is left between the
	// count and the write of PTMR but its first lines, at MASK_ALL so that no handler comes between them.
	vdp1_sync_put_wait();

	const uint8_t sr_mask = _mask_all();

	if (_meter.started && __janus_vdp1_list_ready()) {
		_drawing_start(PERF_METER_COUNT(), false);
	}
	__janus_vdp1_sync_render();

	cpu_intc_mask_set(sr_mask);
}

void
vdp1_sync_force_put(void)
{
	const part_t from = _wait_begin();

	__janus_vdp1_sync_force_put();
	_wait_end(from);
}

void
vdp1_sync_cmdt_put(const vdp1_cmdt_t *cmdts, uint16_t count, uint16_t index)
{
	const part_t from = _wait_begin();

	__janus_vdp1_sync_cmdt_put(cmdts, count, index);
	_wait_end(from);
}

void
vdp1_sync_cmdt_unread_put(const vdp1_cmdt_t *cmdts, uint16_t count, uint16_t index)
{
	const part_t from = _wait_begin();

	__janus_vdp1_sync_cmdt_unread_put(cmdts, count, index);
	_wait_end(from);
}

void
vdp1_sync_cmdt_list_put(const vdp1_cmdt_list_t *cmdt_list, uint16_t index)
{
	const part_t from = _wait_begin();

	__janus_vdp1_sync_cmdt_list_put(cmdt_list, index);
	_wait_end(from);
}

void
vdp1_sync_cmdt_orderlist_put(const vdp1_cmdt_orderlist_t *cmdt_orderlist)
{
	const part_t from = _wait_begin();

	__janus_vdp1_sync_cmdt_orderlist_put(cmdt_orderlist);
	_wait_end(from);
}

void
vdp1_sync_cmdt_stride_put(const void *buffer, uint16_t count, uint16_t cmdt_index, uint16_t index)
{
	const part_t from = _wait_begin();

	__janus_vdp1_sync_cmdt_stride_put(buffer, count, cmdt_index, index);
	_wait_end(from);
}

// Starts dbgio with its text hidden, and keeps its colours aside: colour RAM stays the program's until it is shown.
static void
_screen_init(void)
{
	volatile uint16_t * const cram = (volatile uint16_t *)DBGIO_CRAM;

	dbgio_init();
	assert((dbgio_dev_selected_get() == DBGIO_DEV_NULL) &&
	    "perf_meter: dbgio is the program's: PERF_METER_OUTPUT_PROGRAM lets it draw the text its own way");

	for (uint32_t i = 0; i < DBGIO_COLOURS; i++) {
		_colours_program[i] = cram[i];
	}

	// The meter puts the program's colours back itself, so the program's palettes may take dbgio's (#355).
	dbgio_vdp2_cram_shared_set(true);
	dbgio_dev_default_init(DBGIO_DEV_VDP2);
	dbgio_display_set(false);
	dbgio_dev_font_load();

	for (uint32_t i = 0; i < DBGIO_COLOURS; i++) {
		_colours_text[i] = cram[i];
		cram[i] = _colours_program[i];
	}
}

void
perf_meter_init(const perf_meter_config_t *config)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	assert(!_meter.started && "perf_meter_init: called twice");

	if (config != NULL) {
		_meter.config = *config;
	}
	assert(((_meter.config.buttons == 0) || (input_get != NULL)) &&
	    "perf_meter: the buttons are the input layer's, and the program doesn't use it");

	for (uint32_t row = 0; row < PERF_METER_ROWS; row++) {
		(void)memset(_rows[row], ' ', PERF_METER_COLUMNS);
	}

	if (_meter.config.output == PERF_METER_OUTPUT_DBGIO) {
		_screen_init();
	}

	if (!cpu_perf_counting()) {
		cpu_perf_init();
	}

	const uint8_t sr_mask = _mask_all();

	_meter.clock_div = cpu_ioregs->tcr & TCR_CKS_MASK;

	// The BIOS gives a vector with no handler its own default one, which can't be called: clearing it shows which
	// it is, and so whether the program had set one.
	const scu_ic_ihr_t set = scu_ic_ihr_get(SCU_IC_INTERRUPT_SPRITE_END);

	scu_ic_ihr_clear(SCU_IC_INTERRUPT_SPRITE_END);
	_meter.sprite_end = (set != scu_ic_ihr_get(SCU_IC_INTERRUPT_SPRITE_END)) ? set : NULL;

	_meter.vblank_in = scu_ic_ihr_get(SCU_IC_INTERRUPT_VBLANK_IN);
	_meter.vblank_out = scu_ic_ihr_get(SCU_IC_INTERRUPT_VBLANK_OUT);

	_time.last = PERF_METER_COUNT();
	_time.part = PART_WORK;
	_handler_exit = _time.last;
	_meter.started = true;

	scu_ic_ihr_set(SCU_IC_INTERRUPT_SPRITE_END, _sprite_end);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_IN, _vblank_in);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_OUT, _vblank_out);
	scu_ic_mask_chg(SCU_IC_MASK_ALL & ~SCU_IC_MASK_SPRITE_END, SCU_IC_MASK_NONE);

	cpu_intc_mask_set(sr_mask);

	perf_meter_shown_set(_meter.config.shown);
}

void
perf_meter_wait_begin(void)
{
	assert(_meter.started);

	(void)_part_set(PART_WAIT, NULL);
}

void
perf_meter_wait_end(void)
{
	assert(_meter.started);

	(void)_part_set(PART_WORK, NULL);
}

void
perf_meter_slave_begin(void)
{
	// What runs on either CPU may have the two calls.
	if (cpu_dual_executor_get() != CPU_SLAVE) {
		return;
	}

	// As the job system's slave does: cpu_dual's start of the slave turns it off.
	if (!cpu_perf_counting()) {
		cpu_perf_init();
	}

	_slave.begins++;
	cpu_perf_start(&_slave_perf);
}

void
perf_meter_slave_end(void)
{
	if (cpu_dual_executor_get() != CPU_SLAVE) {
		return;
	}

	cpu_perf_stop(&_slave_perf);
	_slave.ends++;
}

// The divisor the slave counted with: cpu_perf_t's is read past the cache, which has no snoop (SH7604 hardware
// manual 8.5.2, p. 227).
static uint8_t
_clock_div_get(const cpu_perf_t *perf)
{
	return ((const volatile cpu_perf_t *)((uintptr_t)perf | CPU_CACHE_THROUGH))->clock_div;
}

// The job system's part of the slave's time: the jobs that ended since the last update. False when it isn't timed
// yet, and then it is from here on.
static bool
_jobs_time_get(perf_meter_time_t *time)
{
	const cpu_perf_t * const perf = cpu_jobs_perf_get(CPU_JOBS_WORKER_SLAVE);
	const uint32_t jobs = cpu_jobs_count_get(CPU_JOBS_WORKER_SLAVE);
	const uint32_t ticks = cpu_perf_ticks_get(perf);

	// cpu_jobs_perf_clear or cpu_jobs_init put them at 0.
	if ((jobs < _slave_read.jobs) || (ticks < _slave_read.jobs_ticks)) {
		_slave_read.jobs = 0;
		_slave_read.jobs_ticks = 0;
	}

	time->ticks = ticks - _slave_read.jobs_ticks;
	time->clock_div = _clock_div_get(perf);
	time->mark = PERF_METER_EXACT;

	_slave_read.jobs = jobs;
	_slave_read.jobs_ticks = ticks;

	// Off: cpu_jobs_init turns them off, and the jobs since the last update had no time. This frame's can't be
	// known, the next one's is (#390).
	if (!cpu_jobs_perf_enabled()) {
		_count_restart(_jobs_perf_on);

		return false;
	}

	return true;
}

static void
_slave_time_get(perf_meter_time_t *time)
{
	// In the order that leaves a begin or an end between the reads for the next update.
	const uint32_t ends = _slave.ends;
	const uint32_t ticks = cpu_perf_ticks_get(&_slave_perf);
	const uint32_t begins = _slave.begins;
	const bool running = (begins != ends);
	const bool called = running || (begins != _slave_read.begins) || (ends != _slave_read.ends);

	time->mark = PERF_METER_UNKNOWN;

	const bool jobs = (cpu_jobs_started != NULL) && cpu_jobs_started();

	if (jobs && !_jobs_time_get(time)) {
		time->mark = PERF_METER_UNKNOWN;
	}

	if (called || (!jobs && (begins != 0))) {
		time->ticks = ticks - _slave_read.ticks;
		time->clock_div = _clock_div_get(&_slave_perf);
		time->mark = running ? PERF_METER_AT_LEAST : PERF_METER_EXACT;
	}

	_slave_read.begins = begins;
	_slave_read.ends = ends;
	_slave_read.ticks = ticks;
}

static void
_vdp1_time_get(perf_meter_time_t *time, uint32_t now, uint8_t clock_div)
{
	const uint8_t sr_mask = _mask_all();

	time->clock_div = clock_div;
	// Janus's handler over it, for the change held for the commit, calls it (#1068): the program's own doesn't.
	if ((scu_ic_ihr_get(SCU_IC_INTERRUPT_SPRITE_END) != _sprite_end) && !__janus_vdp1_sprite_end_calls(_sprite_end)) {
		time->mark = PERF_METER_UNKNOWN;
	} else if (_vdp1.fresh) {
		time->ticks = _vdp1.ticks;
		time->mark = _vdp1.mark;
	} else if (_vdp1.drawing && ((int32_t)(now - _vdp1.start) > 0)) {
		time->ticks = now - _vdp1.start;
		time->mark = PERF_METER_AT_LEAST;
	} else {
		time->mark = PERF_METER_NONE;
	}
	_vdp1.fresh = false;

	cpu_intc_mask_set(sr_mask);
}

static bool
_buttons_pressed(void)
{
	const input_buttons_t buttons = _meter.config.buttons;

	if (buttons == 0) {
		return false;
	}

	for (uint8_t i = 0; i < input_count(); i++) {
		const input_device_t * const device = input_get(i);

		if (((device->held & buttons) == buttons) && ((device->pressed & buttons) != 0)) {
			return true;
		}
	}

	return false;
}

// What a heap has free, from its blocks.
typedef struct heap {
	bool found;
	uint32_t free;
} heap_t;

static void
_heap_walker(const mm_stats_walk_entry_t *entry)
{
	heap_t * const heap = entry->work;

	heap->found = true;
	if (!entry->used) {
		heap->free += entry->size;
	}
}

static bool
_heap_free_get(mm_stats_type_t type, uint32_t *free)
{
	heap_t heap = { 0 };

	mm_stats_type_walk(type, _heap_walker, &heap);
	*free = heap.free;

	return heap.found;
}

void
perf_meter_memory_get(perf_meter_zone_t zone, perf_meter_memory_t *memory)
{
	assert(zone < PERF_METER_ZONE_COUNT);

	vdp1_vram_partitions_t partitions;
	vdp2_usage_t usage;

	(void)memset(memory, 0, sizeof(*memory));
	memory->present = true;

	switch (zone) {
	case PERF_METER_ZONE_HWRAM:
		memory->size = HWRAM_SIZE;
		memory->known = _heap_free_get(MM_STATS_TYPE_USER, &memory->free);
		break;
	case PERF_METER_ZONE_LWRAM:
		memory->size = LWRAM_SIZE;
		memory->known = _heap_free_get(MM_STATS_TYPE_LWRAM, &memory->free);
		break;
	case PERF_METER_ZONE_VDP1_VRAM:
		memory->size = VDP1_VRAM_SIZE;
		memory->known = (sprite_vram_free_get != NULL) && sprite_vram_free_get(&memory->free);
		if (memory->known) {
			vdp1_vram_partitions_get(&partitions);
			memory->free += partitions.remaining_size;
		}
		break;
	// #388: what vdp2/usage.h was told, always known: dbgio's, the palettes' and what was added.
	case PERF_METER_ZONE_VDP2_VRAM:
	case PERF_METER_ZONE_CRAM:
		vdp2_usage_get((zone == PERF_METER_ZONE_CRAM) ? VDP2_USAGE_CRAM : VDP2_USAGE_VRAM, &usage);
		memory->size = usage.size;
		memory->free = usage.free;
		memory->known = true;
		break;
	// The cartridge's heap (mm/dram_cart_heap.h), once the program has used it (#388).
	case PERF_METER_ZONE_CART:
		memory->size = (dram_cart_size_get != NULL) ? dram_cart_size_get() : 0;
		memory->present = (memory->size != 0);
		memory->known = memory->present && _heap_free_get(MM_STATS_TYPE_DRAM_CART, &memory->free);
		break;
	// A full sound RAM's free is 0 too: scsp_sound_loaded tells them apart (#388).
	case PERF_METER_ZONE_SOUND_RAM:
		memory->size = SCSP_SOUND_RAM_SIZE;
		memory->known = (scsp_sound_loaded != NULL) && scsp_sound_loaded();
		memory->free = memory->known ? scsp_sound_free_get() : 0;
		break;
	default:
		break;
	}

	if (memory->known) {
		memory->used = memory->size - memory->free;
	}
}

static void
_text_put(char *row, uint32_t column, const char *text)
{
	(void)memcpy(&row[column], text, strlen(text));
}

// The number, its last digit in the last of width columns. One over NUMBER_MAX shows as it.
static void
_number_put(char *row, uint32_t column, uint32_t width, uint32_t number)
{
	char *digit = &row[column + width];

	if (number > NUMBER_MAX) {
		number = NUMBER_MAX;
	}

	do {
		*--digit = (char)('0' + (number % NUMBER_BASE));
		number /= NUMBER_BASE;
	} while (number != 0);
}

static void
_time_put(char *row, uint32_t column, const perf_meter_time_t *time)
{
	switch (time->mark) {
	case PERF_METER_UNKNOWN:
		row[column + TIME_WIDTH - 1] = '?';
		return;
	case PERF_METER_NONE:
		row[column + TIME_WIDTH - 1] = '-';
		return;
	case PERF_METER_AT_MOST:
		row[column] = '<';
		break;
	case PERF_METER_AT_LEAST:
		row[column] = '>';
		break;
	default:
		break;
	}

	_number_put(row, column + 1, TIME_WIDTH - 1, perf_meter_us_get(time));
}

// The frame's fields, in FIELDS_WIDTH columns. A longer frame, one the program didn't update for over 16 s, doesn't
// write past them into "us".
static void
_fields_put(char *row, uint32_t fields)
{
	if (fields > FIELDS_MAX) {
		row[COLUMN_FIELDS - 1] = '>';
		fields = FIELDS_MAX;
	}

	_number_put(row, COLUMN_FIELDS, FIELDS_WIDTH, fields);
}

static void
_zone_put(char *row, perf_meter_zone_t zone)
{
	perf_meter_memory_t memory;

	perf_meter_memory_get(zone, &memory);

	if (!memory.present) {
		return;
	}

	_text_put(row, 0, _zone_names[zone]);
	if (memory.known) {
		_number_put(row, COLUMN_FIRST, BYTES_WIDTH, memory.used);
		_number_put(row, COLUMN_SECOND, BYTES_WIDTH, memory.free);
	} else {
		row[COLUMN_FIRST + BYTES_WIDTH - 1] = '?';
		row[COLUMN_SECOND + BYTES_WIDTH - 1] = '?';
	}
}

static void
_row_make(uint32_t n)
{
	const perf_meter_frame_t * const shot = &_meter.shot;
	char * const row = _rows[n];

	(void)memset(row, ' ', PERF_METER_COLUMNS);

	switch (n) {
	case PERF_METER_ROW_FRAME:
		_text_put(row, 0, "FRAME");
		_time_put(row, COLUMN_FIRST, &shot->total);
		_text_put(row, COLUMN_UNIT, "us");
		_fields_put(row, shot->fields);
		_text_put(row, COLUMN_FIELDS_LABEL, "fields");
		break;
	case PERF_METER_ROW_WORK:
		_text_put(row, 0, "MASTER work");
		_time_put(row, COLUMN_FIRST, &shot->work);
		_text_put(row, COLUMN_SECOND_LABEL, " sync");
		_time_put(row, COLUMN_SECOND, &shot->sync);
		break;
	case PERF_METER_ROW_WAIT:
		_text_put(row, 0, "       wait");
		_time_put(row, COLUMN_FIRST, &shot->wait);
		_text_put(row, COLUMN_SECOND_LABEL, " self");
		_time_put(row, COLUMN_SECOND, &shot->meter);
		break;
	case PERF_METER_ROW_SLAVE:
		_text_put(row, 0, "SLAVE");
		_time_put(row, COLUMN_FIRST, &shot->slave);
		break;
	case PERF_METER_ROW_VDP1:
		_text_put(row, 0, "VDP1");
		_time_put(row, COLUMN_FIRST, &shot->vdp1);
		break;
	case PERF_METER_ROW_HEADING:
		_text_put(row, 0, "BYTES");
		_text_put(row, COLUMN_FIRST + BYTES_WIDTH - 4, "used");
		_text_put(row, COLUMN_SECOND + BYTES_WIDTH - 4, "free");
		break;
	default:
		_zone_put(row, (perf_meter_zone_t)(n - PERF_METER_ROW_ZONES));
		break;
	}
}

// The text's step of an update: the figures, then a row an update, then the copy.
static void
_text_step(void)
{
	const bool dbgio = (_meter.config.output == PERF_METER_OUTPUT_DBGIO);

	// VBLANK-IN's handler still has the last one to copy.
	if (_screen.text) {
		return;
	}

	if (_meter.phase == 0) {
		_meter.shot = _meter.frame;
	} else if (_meter.phase <= PERF_METER_ROWS) {
		const uint32_t n = _meter.phase - 1;

		_row_make(n);
		if (dbgio) {
			char escape[ESCAPE_SIZE] = "\x1b[000;000H";

			// The zeros before a number don't change it (kernel/dbgio/devices/cons/vt_parse.inc).
			_number_put(escape, 2, 3, _meter.config.row + n + 1);
			_number_put(escape, 6, 3, SCREEN_COLUMN);
			dbgio_puts(escape);
			dbgio_puts(_rows[n]);
			_screen.text = (n == (PERF_METER_ROWS - 1));
		}
	}

	_meter.phase = (_meter.phase + 1) % PERF_METER_PERIOD;
}

void
perf_meter_update(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	assert(_meter.started && "perf_meter_update: perf_meter_init wasn't called");

	perf_meter_frame_t * const frame = &_meter.frame;
	uint32_t ticks[PART_COUNT];
	uint32_t now;

	// The frame ends here, and this call is in the next one.
	const uint8_t sr_mask = _mask_all();

	(void)_part_set(PART_METER, &now);
	for (uint32_t part = 0; part < PART_COUNT; part++) {
		ticks[part] = _time.ticks[part];
		_time.ticks[part] = 0;
	}
	frame->fields = _time.fields;
	_time.fields = 0;

	cpu_intc_mask_set(sr_mask);

	// The counts mean nothing if the divisor changed in the frame, if the FRT counts an external clock, if the
	// wraps weren't counted (a cpu_frt_init of the program's) or if Janus's handlers aren't called from here.
	const uint8_t clock_div = cpu_ioregs->tcr & TCR_CKS_MASK;
	const bool counting = cpu_perf_counting();
	const bool known = counting && (clock_div == _meter.clock_div) && (clock_div != TCR_CKS_EXTERNAL) &&
	    (scu_ic_ihr_get(SCU_IC_INTERRUPT_VBLANK_IN) == _vblank_in) &&
	    (scu_ic_ihr_get(SCU_IC_INTERRUPT_VBLANK_OUT) == _vblank_out);

	perf_meter_time_t time = {
		.clock_div = clock_div,
		.mark = known ? PERF_METER_EXACT : PERF_METER_UNKNOWN
	};

	time.ticks = ticks[PART_WORK];
	frame->work = time;
	time.ticks = ticks[PART_SYNC];
	frame->sync = time;
	time.ticks = ticks[PART_WAIT];
	frame->wait = time;
	time.ticks = ticks[PART_METER];
	frame->meter = time;
	time.ticks = ticks[PART_WORK] + ticks[PART_SYNC] + ticks[PART_WAIT] + ticks[PART_METER];
	frame->total = time;

	_vdp1_time_get(&frame->vdp1, now, clock_div);
	if (!known && (frame->vdp1.mark != PERF_METER_NONE)) {
		frame->vdp1.mark = PERF_METER_UNKNOWN;
	}

	if (!counting) {
		_count_restart(cpu_perf_init);
	}
	_meter.clock_div = clock_div;

	_slave_time_get(&frame->slave);

	if (_buttons_pressed()) {
		perf_meter_shown_set(!_screen.shown);
	}

	if (_screen.shown) {
		_text_step();
	}

	(void)_part_set(PART_WORK, NULL);
}

void
perf_meter_shown_set(bool shown)
{
	assert(_meter.started);

	if (shown == _screen.shown) {
		return;
	}

	// New figures at the next update. A text half made is made again.
	_meter.phase = 0;

	// All in one VBLANK-IN.
	const uint8_t sr_mask = _mask_all();

	_screen.shown = shown;
	if (_meter.config.output == PERF_METER_OUTPUT_DBGIO) {
		dbgio_display_set(shown);
		vdp2_sync();
	} else {
		// Colour RAM has nothing to change.
		_screen.colours = shown;
	}

	cpu_intc_mask_set(sr_mask);
}

bool
perf_meter_shown(void)
{
	return _screen.shown;
}

void
perf_meter_frame_get(perf_meter_frame_t *frame)
{
	*frame = _meter.frame;
}

uint32_t
perf_meter_us_get(const perf_meter_time_t *time)
{
	if ((time->mark == PERF_METER_UNKNOWN) || (time->mark == PERF_METER_NONE)) {
		return 0;
	}

	return cpu_perf_ticks_us(time->ticks, time->clock_div, cpu_perf_clock_get());
}

const char *
perf_meter_row_get(uint32_t row)
{
	assert(row < PERF_METER_ROWS);

	return _rows[row];
}
