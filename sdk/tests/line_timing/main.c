/*
 *    Name:         main.c
 *    Description:  Where the VDP2's counters are when things happen in a line and in a field, four pages of 8 s. The
 *                  counters are latched as Janus latches them (a read of EXTEN); HCNT and VCNT are printed as read.
 *                  1, 2. VCNT through two fields, latched over and over, at 224 and at 240 lines (NTSC, 320 dots): the
 *                     runs of consecutive values, and the FRT's counts (phi/32) each value lasted. The control is the
 *                     display's run from 0, a line each value (cheviman/saturn-chevoz#170). A line is 427 dots, 4 SH-2
 *                     cycles each at 320 dots: 1708 cycles, 53.375 counts. A change is stamped at the first latch after
 *                     it, late by no more than the longest time between two stamps (the gap, measured here, interrupts
 *                     masked), and each stamp is a whole count: a line lasts from 52 - gap to 55 + gap counts.
 *                  3. HCNT at 256 occurrences of each: two latches in a row (the control of the method), TVSTAT's
 *                     HBLANK bit seen rising and falling, IST's H-Blank-IN bit seen, the H-Blank-IN's handler on the
 *                     SH-2's own vector, and VCNT seen to change (#302).
 *                  4. 600 fields each: the V-Blank-IN's handler starts a level-2 indirect list whose transfers read
 *                     EXTEN (the latch) and then HCNT and VCNT. First thing in the handler, and after 144 writes of a
 *                     VDP2 register by the CPU, by the SCU's level 0 (waited for) and by the SH-2's DMAC; and the
 *                     CPU's own latch at the handler's entry, the control: VCNT is the first line of the blank (#301).
 *    Version:      0.1.1
 *    Created:      26-12-2026
 *    Modified:     27-12-2026 (0.1.1: the control's range comes from the line's length and the loop's gap; the fixed
 *                  50 to 57 failed with another build of the same loop, at 49);
 *                  26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define VERSION			"LINE TIMING 0.1.1"
// A line in FRT counts of phi/32, the whole counts below and above 1708/32; and the longest gap the control takes, a
// quarter of a line, so its range can't take half a line or two.
#define LINE_TICKS_BELOW	53
#define LINE_TICKS_ABOVE	54
#define GAP_MOST		13
#define PAGE_FIELDS		480
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)

// VDP2's counter registers (ST-058-R2 2.2): EXTEN, TVSTAT, HCNT, VCNT.
#define R_EXTEN			MEMORY_READ(16, VDP2_IOREG_BASE + 0x0002)
#define R_TVSTAT		MEMORY_READ(16, VDP2_IOREG_BASE + 0x0004)
#define R_HCNT			MEMORY_READ(16, VDP2_IOREG_BASE + 0x0008)
#define R_VCNT			MEMORY_READ(16, VDP2_IOREG_BASE + 0x000A)
#define TVSTAT_HBLANK		0x0004
#define TVSTAT_VBLANK		0x0008

// ---------- Pages 1 and 2: VCNT (#170) ----------
#define CHANGES			600
#define RUNS			12

typedef struct {
	uint16_t first;
	uint16_t last;
	uint16_t values;
	uint16_t least;		// the shortest and longest time a value of the run lasted, in FRT counts of phi/32
	uint16_t most;
} run_t;

typedef struct {
	run_t runs[RUNS];
	uint32_t count;
	bool more;		// there were more runs than RUNS
	uint16_t gap;		// the longest time between two of the loop's stamps, in FRT counts
} vcnt_t;

static uint16_t _value[CHANGES];
static uint16_t _at[CHANGES];
static vcnt_t _vcnt[2];

static inline uint16_t
_latched_vcnt(void)
{
	(void)R_EXTEN;
	return R_VCNT & 0x03FF;
}

static void
_vcnt_record(vcnt_t *v)
{
	// From the start of a field's display
	while ((R_TVSTAT & TVSTAT_VBLANK) == 0) {
	}
	while ((R_TVSTAT & TVSTAT_VBLANK) != 0) {
	}
	cpu_frt_count_set(0);

	// No interrupt between a latch and its stamp, so a stamp is late by the loop's own time and no more.
	const uint8_t mask = cpu_intc_mask_get();
	cpu_intc_mask_set(15);

	uint16_t prev = _latched_vcnt();
	uint16_t stamped = cpu_frt_count_get();

	v->gap = 0;

	for (uint32_t n = 0; n < CHANGES; ) {
		const uint16_t now = _latched_vcnt();
		const uint16_t t = cpu_frt_count_get();

		if ((uint16_t)(t - stamped) > v->gap) {
			v->gap = t - stamped;
		}
		stamped = t;

		if (now != prev) {
			_value[n] = now;
			_at[n] = t;
			prev = now;
			n++;
		}
		if (t > 60000) {
			break;
		}
	}

	cpu_intc_mask_set(mask);

	v->count = 0;
	v->more = false;

	run_t *run = NULL;

	// The last change has no end, so its time isn't known.
	for (uint32_t i = 0; i < (CHANGES - 1); i++) {
		const uint16_t lasted = _at[i + 1] - _at[i];

		if ((run == NULL) || (_value[i] != (run->last + 1))) {
			if (v->count == RUNS) {
				v->more = true;
				break;
			}
			run = &v->runs[v->count++];
			run->first = _value[i];
			run->values = 0;
			run->least = 0xFFFF;
			run->most = 0;
		}
		run->last = _value[i];
		run->values++;
		if (lasted < run->least) {
			run->least = lasted;
		}
		if (lasted > run->most) {
			run->most = lasted;
		}
	}
}

// ---------- Page 3: HCNT (#302) ----------
#define SAMPLES			256

enum { H_CONTROL, H_HB_ON, H_HB_OFF, H_IST, H_IRQ, H_VSTEP, H_ROWS };

static const char * const _h_names[H_ROWS] = {
	"2 latches, step", "TVSTAT HB 0->1", "TVSTAT HB 1->0", "IST HBLANK bit", "HBLANK handler", "VCNT changed"
};

typedef struct {
	uint16_t least;
	uint16_t most;
	uint32_t sum;
	uint32_t n;
} span_t;

static span_t _h[H_ROWS];
static volatile uint32_t _irqs;

static inline void
_span_add(span_t *s, uint16_t v)
{
	if ((s->n == 0) || (v < s->least)) {
		s->least = v;
	}
	if ((s->n == 0) || (v > s->most)) {
		s->most = v;
	}
	s->sum += v;
	s->n++;
}

static inline uint16_t
_latched_hcnt(void)
{
	(void)R_EXTEN;
	return R_HCNT & 0x03FF;
}

// A sample starts in the display, away from the V blank.
static void
_display_wait(void)
{
	while (_latched_vcnt() >= 200) {
	}
}

static void __interrupt_handler
_hblank_handler(void)
{
	const uint16_t h = _latched_hcnt();

	if (((R_VCNT & 0x03FF) < 200) && (_h[H_IRQ].n < SAMPLES)) {
		_span_add(&_h[H_IRQ], h);
	}
	_irqs++;
	// A source taken is held until IMS is written (scu_mask_chg 0.2.0, #280).
	MEMORY_WRITE(32, SCU(IMS), SCU_IC_MASK_ALL & ~SCU_IC_MASK_HBLANK_IN);
}

static void
_h_run(void)
{
	for (uint32_t i = 0; i < SAMPLES; i++) {
		_display_wait();

		const uint16_t a = _latched_hcnt();
		const uint16_t b = _latched_hcnt();

		if (b > a) {
			_span_add(&_h[H_CONTROL], b - a);
		}

		while ((R_TVSTAT & TVSTAT_HBLANK) != 0) {
		}
		while ((R_TVSTAT & TVSTAT_HBLANK) == 0) {
		}
		_span_add(&_h[H_HB_ON], _latched_hcnt());

		_display_wait();
		while ((R_TVSTAT & TVSTAT_HBLANK) == 0) {
		}
		while ((R_TVSTAT & TVSTAT_HBLANK) != 0) {
		}
		_span_add(&_h[H_HB_OFF], _latched_hcnt());

		_display_wait();
		MEMORY_WRITE(32, SCU(IST), ~(uint32_t)SCU_IC_IST_HBLANK_IN);
		while ((MEMORY_READ(32, SCU(IST)) & SCU_IC_IST_HBLANK_IN) == 0) {
		}
		_span_add(&_h[H_IST], _latched_hcnt());

		_display_wait();

		const uint16_t line = _latched_vcnt();

		while (_latched_vcnt() == line) {
		}
		// The latch that saw the new line holds the H counter of the same instant.
		_span_add(&_h[H_VSTEP], R_HCNT & 0x03FF);
	}

	cpu_intc_ihr_set((cpu_intc_interrupt_t)SCU_IC_INTERRUPT_HBLANK_IN, _hblank_handler);
	MEMORY_WRITE(32, SCU(IST), 0);
	MEMORY_WRITE(32, SCU(IMS), SCU_IC_MASK_ALL & ~SCU_IC_MASK_HBLANK_IN);
	cpu_intc_mask_set(0);
	// _h isn't volatile: its count is read from memory each time.
	while (*(volatile uint32_t *)&_h[H_IRQ].n < SAMPLES) {
		if (_irqs > 100000) {
			break;
		}
	}
	cpu_intc_mask_set(15);
	MEMORY_WRITE(32, SCU(IMS), SCU_IC_MASK_ALL);
}

// ---------- Page 4: V-Blank-IN to a list (#301) ----------
#define FIELDS			600
#define WRITES			144
// VDP2's SCXIN0, NBG0's scroll: NBG0 isn't shown, and the next sync writes it again.
#define VDP2_TARGET		(VDP2_IOREG_BASE + 0x0070)
#define LEVEL_REG(l, r)		SCU((r) + ((uint32_t)(l) * 0x20))
#define PHYS(a)			((uint32_t)(a) & 0x07FFFFFFUL)
#define THRU(a)			((uint32_t)(a) | CPU_CACHE_THROUGH)
// DxAD: the read address adds 4; the write address, bits 2-0, 000B adds nothing and 010B adds 4 (Table 3.3).
#define DXAD_LIST		0x102
#define DXAD_ONE_REG		0x100
#define DXMD_INDIRECT_GO	0x01000007
#define DXMD_DIRECT_GO		0x00000007
// The SH-2's DMAC, channel 0 (SH7604 manual, 9.2): CHCR's source increments, the destination stays, words,
// auto-request, cycle-steal.
#define SH_SAR0			0xFFFFFF80UL
#define SH_DAR0			0xFFFFFF84UL
#define SH_TCR0			0xFFFFFF88UL
#define SH_CHCR0		0xFFFFFF8CUL
#define SH_DMAOR		0xFFFFFFB0UL
#define CHCR_GO			((1UL << 12) | (1UL << 10) | (1UL << 9) | 1UL)
#define CHCR_TE			0x2UL

enum { L_CPU, L_FIRST, L_CPU_WRITES, L_SCU_WRITES, L_SH_WRITES, L_ROWS };

static const char * const _l_names[L_ROWS] = {
	"CPU latch, entry", "list at entry", "144 CPU, list", "144 SCU DMA, list", "144 SH2 DMA, list"
};

typedef struct {
	span_t v;
	span_t h;
	span_t ticks;		// from the handler's entry to the list's start (or the CPU's latch), FRT phi/8
	uint32_t lost;		// a list or a DMA that never ended
} list_row_t;

static list_row_t _l[L_ROWS];
static uint32_t _table[6] __aligned(32);
static uint32_t _seen[2] __aligned(16);		// TVMD and EXTEN; HCNT and VCNT
static uint32_t _zeros[WRITES / 2] __aligned(16);
static volatile uint32_t _row_now;
static volatile uint32_t _field_count;

// Waits for a bit of IST to rise, the interrupt masked; false after about 4 ms.
static inline bool
_ist_wait(uint32_t bit)
{
	for (uint32_t i = 0; i < 20000; i++) {
		if ((MEMORY_READ(32, SCU(IST)) & bit) != 0) {
			return true;
		}
	}
	return false;
}

// What the V-Blank-IN's handler measures.
static inline void __always_inline
_vblank_measure(void)
{
	const uint16_t entry = cpu_frt_count_get();
	const uint32_t row = _row_now;
	list_row_t * const l = &_l[row];

	if (_field_count >= FIELDS) {
		return;
	}
	_field_count++;

	if (row == L_CPU) {
		(void)R_EXTEN;

		const uint16_t h = R_HCNT & 0x03FF;
		const uint16_t v = R_VCNT & 0x03FF;

		_span_add(&l->h, h);
		_span_add(&l->v, v);
		_span_add(&l->ticks, 0);
		return;
	}

	bool ended = true;

	switch (row) {
	case L_CPU_WRITES: {
		uint32_t n = WRITES / 8;

		do {
			volatile uint16_t * const reg = (volatile uint16_t *)VDP2_TARGET;

			*reg = 0; *reg = 0; *reg = 0; *reg = 0; *reg = 0; *reg = 0; *reg = 0; *reg = 0;
		} while (--n != 0);
		break;
	}
	case L_SCU_WRITES:
		MEMORY_WRITE(32, SCU(IST), ~(uint32_t)SCU_IC_IST_LEVEL_0_DMA_END);
		MEMORY_WRITE(32, LEVEL_REG(0, D0EN), 0x101);
		ended = _ist_wait(SCU_IC_IST_LEVEL_0_DMA_END);
		break;
	case L_SH_WRITES: {
		MEMORY_WRITE(32, SH_CHCR0, CHCR_GO);
		for (uint32_t i = 0; (MEMORY_READ(32, SH_CHCR0) & CHCR_TE) == 0; i++) {
			if (i == 20000) {
				ended = false;
				break;
			}
		}
		break;
	}
	default:
		break;
	}

	const uint16_t start = cpu_frt_count_get();

	MEMORY_WRITE(32, SCU(IST), ~(uint32_t)SCU_IC_IST_LEVEL_2_DMA_END);
	MEMORY_WRITE(32, LEVEL_REG(2, D0EN), 0x101);
	if (!_ist_wait(SCU_IC_IST_LEVEL_2_DMA_END) || !ended) {
		l->lost++;
		return;
	}

	const uint32_t counters = *(volatile uint32_t *)THRU(&_seen[1]);

	_span_add(&l->h, (counters >> 16) & 0x03FF);
	_span_add(&l->v, counters & 0x03FF);
	_span_add(&l->ticks, (uint16_t)(start - entry));
}

static void
_list_run(uint32_t row)
{
	volatile uint32_t * const t = (volatile uint32_t *)THRU(_table);

	// Two entries: TVMD and EXTEN (the read of EXTEN latches), then HCNT and VCNT; bit 31 marks the last.
	t[0] = 4;
	t[1] = PHYS(&_seen[0]);
	t[2] = PHYS(VDP2_IOREG_BASE);
	t[3] = 4;
	t[4] = PHYS(&_seen[1]);
	t[5] = PHYS(VDP2_IOREG_BASE + 0x0008) | 0x80000000UL;

	MEMORY_WRITE(32, LEVEL_REG(2, D0EN), 0);
	MEMORY_WRITE(32, LEVEL_REG(2, D0W), PHYS(_table));
	MEMORY_WRITE(32, LEVEL_REG(2, D0AD), DXAD_LIST);
	MEMORY_WRITE(32, LEVEL_REG(2, D0MD), DXMD_INDIRECT_GO);

	MEMORY_WRITE(32, LEVEL_REG(0, D0EN), 0);
	MEMORY_WRITE(32, LEVEL_REG(0, D0R), PHYS(_zeros));
	MEMORY_WRITE(32, LEVEL_REG(0, D0W), PHYS(VDP2_TARGET));
	MEMORY_WRITE(32, LEVEL_REG(0, D0C), WRITES * 2);
	MEMORY_WRITE(32, LEVEL_REG(0, D0AD), DXAD_ONE_REG);
	MEMORY_WRITE(32, LEVEL_REG(0, D0MD), DXMD_DIRECT_GO);

	_row_now = row;
	_field_count = 0;

	MEMORY_WRITE(32, SCU(IST), 0);
	MEMORY_WRITE(32, SCU(IMS), SCU_IC_MASK_ALL & ~SCU_IC_MASK_VBLANK_IN);
	while (_field_count < FIELDS) {
		cpu_intc_mask_set(15);
		// The DMAC is set outside the handler, away from the blank: only its start is inside.
		if ((row == L_SH_WRITES) && ((MEMORY_READ(32, SH_CHCR0) & CHCR_TE) != 0)) {
			MEMORY_WRITE(32, SH_CHCR0, 0);
		}
		if ((row == L_SH_WRITES) && ((MEMORY_READ(32, SH_CHCR0) & 1UL) == 0)) {
			MEMORY_WRITE(32, SH_SAR0, (uint32_t)THRU(_zeros));
			MEMORY_WRITE(32, SH_DAR0, VDP2_TARGET);
			MEMORY_WRITE(32, SH_TCR0, WRITES);
		}
		cpu_intc_mask_set(0);
	}
	cpu_intc_mask_set(15);
	MEMORY_WRITE(32, SCU(IMS), SCU_IC_MASK_ALL);
}

static void __interrupt_handler
_vblank_handler(void)
{
	_vblank_measure();
	// A source taken is held until IMS is written (scu_mask_chg 0.2.0, #280): for the next field's.
	MEMORY_WRITE(32, SCU(IMS), SCU_IC_MASK_ALL & ~SCU_IC_MASK_VBLANK_IN);
}

// ---------- The pages ----------

static void
_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static uint32_t
_mean(const span_t *s)
{
	return (s->n == 0) ? 0 : ((s->sum + (s->n / 2)) / s->n);
}

static void
_vcnt_page(uint32_t i)
{
	const vcnt_t * const v = &_vcnt[i];

	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION "  %lu/4", (unsigned long)(i + 1));
	dbgio_printf("\x1b[2;1HVCNT by runs, %s lines, 2 fields", (i == 0) ? "224" : "240");
	dbgio_printf("\x1b[3;1Hfirst last  values  ticks least-most");
	for (uint32_t r = 0; r < v->count; r++) {
		const run_t * const run = &v->runs[r];

		dbgio_printf("\x1b[%lu;1H%5u%5u%8u%8u-%u", (unsigned long)(4 + r), run->first, run->last, run->values,
		    run->least, run->most);
	}
	dbgio_printf("\x1b[17;1H%sticks: FRT phi/32, a line about 53", v->more ? "MORE RUNS. " : "");
	dbgio_printf("\x1b[18;1Hcontrol: a run from 0 past 200,");
	dbgio_printf("\x1b[19;1H52-gap to 55+gap, gap %u", v->gap);
}

static void
_h_page(void)
{
	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION "  3/4");
	dbgio_printf("\x1b[2;1HHCNT as read, 320 dots, lines 0-199");
	dbgio_printf("\x1b[3;1Hwhat             least most mean    n");
	for (uint32_t i = 0; i < H_ROWS; i++) {
		dbgio_printf("\x1b[%lu;1H%-16s%5u%5u%5lu%5lu", (unsigned long)(4 + i), _h_names[i], _h[i].least, _h[i].most,
		    (unsigned long)_mean(&_h[i]), (unsigned long)_h[i].n);
	}
	dbgio_printf("\x1b[12;1H2 latches: HCNT from one to the next");
}

static void
_l_page(void)
{
	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION "  4/4");
	dbgio_printf("\x1b[2;1HV-Blank-IN, 600 fields, least-most");
	for (uint32_t i = 0; i < L_ROWS; i++) {
		const list_row_t * const l = &_l[i];

		dbgio_printf("\x1b[%lu;1H%-18s n %lu lost %lu", (unsigned long)(4 + (i * 3)), _l_names[i],
		    (unsigned long)l->v.n, (unsigned long)l->lost);
		dbgio_printf("\x1b[%lu;1H VCNT %u-%u HCNT %u-%u (%lu)", (unsigned long)(5 + (i * 3)), l->v.least, l->v.most,
		    l->h.least, l->h.most, (unsigned long)_mean(&l->h));
		dbgio_printf("\x1b[%lu;1H ticks phi/8 to the list %u-%u", (unsigned long)(6 + (i * 3)), l->ticks.least,
		    l->ticks.most);
	}
}

static bool
_control_ok(void)
{
	const vcnt_t * const v = &_vcnt[0];
	bool display = false;

	for (uint32_t r = 0; r < v->count; r++) {
		display = display || ((v->runs[r].first == 0) && (v->runs[r].last >= 200) &&
		    (v->runs[r].least >= (LINE_TICKS_BELOW - 1 - v->gap)) &&
		    (v->runs[r].most <= (LINE_TICKS_ABOVE + 1 + v->gap)));
	}
	return display && (v->gap < GAP_MOST) && (_l[L_CPU].v.least == 224) && (_l[L_CPU].v.most == 224);
}

static void
_report(void)
{
	for (uint32_t i = 0; i < 2; i++) {
		(void)printf("line gap %s %u\n", (i == 0) ? "224" : "240", _vcnt[i].gap);
		for (uint32_t r = 0; r < _vcnt[i].count; r++) {
			const run_t * const run = &_vcnt[i].runs[r];

			(void)printf("line vcnt %s run %u %u %u %u %u\n", (i == 0) ? "224" : "240", run->first, run->last,
			    run->values, run->least, run->most);
		}
	}
	for (uint32_t i = 0; i < H_ROWS; i++) {
		(void)printf("line h %lu %s: %u %u %lu %lu\n", (unsigned long)i, _h_names[i], _h[i].least, _h[i].most,
		    (unsigned long)_mean(&_h[i]), (unsigned long)_h[i].n);
	}
	for (uint32_t i = 0; i < L_ROWS; i++) {
		(void)printf("line list %lu %s: v %u %u h %u %u ticks %u %u n %lu lost %lu\n", (unsigned long)i,
		    _l_names[i], _l[i].v.least, _l[i].v.most, _l[i].h.least, _l[i].h.most, _l[i].ticks.least, _l[i].ticks.most,
		    (unsigned long)_l[i].v.n, (unsigned long)_l[i].lost);
	}
	(void)printf("line done control %s\n", _control_ok() ? "OK" : "FAIL");
}

static void
_res_set(vdp2_tvmd_vert_t vert)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, vert);
	_show();
	vdp2_tvmd_vblank_in_next_wait(4);
}

static void
_status(const char *what)
{
	dbgio_printf("\x1b[1;1H" VERSION "  running %s   ", what);
	_show();
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);
	for (uint32_t i = 0; i < 2; i++) {
		_res_set((i == 0) ? VDP2_TVMD_VERT_224 : VDP2_TVMD_VERT_240);
		_status("VCNT");
		cpu_intc_mask_set(15);
		_vcnt_record(&_vcnt[i]);
		cpu_intc_mask_set(cpu_mask);
	}
	_res_set(VDP2_TVMD_VERT_224);

	_status("HCNT");
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(15);
	_h_run();

	// The handlers go on the SH-2's own vectors: no BIOS dispatcher between the request and the first instruction.
	MEMORY_WRITE(32, SH_DMAOR, 1);
	for (uint32_t row = 0; row < L_ROWS; row++) {
		scu_ic_mask_set(scu_mask);
		cpu_intc_mask_set(cpu_mask);
		_status(_l_names[row]);
		scu_ic_mask_set(SCU_IC_MASK_ALL);
		cpu_intc_mask_set(15);

		// Only while the row runs: Janus's own V-Blank-IN handler is what a sync waits for.
		const cpu_intc_ihr_t janus_ihr = cpu_intc_ihr_get((cpu_intc_interrupt_t)SCU_IC_INTERRUPT_VBLANK_IN);

		cpu_intc_ihr_set((cpu_intc_interrupt_t)SCU_IC_INTERRUPT_VBLANK_IN, _vblank_handler);
		_list_run(row);
		cpu_intc_ihr_set((cpu_intc_interrupt_t)SCU_IC_INTERRUPT_VBLANK_IN, janus_ihr);
	}
	scu_ic_mask_set(scu_mask);
	cpu_intc_mask_set(cpu_mask);

	_report();

	for (;;) {
		_vcnt_page(0);
		_show();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		_vcnt_page(1);
		_show();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		_h_page();
		_show();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		_l_page();
		_show();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
