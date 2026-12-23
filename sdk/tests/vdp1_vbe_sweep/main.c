/**
 *    Name:         main.c
 *    Description:  The disc that finds where in the V blank the VDP1 looks at TVMR's VBE, the erase of the frame buffer
 *                  the change brings back (#977): VBE, or FBCR, written a tenth of a line later each time, from line
 *                  216 to a few lines into the blank, and whether the blank's erase ran. Shown on the screen for a
 *                  console and left in VDP2 VRAM for sdk/tests/vdp1_vbe_sweep.py.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Why: the manual has VBE taken after the display of one line past the V-blank-in interrupt (ST-013-R3, p. 35), and
 *    a game whose VBE came 0.6 to 1.2 lines after it left a trail of every sprite on a US Model 2. Janus writes it
 *    before VDP1_VBE_DOTS (vdp_sync.c) or leaves the change for the next blank, and that number is a guess until this
 *    disc runs on a console.
 *
 *    A trial a field. The frame buffer that comes back at a change is the one that was on the screen, and the CPU
 *    reaches only the one being drawn (4.2, p. 38). So each field paints a few words in the buffer it has, which the
 *    next field shows, whose change erases them or not, and the field after that reads.
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "vdp1_vbe_sweep_test.h"

#define VERSION			"vdp1_vbe_sweep 0.1.0 (#977)"

// ---------- The screen (vdp1_change's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR_SCREEN		"\x1b[2J"
#define ROW_AT			"\x1b[%lu;1H"
#define ROW_COL_AT		"\x1b[%lu;%luH"
#define CHART_ROW		6
#define CHART_COL		5
#define CHART_WIDTH		11
#define TENTHS			10

// ---------- The VDP2 (ST-058-R2) ----------
// TVSTAT (p. 21): VBLANK, bit 3, and HBLANK, bit 2.
#define TVSTAT_VBLANK		0x0008
#define TVSTAT_HBLANK		0x0004

// ---------- The VDP1 (ST-013-R3) ----------
// TVMR (4.1, p. 36): 16 bits a dot, and VBE, bit 3, the erase in the V blank, with FCM and FCT at 1.
#define TVMR_16BPP		0x0000
#define TVMR_VBE		0x0008
// FBCR (4.2, p. 38): FCM alone, the manual mode with no change; FCM and FCT, a change at the next field change, once.
#define FBCR_FCM		0x0002
#define FBCR_FCM_FCT		0x0003
#define PTMR_IDLE		0x0000
// The erase area (4.4, pp. 46-47): 320 dots, X3 in 8 dots at bit 9, by the 179 rows Table 4.5 says a V blank has time
// for at 320 x 224 on NTSC, so an erase that starts late leaves the last of them.
#define EWLR_ORIGIN		0x0000
#define EWRR_CORNER		((40 << 9) | 178)
// The erase's colour: transparent in the sprite screen, so the trials show nothing but the painted dots.
#define ERASE_COLOR		0x0000
#define FB_WIDTH		512

// The painted words: 16 bits at dot SAMPLE_X of these rows, the last near the erase area's end.
#define SAMPLE_X		160
#define SAMPLE_COUNT		4
static const uint16_t _sample_rows[SAMPLE_COUNT] = { 0, 60, 120, 176 };
// Never the erase's colour, and other in the next trials.
#define PAINT_BASE		0x8000
#define PAINT_MASK		0x7FFF

// The line a field's work starts at: past the change (vdp_sync.c's VDP1_CHANGE_DONE_LINE) and the first line the manual
// keeps the CPU off the VDP1 (4.2, p. 38).
#define FIELD_LINE		3
// The line each trial takes its bearings at, after SW_ARM_LINE's writes and well before the first place.
#define BEARING_LINE		205
// FCM alone is in force two fields after its write (vdp1_change's SETTLE_FIELDS).
#define SETTLE_FIELDS		2
// The trials before the first recorded one: both buffers painted, and the code in the cache.
#define PRIME_TRIALS		4
#define NO_TRIAL		0xFFFFFFFF
#define MASK_ALL		15

typedef struct sw_sweep {
	const char *name;
	uint16_t line;
	uint16_t tenths;
} sw_sweep_t;

typedef enum sw_sweep_id {
#define SWEEP_ID(name, line, tenths) SWEEP_##name,
	SW_SWEEPS(SWEEP_ID)
#undef SWEEP_ID
} sw_sweep_id_t;

static const sw_sweep_t _sweeps[] = {
#define SWEEP_ENTRY(name, line, tenths) { #name, line, tenths },
	SW_SWEEPS(SWEEP_ENTRY)
#undef SWEEP_ENTRY
};

#define SWEEP_TENTHS(name, line, tenths) + (tenths)
static_assert((sizeof(_sweeps) / sizeof(_sweeps[0])) == SW_SWEEP_COUNT);
static_assert((0 SW_SWEEPS(SWEEP_TENTHS)) == SW_PLACE_COUNT);

static uint32_t _trials[SW_PLACE_COUNT * SW_REPEATS];
static uint32_t _edges[4];

// ---------- Time ----------

// A place: the V counter's line and the dots from its step to it, in dots.
static uint32_t
_place(uint32_t vcnt, uint32_t hcnt)
{
	return (vcnt * SW_LINE_DOTS) + (((hcnt >> 1) + SW_HCNT_STEP_DOTS) & SW_HCNT_DOTS_MASK);
}

static uint32_t
_place_now(void)
{
	volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

	// EXTEN's read latches both counters (p. 19)
	(void)vdp2_ioregs->exten;

	const uint32_t hcnt = vdp2_ioregs->hcnt & SW_T_COUNTER_MASK;
	const uint32_t vcnt = vdp2_ioregs->vcnt & SW_T_COUNTER_MASK;

	return _place(vcnt, hcnt);
}

static void
_vblank_fall_wait(void)
{
	while ((vdp2_tvmd_tvstat_get() & TVSTAT_VBLANK) == 0) {
	}
	while ((vdp2_tvmd_tvstat_get() & TVSTAT_VBLANK) != 0) {
	}
}

static void
_edge_keep(uint32_t first, uint32_t place)
{
	if (place < _edges[first]) {
		_edges[first] = place;
	}
	if (place > _edges[first + 1]) {
		_edges[first + 1] = place;
	}
}

// Where TVSTAT's VBLANK rises, and the first H blank's HBLANK after it, on the counters the trials use.
static void
_edges_measure(void)
{
	volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

	_edges[0] = _edges[2] = 0xFFFFFFFF;
	_edges[1] = _edges[3] = 0;

	for (uint32_t k = 0; k < SW_EDGE_FIELDS; k++) {
		_vblank_fall_wait();

		while ((vdp2_ioregs->tvstat & TVSTAT_VBLANK) == 0) {
		}
		_edge_keep(0, _place_now());

		// The V blank may start inside an H blank: that one's end first
		while ((vdp2_ioregs->tvstat & TVSTAT_HBLANK) != 0) {
		}
		while ((vdp2_ioregs->tvstat & TVSTAT_HBLANK) == 0) {
		}
		_edge_keep(2, _place_now());
	}
}

// ---------- A trial ----------

static volatile uint16_t *
_sample(uint32_t k)
{
	return (volatile uint16_t *)VDP1_FB(((_sample_rows[k] * FB_WIDTH) + SAMPLE_X) * 2);
}

static uint16_t
_paint_color(uint32_t field)
{
	return (uint16_t)(PAINT_BASE | (field & PAINT_MASK));
}

static uint32_t
_result(uint16_t painted)
{
	uint32_t erased = 0;

	for (uint32_t k = 0; k < SAMPLE_COUNT; k++) {
		const uint16_t dot = *_sample(k);

		if (dot == ERASE_COLOR) {
			erased++;
		} else if (dot != painted) {
			return SW_BAD;
		}
	}

	return (erased == 0) ? SW_KEPT : ((erased == SAMPLE_COUNT) ? SW_ERASED : SW_PARTIAL);
}

// The write, with the counters latched right before it or right after it. Returns the trial's word without its result.
// Apart so that it is the same code for every sweep.
static uint32_t __noinline
_swept_write(volatile uint16_t *reg, uint16_t value, bool after, uint16_t start, uint16_t counts)
{
	volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

	while ((uint16_t)(cpu_frt_count_get() - start) < counts) {
	}

	if (after) {
		*reg = value;
		(void)vdp2_ioregs->exten;
	} else {
		(void)vdp2_ioregs->exten;
		*reg = value;
	}

	const uint32_t hcnt = vdp2_ioregs->hcnt & SW_T_COUNTER_MASK;
	const uint32_t vcnt = vdp2_ioregs->vcnt & SW_T_COUNTER_MASK;

	return (vcnt << SW_T_VCNT_SHIFT) | hcnt;
}

// One field: the trial before's result read, this field's paint, and the trial's writes. `field` counts them all.
static uint32_t
_field_run(uint32_t field, sw_sweep_id_t sweep, uint32_t place, bool after, uint32_t *result)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

	_vblank_fall_wait();
	vdp2_tvmd_vcount_wait(FIELD_LINE);

	// VBE off until this field's own: a V blank with VBE erases (#593)
	vdp1_ioregs->tvmr = TVMR_16BPP;

	// The buffer that came back was painted two fields ago and shown the last one
	*result = _result(_paint_color(field - 2));

	for (uint32_t k = 0; k < SAMPLE_COUNT; k++) {
		*_sample(k) = _paint_color(field);
	}

	vdp2_tvmd_vcount_wait(SW_ARM_LINE);

	if ((sweep == SWEEP_FBCR) || (sweep == SWEEP_CLEAR) || (sweep == SWEEP_EARLY)) {
		vdp1_ioregs->tvmr = TVMR_VBE;
	}
	if (sweep != SWEEP_FBCR) {
		vdp1_ioregs->fbcr = FBCR_FCM_FCT;
	}

	volatile uint16_t * const reg = (sweep == SWEEP_FBCR) ? &vdp1_ioregs->fbcr : &vdp1_ioregs->tvmr;
	const uint16_t value = (sweep == SWEEP_FBCR) ? FBCR_FCM_FCT :
	    (((sweep == SWEEP_SET) || (sweep == SWEEP_EARLY)) ? TVMR_VBE : TVMR_16BPP);

	// The time to the place, from where the beam is now: a dot is 4 cycles at 320 dots, and FRC counts every 8
	vdp2_tvmd_vcount_wait(BEARING_LINE);

	const uint16_t start = cpu_frt_count_get();
	const uint32_t now = _place_now();

	return _swept_write(reg, value, after, start, (uint16_t)((place - now) / 2));
}

static void
_measure(void)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	const uint32_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();
	uint32_t result;

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(MASK_ALL);

	_vblank_fall_wait();
	vdp2_tvmd_vcount_wait(FIELD_LINE);
	vdp1_ioregs->ptmr = PTMR_IDLE;
	vdp1_ioregs->tvmr = TVMR_16BPP;
	vdp1_ioregs->ewdr = ERASE_COLOR;
	vdp1_ioregs->ewlr = EWLR_ORIGIN;
	vdp1_ioregs->ewrr = EWRR_CORNER;
	vdp1_ioregs->fbcr = FBCR_FCM;
	for (uint32_t k = 0; k < SETTLE_FIELDS; k++) {
		_vblank_fall_wait();
	}

	_edges_measure();

	// Each field reads the trial before's result: one more field for the last
	uint32_t field = 2;
	uint32_t last = NO_TRIAL;

	for (uint32_t k = 0; k < PRIME_TRIALS; k++) {
		(void)_field_run(field++, SWEEP_NEVER, SW_BLANK_LINE * SW_LINE_DOTS, (k & 1) != 0, &result);
	}

	uint32_t trial = 0;

	for (uint32_t s = 0; s < SW_SWEEP_COUNT; s++) {
		for (uint32_t t = 0; t < _sweeps[s].tenths; t++) {
			for (uint32_t r = 0; r < SW_REPEATS; r++) {
				const uint32_t place = (_sweeps[s].line * SW_LINE_DOTS) +
				    ((((t * SW_REPEATS) + r) * SW_LINE_DOTS) / (TENTHS * SW_REPEATS));
				const uint32_t counters = _field_run(field++, (sw_sweep_id_t)s, place, (r & 1) != 0,
				    &result);

				if (last != NO_TRIAL) {
					_trials[last] |= result << SW_T_RESULT_SHIFT;
				}
				_trials[trial] = counters;
				last = trial++;
			}
		}
	}

	(void)_field_run(field, SWEEP_NEVER, SW_BLANK_LINE * SW_LINE_DOTS, false, &result);
	_trials[last] |= result << SW_T_RESULT_SHIFT;

	_vblank_fall_wait();
	vdp2_tvmd_vcount_wait(FIELD_LINE);
	vdp1_ioregs->tvmr = TVMR_16BPP;

	// The latches left EXLTFG in TVSTAT (vdp2_tvmd_extern_latch)
	vdp2_tvmd_extern_latch();

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);
}

// ---------- The record ----------

static void
_record(void)
{
	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, SW_RECORD_OFFSET);

	record[SW_W_MAGIC] = SW_MAGIC;
	for (uint32_t k = 0; k < 4; k++) {
		record[SW_W_VBLANK_FIRST + k] = _edges[k];
	}
	for (uint32_t k = 0; k < (SW_PLACE_COUNT * SW_REPEATS); k++) {
		record[SW_W_TRIALS + k] = _trials[k];
	}
	record[SW_W_DONE] = SW_DONE;
}

// ---------- The page ----------

static uint32_t
_trial_result(uint32_t word)
{
	return (word >> SW_T_RESULT_SHIFT) & 0x3;
}

static uint32_t
_trial_place(uint32_t word)
{
	return _place((word >> SW_T_VCNT_SHIFT) & SW_T_COUNTER_MASK, word & SW_T_COUNTER_MASK);
}

// The first trial of a sweep, and how many it has.
static uint32_t
_sweep_first(uint32_t s)
{
	uint32_t first = 0;

	for (uint32_t k = 0; k < s; k++) {
		first += _sweeps[k].tenths * SW_REPEATS;
	}

	return first;
}

static uint32_t
_results_count(uint32_t s, uint32_t result)
{
	const uint32_t first = _sweep_first(s);
	uint32_t count = 0;

	for (uint32_t k = 0; k < (uint32_t)(_sweeps[s].tenths * SW_REPEATS); k++) {
		count += (_trial_result(_trials[first + k]) == result) ? 1 : 0;
	}

	return count;
}

// A tenth of a line of a sweep: # every trial there erased, . none did, + some, p an erase cut short, ? a bad trial.
static char
_tenth_mark(uint32_t s, uint32_t line, uint32_t tenth)
{
	const uint32_t first = _sweep_first(s);
	uint32_t seen = 0;

	for (uint32_t k = 0; k < (uint32_t)(_sweeps[s].tenths * SW_REPEATS); k++) {
		const uint32_t place = _trial_place(_trials[first + k]);

		if (((place / SW_LINE_DOTS) == line) && ((((place % SW_LINE_DOTS) * TENTHS) / SW_LINE_DOTS) == tenth)) {
			seen |= 1 << _trial_result(_trials[first + k]);
		}
	}

	if ((seen & (1 << SW_BAD)) != 0) {
		return '?';
	}
	if ((seen & (1 << SW_PARTIAL)) != 0) {
		return 'p';
	}

	switch (seen) {
	case 0:
		return ' ';
	case (1 << SW_KEPT):
		return '.';
	case (1 << SW_ERASED):
		return '#';
	default:
		return '+';
	}
}

// Hundredths of a line from the V blank's first line, with its sign.
static void
_place_print(uint32_t place)
{
	const int32_t dots = (int32_t)place - (SW_BLANK_LINE * SW_LINE_DOTS);
	const uint32_t hundredths = (uint32_t)(((dots < 0) ? -dots : dots) * 100) / SW_LINE_DOTS;

	dbgio_printf(" %c%lu.%02lu", (dots < 0) ? '-' : '+', (unsigned long)(hundredths / 100),
	    (unsigned long)(hundredths % 100));
}

// Between which places the outcome turned: the last write that had the early outcome, latched before it, so the write
// was later still; and the first that had the other one, latched after it, so the write was earlier.
static void
_turn_print(uint32_t s, uint32_t early)
{
	const uint32_t first = _sweep_first(s);
	uint32_t from = 0;
	uint32_t to = 0xFFFFFFFF;

	for (uint32_t k = 0; k < (uint32_t)(_sweeps[s].tenths * SW_REPEATS); k++) {
		const uint32_t word = _trials[first + k];
		const uint32_t place = _trial_place(word);
		const bool after = (((k % SW_REPEATS) & 1) != 0);

		if (!after && (_trial_result(word) == early) && (place > from)) {
			from = place;
		}
		if (after && (_trial_result(word) != early) && (place < to)) {
			to = place;
		}
	}

	dbgio_printf("%-6s", _sweeps[s].name);
	if (from == 0) {
		dbgio_printf(" from the first place");
	} else if (to == 0xFFFFFFFF) {
		dbgio_printf(" never turned");
	} else {
		dbgio_printf(" turned between");
		_place_print(from);
		dbgio_printf(" and");
		_place_print(to);
		// Trials that disagree about the place
		dbgio_printf("%s", (from >= to) ? " !" : "");
	}
}

static void
_page(void)
{
	const uint32_t controls = 2 * SW_REPEATS;
	uint32_t bad = 0;

	for (uint32_t s = 0; s < SW_SWEEP_COUNT; s++) {
		bad += _results_count(s, SW_BAD);
	}

	dbgio_printf(CLEAR_SCREEN AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "never %lu/%lu  early %lu/%lu  bad %lu",
	    (unsigned long)_results_count(SWEEP_NEVER, SW_ERASED), (unsigned long)controls, (unsigned long)_results_count(SWEEP_EARLY, SW_ERASED), (unsigned long)controls,
	    (unsigned long)bad);
	dbgio_printf(AT(3, 1) "vblank");
	_place_print(_edges[0]);
	_place_print(_edges[1]);
	dbgio_printf("  hblank");
	_place_print(_edges[2]);
	_place_print(_edges[3]);

	dbgio_printf(AT(5, 1) "line SET        FBCR       CLEAR");

	const uint32_t first_line = _sweeps[SWEEP_SET].line;
	const uint32_t lines = (_sweeps[SWEEP_SET].tenths + TENTHS - 1) / TENTHS;

	for (uint32_t l = 0; l < lines; l++) {
		dbgio_printf(ROW_AT "%lu", (unsigned long)(CHART_ROW + l), (unsigned long)(first_line + l));

		for (uint32_t s = SWEEP_SET; s <= SWEEP_CLEAR; s++) {
			char marks[TENTHS + 1];

			for (uint32_t t = 0; t < TENTHS; t++) {
				marks[t] = _tenth_mark(s, first_line + l, t);
			}
			marks[TENTHS] = '\0';

			dbgio_printf(ROW_COL_AT "%s", (unsigned long)(CHART_ROW + l),
			    (unsigned long)(CHART_COL + 1 + (s * CHART_WIDTH)), marks);
		}
	}

	uint32_t row = CHART_ROW + lines;

	dbgio_printf(ROW_AT "# erased . kept + both p part ? bad", (unsigned long)row);
	row += 2;
	dbgio_printf(ROW_AT, (unsigned long)row++);
	_turn_print(SWEEP_SET, SW_ERASED);
	dbgio_printf(ROW_AT, (unsigned long)row++);
	_turn_print(SWEEP_FBCR, SW_ERASED);
	dbgio_printf(ROW_AT, (unsigned long)row++);
	_turn_print(SWEEP_CLEAR, SW_KEPT);
	dbgio_printf(ROW_AT "complete!", (unsigned long)(row + 1));
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// ---------- Entry ----------

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf(CLEAR_SCREEN AT(1, 1) VERSION AT(3, 1) "measuring, about 30 seconds...");
	_screen_show();

	_measure();
	_record();

	_page();
	_screen_show();

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
