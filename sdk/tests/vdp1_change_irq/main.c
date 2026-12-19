/**
 *    Name:         main.c
 *    Description:  The V-Blank-OUT interrupt disc (cheviman/saturn-chevoz#297): where the interrupt comes, against
 *                  TVSTAT's VBLANK and HBLANK and against VCNT, and up to when after it a write of FBCR's FCM and FCT is
 *                  that blank's frame buffer change. Everything is timed from the handler's first read of the FRT.
 *    Version:      0.1.0
 *    Created:      18-12-2026
 *    Modified:     18-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Why: vdp1_change wrote FBCR by VCNT with the interrupts off, so neither the interrupt's place in the line nor the
 *    last cycle a write is taken at was measured. Sega Rally and Daytona USA C.C.E. write FBCR 132 to 210 cycles into
 *    this interrupt's handler, and the native has to know if that write is in time.
 */

#include <janus.h>

#define VERSION			"vdp1_change_irq 0.1.0 (chevoz 297)"

#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define CELL_AT			"\x1b[%lu;%luH"

// TVSTAT (ST-058-R2, p. 21): VBLANK, bit 3; HBLANK, bit 2.
#define TVSTAT_VBLANK		0x0008
#define TVSTAT_HBLANK		0x0004

// The VDP1 (ST-013-R3): TVMR (4.1, p. 36), FBCR (4.2, p. 38), PTMR (4.3, p. 45), EDSR's CEF (4.6, p. 52), as
// vdp1_change uses them.
#define TVMR_16BPP		0x0000
#define FBCR_FCM		0x0002
#define FBCR_FCM_FCT		0x0003
#define PTMR_IDLE		0x0000
#define PTMR_PLOT		0x0001
#define EDSR_CEF		0x0002
#define EW_CORNER		0x0000
#define SETTLE_FIELDS		2
#define PLOT_LINE		4
#define LIST_POLLS		10000

// The FRT counts the CPU's clock by 8, so a tick is 8 cycles and a line of 320 dots, 1,708 cycles, 213.5 ticks.
#define CYCLES_PER_TICK		8
// How long the handler watches, from its first FRT read: past line 0, the change's line, and the one after.
#define WATCH_TICKS		700

// The edges' repeats, and the writes' delays from the handler's first FRT read: 0 to 1,984 cycles, past a line.
#define EDGE_REPEATS		16
#define DELAYS			32
#define DELAY_STEP		8
#define DELAY_REPEATS		8

typedef enum watch {
	MODE_OFF,
	MODE_TVSTAT,
	MODE_VCNT,
	MODE_WRITE
} watch_t;

// What an edge's time is over its repeats, in ticks; max 0 and min NONE when it wasn't seen.
#define NONE			0xFFFF
typedef struct range {
	uint16_t min;
	uint16_t max;
	uint16_t count;
} range_t;

typedef enum edge {
	EDGE_VBLANK_FALL,
	EDGE_HBLANK_RISE_1,
	EDGE_HBLANK_FALL_1,
	EDGE_HBLANK_RISE_2,
	EDGE_VCNT_1,
	EDGE_VCNT_2,
	EDGE_COUNT
} edge_t;

static const char * const _edge_names[EDGE_COUNT] = {
	"VBLANK 0", "HBLANK 1", "HBLANK 0", "HBLANK 1b", "VCNT 1st", "VCNT 2nd"
};

static volatile watch_t _mode;
static volatile uint16_t _delay;
static volatile bool _changed;
static volatile uint16_t _write_ticks;
static volatile uint16_t _change_ticks;

static range_t _edges[EDGE_COUNT];
static uint16_t _vcnt_entry;
static uint16_t _vcnt_after[2];
static uint16_t _tvstat_entry;
static range_t _writes[DELAYS];
static range_t _changes[DELAYS];
static uint32_t _lists_missed;

static inline uint16_t __always_inline
_tvstat(void)
{
	return vdp2_tvmd_tvstat_get();
}

static uint16_t
_vcnt(void)
{
	vdp2_tvmd_extern_latch();

	return vdp2_tvmd_vcount_get();
}

static void
_range_clear(range_t *range)
{
	range->min = NONE;
	range->max = 0;
	range->count = 0;
}

static void
_range_add(range_t *range, uint16_t ticks)
{
	range->min = (ticks < range->min) ? ticks : range->min;
	range->max = (ticks > range->max) ? ticks : range->max;
	range->count++;
}

// ---------- The handler ----------

static void
_tvstat_watch(uint16_t start)
{
	uint16_t before = _tvstat();
	uint32_t rises = 0;
	uint32_t falls = 0;

	_tvstat_entry = before;
	while (true) {
		const uint16_t tvstat = _tvstat();
		const uint16_t ticks = cpu_frt_count_get() - start;

		if (ticks >= WATCH_TICKS) {
			break;
		}
		if (((before & TVSTAT_VBLANK) != 0) && ((tvstat & TVSTAT_VBLANK) == 0)) {
			_range_add(&_edges[EDGE_VBLANK_FALL], ticks);
		}
		if (((before & TVSTAT_HBLANK) == 0) && ((tvstat & TVSTAT_HBLANK) != 0)) {
			if (rises < 2) {
				_range_add(&_edges[(rises == 0) ? EDGE_HBLANK_RISE_1 : EDGE_HBLANK_RISE_2], ticks);
			}
			rises++;
		}
		if (((before & TVSTAT_HBLANK) != 0) && ((tvstat & TVSTAT_HBLANK) == 0)) {
			if (falls == 0) {
				_range_add(&_edges[EDGE_HBLANK_FALL_1], ticks);
			}
			falls++;
		}
		before = tvstat;
	}
}

static void
_vcnt_watch(uint16_t start)
{
	uint16_t before = _vcnt();
	uint32_t changes = 0;

	_vcnt_entry = before;
	while (changes < 2) {
		const uint16_t vcnt = _vcnt();
		const uint16_t ticks = cpu_frt_count_get() - start;

		if (ticks >= WATCH_TICKS) {
			break;
		}
		if (vcnt != before) {
			_range_add(&_edges[EDGE_VCNT_1 + changes], ticks);
			_vcnt_after[changes] = vcnt;
			changes++;
		}
		before = vcnt;
	}
}

static void
_write_watch(uint16_t start)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

	if (_delay != 0) {
		while ((uint16_t)(cpu_frt_count_get() - start) < _delay) {
		}
	}
	vdp1_ioregs->fbcr = FBCR_FCM_FCT;
	_write_ticks = cpu_frt_count_get() - start;

	_changed = false;
	while (true) {
		const uint16_t edsr = vdp1_ioregs->edsr;
		const uint16_t ticks = cpu_frt_count_get() - start;

		if (ticks >= WATCH_TICKS) {
			break;
		}
		if ((edsr & EDSR_CEF) == 0) {
			_changed = true;
			_change_ticks = ticks;
			break;
		}
	}
}

static void
_vblank_out_handler(void)
{
	const uint16_t start = cpu_frt_count_get();

	switch (_mode) {
	case MODE_TVSTAT:
		_tvstat_watch(start);
		break;
	case MODE_VCNT:
		_vcnt_watch(start);
		break;
	case MODE_WRITE:
		_write_watch(start);
		break;
	default:
		return;
	}
	_mode = MODE_OFF;
}

// ---------- The measurement ----------

static void
_vblank_fall_wait(void)
{
	while ((_tvstat() & TVSTAT_VBLANK) == 0) {
	}
	while ((_tvstat() & TVSTAT_VBLANK) != 0) {
	}
}

// The handler does it at the next V-Blank-OUT. The wait reads memory alone: no bus access of this loop's is in
// progress when the interrupt comes.
static void
_handler_run(watch_t mode)
{
	_mode = mode;
	while (_mode != MODE_OFF) {
	}
}

static void
_write_trial(uint32_t d)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

	// A list that ends at once, so CEF is 1 when the change comes and 0 after it.
	_vblank_fall_wait();
	vdp2_tvmd_vcount_wait(PLOT_LINE);
	vdp1_ioregs->ptmr = PTMR_PLOT;

	uint32_t polls = 0;

	while (((vdp1_ioregs->edsr & EDSR_CEF) == 0) && (polls < LIST_POLLS)) {
		polls++;
	}
	vdp1_ioregs->ptmr = PTMR_IDLE;
	if (polls >= LIST_POLLS) {
		_lists_missed++;
	}

	_delay = d * DELAY_STEP;
	_handler_run(MODE_WRITE);
	_range_add(&_writes[d], _write_ticks);
	if (_changed) {
		_range_add(&_changes[d], _change_ticks);
	}

	// A write that missed its blank is taken at the next one.
	for (uint32_t i = 0; i < SETTLE_FIELDS; i++) {
		_vblank_fall_wait();
	}
}

static void
_measure(void)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	const uint32_t scu_mask = scu_ic_mask_get();
	const scu_ic_ihr_t ihr = scu_ic_ihr_get(SCU_IC_INTERRUPT_VBLANK_OUT);

	for (uint32_t i = 0; i < EDGE_COUNT; i++) {
		_range_clear(&_edges[i]);
	}
	for (uint32_t i = 0; i < DELAYS; i++) {
		_range_clear(&_writes[i]);
		_range_clear(&_changes[i]);
	}

	_mode = MODE_OFF;
	scu_ic_mask_set(SCU_IC_MASK_ALL);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_OUT, _vblank_out_handler);
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);

	_vblank_fall_wait();
	vdp2_tvmd_vcount_wait(PLOT_LINE);
	vdp1_ioregs->ptmr = PTMR_IDLE;
	vdp1_ioregs->tvmr = TVMR_16BPP;
	vdp1_ioregs->ewlr = EW_CORNER;
	vdp1_ioregs->ewrr = EW_CORNER;
	vdp1_ioregs->fbcr = FBCR_FCM;

	vdp1_cmdt_t end;

	vdp1_cmdt_end_set(&end);

	volatile uint16_t * const vram = (volatile uint16_t *)VDP1_VRAM(0);
	const uint16_t * const src = (const uint16_t *)&end;

	for (uint32_t i = 0; i < (sizeof(end) / 2); i++) {
		vram[i] = src[i];
	}

	scu_ic_mask_set(SCU_IC_MASK_ALL & ~SCU_IC_MASK_VBLANK_OUT);
	for (uint32_t i = 0; i < SETTLE_FIELDS; i++) {
		_vblank_fall_wait();
	}

	for (uint32_t r = 0; r < EDGE_REPEATS; r++) {
		_handler_run(MODE_TVSTAT);
		_handler_run(MODE_VCNT);
	}
	for (uint32_t r = 0; r < DELAY_REPEATS; r++) {
		for (uint32_t d = 0; d < DELAYS; d++) {
			_write_trial(d);
		}
	}

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_OUT, ihr);
	scu_ic_mask_set(scu_mask);
}

// ---------- The page ----------

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_page(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "cycles from the handler's start");
	for (uint32_t i = 0; i < EDGE_COUNT; i++) {
		const range_t * const edge = &_edges[i];

		dbgio_printf(CELL_AT "%-9s", (unsigned long)(3 + (i / 2)), (unsigned long)(1 + ((i % 2) * 20)),
		    _edge_names[i]);
		if (edge->count == 0) {
			dbgio_printf("--");
		} else {
			dbgio_printf("%lu-%lu", (unsigned long)(edge->min * CYCLES_PER_TICK),
			    (unsigned long)(edge->max * CYCLES_PER_TICK));
		}
	}
	dbgio_printf(AT(6, 1) "vcnt %u>%u>%u tvstat %04X missed %lu", _vcnt_entry, _vcnt_after[0], _vcnt_after[1],
	    _tvstat_entry, (unsigned long)_lists_missed);

	// A delay's row: the write's cycles, how many of its changes came in that blank, and the first one's cycles.
	dbgio_printf(AT(8, 1) "write     in chg" AT(8, 21) "write     in chg");
	for (uint32_t d = 0; d < DELAYS; d++) {
		const range_t * const write = &_writes[d];
		const range_t * const change = &_changes[d];

		dbgio_printf(CELL_AT "%4lu-%-4lu %u", (unsigned long)(9 + (d % (DELAYS / 2))),
		    (unsigned long)((d < (DELAYS / 2)) ? 1 : 21), (unsigned long)(write->min * CYCLES_PER_TICK),
		    (unsigned long)(write->max * CYCLES_PER_TICK), change->count);
		if (change->count != 0) {
			dbgio_printf(" %lu", (unsigned long)(change->min * CYCLES_PER_TICK));
		}
	}
	dbgio_printf(AT(26, 1) "complete! %u of each", DELAY_REPEATS);
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(3, 1) "measuring, 20 seconds...");
	_screen_show();

	_measure();

	_page();
	_screen_show();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
