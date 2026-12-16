/**
 *    Name:         main.c
 *    Description:  The SCU DMA destination off a long word disc (#830). Each case copies 1 to 8 bytes from VDP2 VRAM
 *                  to work RAM-H with the SCU's level 2, the read address adding 4 and the write address 2 (D2AD
 *                  0101H), as #773's probe did on the console, and reads back the 12 bytes from the destination's
 *                  long word, the rest of its slot a guard. The console's known answers are the controls: onto a long
 *                  word, 1 to 4 bytes arrive whole and 8 bytes leave the source's bytes 4 to 7 over the first four
 *                  with the next long word kept (#785). The other cases ask what is not known: a destination 1 to 3
 *                  bytes past a long word with a source on one and off one, what lands in the bytes of its long word
 *                  before the asked address, and more than one long word from such a destination; two cases repeat a
 *                  control and #830's row in direct mode. Each row says whether the bytes are the native emulator's.
 *                  Shown on the screen for a console photo.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#define VERSION			"scu_dma_off 0.1.0 (#830)"

// ---------- The screen (intback_display's escapes, #426) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define CLEAR_LINE		"\x1b[2K"
#define ROW_AT			"\x1b[%lu;1H"
#define CONTROL_ROW		2
#define HEAD_ROW		3
#define FIRST_ROW		4
#define LEGEND_ROW		(FIRST_ROW + CASE_COUNT + 1)
#define STATUS_ROW		28

// ---------- The SCU (SCU User's Manual ST-097-R5, third version, 1994) ----------
// A level's registers, SCU_LEVEL_STRIDE apart from level 0's (Table 3.1, p. 40): DxR, DxW, DxC, DxAD, DxEN, DxMD.
#define SCU_LEVEL_STRIDE	0x20
#define SCU_LEVEL_REG(l, r)	SCU((r) + ((uint32_t)(l) * SCU_LEVEL_STRIDE))
// DxAD: DxRA, bit 8, 1 adds 4 bytes to the read address (Table 3.2, p. 43); DxWA, bits 2-0, 001B adds 2 bytes
// (Table 3.3, p. 43). 0101H is what #773's probe ran on the console.
#define DXAD_RA_4		0x100
#define DXAD_WA_2		0x001
#define DXAD_CASE		(DXAD_RA_4 | DXAD_WA_2)
// DxEN: DxEN, bit 8, enables the level; DxGO, bit 0, starts it when the start factor is 111B (p. 45).
#define DXEN_GO			0x101
#define DXEN_OFF		0x000
// DxMD: DxMOD, bit 24, 1 indirect; DxFT2-0 111B, started by DxGO (p. 46, Table 3.4). The update bits stay 0.
#define DXMD_INDIRECT		0x01000000
#define DXMD_FT_GO		0x00000007
// The indirect table's entry, as the bulletin's item 25 gives it: byte number, write address, read address, and
// bit 31 of the read address marks the last entry. Item 25 asks the table to start on a boundary of its size's
// power of two: one entry of 12 bytes, 16.
#define IND_END			0x80000000UL
#define IND_ALIGN		16
#define IND_WORDS		3
// Level 2, as #773's probe: Janus's VDP sync runs its own transfers on levels 0 and 1 (scu/bus/b/vdp/vdp_sync.c).
#define LEVEL_CASE		2
// Level 2's end interrupt: IMS bit 9 and vector 49H (Table 2.1, p. 27; Figure 3.21, p. 57), as Janus names them
#define IMS_CASE_END		SCU_IC_MASK_LEVEL_2_DMA_END
#define IST_CASE_END		SCU_IC_IST_LEVEL_2_DMA_END
#define VEC_CASE_END		SCU_IC_INTERRUPT_LEVEL_2_DMA_END
// The CPU's interrupt mask during a case: open, IMS lets only level 2's end in.
#define MASK_NONE		0

// ---------- The memories ----------
// The SCU's DMA addresses are the physical ones, bits 26-0 (p. 41): the cache-through alias's bit 29 is not sent.
#define PHYS(a)			((uint32_t)(a) & 0x07FFFFFFUL)
// The CPU fills and reads the slots through the cache-through alias, so what it reads is what the DMA left.
#define THRU(a)			((uint32_t)(a) | CPU_CACHE_THROUGH)
// The source: VDP2 VRAM bank A0 at 10000H, apart from dbgio's bank B1 (kernel/dbgio/dbgio.h) and the back colour,
// as scu_dma_illegal's; SRC_BYTES of it, byte i reading SRC_FIRST + i, so a byte tells which source byte it is.
#define V2_SRC			VDP2_VRAM(0x10000)
#define SRC_BYTES		16
#define SRC_FIRST		0x10
// The destination: a slot of SLOT_BYTES in work RAM-H per case, all GUARD (no source byte is A5H), the case's long
// word at SLOT_DST in it; the transfer's destination is that long word plus the case's offset. WINDOW_BYTES from
// the long word are shown; the bytes before it and after the window are checked to have kept the guard.
#define SLOT_BYTES		32
#define SLOT_DST		8
#define WINDOW_BYTES		12
#define WINDOW_LONGS		(WINDOW_BYTES / 4)
#define GUARD			0xA5
#define LONG_BYTES		4
// The write address's add with DxWA 001B, in bytes (Table 3.3, p. 43)
#define WRITE_ADD		2

// ---------- The timing ----------
// FRT at the CPU clock / 8: 16 bits are 524,288 cycles, ~20 ms at 26.8 MHz.
#define FRT_DIV			CPU_FRT_CLOCK_DIV_8
// A case gives up after TIMEOUT_TICKS (~18 ms; scu_dma_illegal's 64 bytes took 27 ticks on the console, interrupt
// included), and once the end came waits AFTER_TICKS more before it reads the slot.
#define TIMEOUT_TICKS		60000
#define AFTER_TICKS		4000
// Each case runs REPEATS times, interleaved; the row shows the first and flags a repeat that differs.
#define REPEATS			2

// A row's flags, shown as letters
#define FLAG_TIMEOUT		0x01	// 'T': the end interrupt never came
#define FLAG_GUARD		0x02	// 'G': a guard byte outside the window changed
#define FLAG_VARIES		0x04	// 'V': a repeat read other bytes
#define FLAG_MANY		0x08	// 'M': more than one end interrupt
#define FLAG_LETTERS		"TGVM"

// ---------- The cases ----------
typedef struct off_case {
	const char *name;
	uint8_t src_off;	// bytes past a long word, in VDP2 VRAM
	uint8_t dst_off;	// bytes past a long word, in work RAM-H
	uint8_t count;		// bytes copied
	bool indirect;		// through a one-entry table, as #773's probe; or direct
	bool control;		// its answer is the console's (#785): the control line checks it
} off_case_t;

static const off_case_t _cases[] = {
	{ "a2",  0, 0, 2, true,  true  },	// #785: 1 to 4 bytes onto a long word arrive whole
	{ "a8",  0, 0, 8, true,  true  },	// #785: bytes 4 to 7 over 0 to 3, the next long word kept
	{ "o22", 2, 2, 2, true,  false },	// #830's row: both 2 past (the console's source was VDP2's vertical counter)
	{ "o02", 0, 2, 2, true,  false },	// the destination off, the source on a long word
	{ "o20", 2, 0, 2, true,  false },	// the source off, the destination on
	{ "o01", 0, 1, 1, true,  false },	// one byte, 1 past
	{ "o03", 0, 3, 1, true,  false },	// one byte, 3 past
	{ "o24", 2, 2, 4, true,  false },	// a whole long word from 2 past
	{ "o04", 0, 2, 4, true,  false },	// the same from a source on a long word
	{ "o26", 2, 2, 6, true,  false },	// more than one long word from 2 past
	{ "o08", 0, 2, 8, true,  false },	// two long words from a source on a long word
	{ "d8",  0, 0, 8, false, false },	// direct: a8's copy
	{ "d22", 2, 2, 2, false, false },	// direct: o22's copy
};

#define CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))

typedef struct off_run {
	uint8_t window[WINDOW_BYTES];	// the slot's bytes from its long word, after the transfer
	uint8_t ends;			// level 2 end interrupts taken
	uint8_t flags;
} off_run_t;

static off_run_t _runs[CASE_COUNT][REPEATS];

static uint8_t _slots[CASE_COUNT][SLOT_BYTES] __aligned(16);
static uint32_t _table[IND_WORDS] __aligned(IND_ALIGN);

static volatile uint8_t _ends;

// Whether the source read back as written: the control line's first check
static bool _source_ok;

static void
_end_handler(void)
{
	if (_ends < 0xFF) {
		_ends++;
	}
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// The case and repeat in progress, on the status row, shown before the case: a hang shows where it is.
static void
_status(const char *name, uint32_t r)
{
	dbgio_printf(ROW_AT CLEAR_LINE "%s rep %lu", (unsigned long)STATUS_ROW, name, (unsigned long)r);
	_screen_show();
}

// The source pattern, written by the CPU a long word at a time and read back
static void
_source_fill(void)
{
	volatile uint32_t * const p = (volatile uint32_t *)V2_SRC;

	_source_ok = true;
	for (uint32_t i = 0; i < (SRC_BYTES / LONG_BYTES); i++) {
		const uint32_t b = SRC_FIRST + (i * LONG_BYTES);
		const uint32_t v = (b << 24) | ((b + 1) << 16) | ((b + 2) << 8) | (b + 3);

		p[i] = v;
		if (p[i] != v) {
			_source_ok = false;
		}
	}
}

// What the native emulator gives (#830's rule, emu/src/system_bus/system_bus.cpp's _scuDmaStep): `window` relative to
// the slot's long word D, all GUARD first; then for each long word k of the copy (k = 0 while 4k < count), its
// address a = D + dst_off + WRITE_ADD * k, written at a for k = 0 and at a rounded down to a multiple of 4 after it,
// its bytes b = 0 to min(4, count - 4k) - 1 being the source's bytes SRC_FIRST + src_off + 4k + b; a byte outside the
// window is not kept.
static void
_native_window(const off_case_t *c, uint8_t *window)
{
	for (uint32_t i = 0; i < WINDOW_BYTES; i++) {
		window[i] = GUARD;
	}

	const uint32_t count = c->count;

	for (uint32_t k = 0; (k * LONG_BYTES) < count; k++) {
		const uint32_t a = c->dst_off + (WRITE_ADD * k);
		const uint32_t base = (k == 0) ? a : (a & ~(LONG_BYTES - 1));
		const uint32_t nb = count - (k * LONG_BYTES);
		const uint32_t len = (nb < LONG_BYTES) ? nb : LONG_BYTES;

		for (uint32_t b = 0; b < len; b++) {
			const uint32_t pos = base + b;

			if (pos < WINDOW_BYTES) {
				window[pos] = (uint8_t)(SRC_FIRST + c->src_off + (k * LONG_BYTES) + b);
			}
		}
	}
}

// Writes level 2's registers for the case and sets DxGO
static void
_start(const off_case_t *c, uint32_t src, uint32_t dst)
{
	MEMORY_WRITE(32, SCU_LEVEL_REG(LEVEL_CASE, D0EN), DXEN_OFF);
	if (c->indirect) {
		volatile uint32_t * const t = (volatile uint32_t *)THRU((uint32_t)_table);

		t[0] = c->count;
		t[1] = PHYS(dst);
		t[2] = PHYS(src) | IND_END;
		MEMORY_WRITE(32, SCU_LEVEL_REG(LEVEL_CASE, D0R), 0);
		MEMORY_WRITE(32, SCU_LEVEL_REG(LEVEL_CASE, D0W), PHYS(_table));
		MEMORY_WRITE(32, SCU_LEVEL_REG(LEVEL_CASE, D0C), 0);
		MEMORY_WRITE(32, SCU_LEVEL_REG(LEVEL_CASE, D0MD), DXMD_INDIRECT | DXMD_FT_GO);
	} else {
		MEMORY_WRITE(32, SCU_LEVEL_REG(LEVEL_CASE, D0R), PHYS(src));
		MEMORY_WRITE(32, SCU_LEVEL_REG(LEVEL_CASE, D0W), PHYS(dst));
		MEMORY_WRITE(32, SCU_LEVEL_REG(LEVEL_CASE, D0C), c->count);
		MEMORY_WRITE(32, SCU_LEVEL_REG(LEVEL_CASE, D0MD), DXMD_FT_GO);
	}
	MEMORY_WRITE(32, SCU_LEVEL_REG(LEVEL_CASE, D0AD), DXAD_CASE);

	_ends = 0;
	cpu_frt_count_set(0);
	MEMORY_WRITE(32, SCU_LEVEL_REG(LEVEL_CASE, D0EN), DXEN_GO);
}

// Waits for the end interrupt and AFTER_TICKS more, or TIMEOUT_TICKS: whether it came.
static bool
_wait(void)
{
	uint16_t first = 0;
	bool came = false;

	for (;;) {
		const uint16_t now = cpu_frt_count_get();

		if (!came && (_ends != 0)) {
			came = true;
			first = now;
		}
		if (came && ((uint16_t)(now - first) >= AFTER_TICKS)) {
			return true;
		}
		if (now >= TIMEOUT_TICKS) {
			return came;
		}
	}
}

// One run of a case: the slot all GUARD, the transfer, the window and the guard read back.
// IST's level 2 end bit goes to 0 first (write 0 resets, Table 3.8 p. 59), before the start and never during it.
//? The bulletin's item 07 prohibits writing IST: "the bit that should be raised [...] is sometimes not raised"; the
//? end is counted by its handler, and a lost one shows as T.
static void
_case_run(uint32_t k, off_run_t *run)
{
	const off_case_t * const c = &_cases[k];
	volatile uint8_t * const slot = (volatile uint8_t *)THRU((uint32_t)_slots[k]);

	for (uint32_t i = 0; i < SLOT_BYTES; i++) {
		slot[i] = GUARD;
	}

	const uint32_t src = V2_SRC + c->src_off;
	const uint32_t dst = (uint32_t)_slots[k] + SLOT_DST + c->dst_off;

	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();
	const scu_ic_ihr_t saved_end = scu_ic_ihr_get(VEC_CASE_END);

	scu_ic_ihr_set(VEC_CASE_END, _end_handler);
	scu_ic_status_chg(~IST_CASE_END, 0);
	scu_ic_mask_set(SCU_IC_MASK_ALL & ~IMS_CASE_END);
	cpu_intc_mask_set(MASK_NONE);

	_start(c, src, dst);
	const bool came = _wait();

	scu_ic_mask_set(scu_mask);
	cpu_intc_mask_set(cpu_mask);
	scu_ic_ihr_set(VEC_CASE_END, saved_end);
	MEMORY_WRITE(32, SCU_LEVEL_REG(LEVEL_CASE, D0EN), DXEN_OFF);

	run->ends = _ends;
	run->flags = 0;
	if (!came) {
		run->flags |= FLAG_TIMEOUT;
	}
	if (run->ends > 1) {
		run->flags |= FLAG_MANY;
	}

	for (uint32_t i = 0; i < WINDOW_BYTES; i++) {
		run->window[i] = slot[SLOT_DST + i];
	}
	for (uint32_t i = 0; i < SLOT_BYTES; i++) {
		const bool shown = (i >= SLOT_DST) && (i < (SLOT_DST + WINDOW_BYTES));

		if (!shown && (slot[i] != GUARD)) {
			run->flags |= FLAG_GUARD;
		}
	}
}

static void
_measure(void)
{
	_source_fill();

	// Interleaved: each repeat runs every case once
	for (uint32_t r = 0; r < REPEATS; r++) {
		for (uint32_t k = 0; k < CASE_COUNT; k++) {
			_status(_cases[k].name, r);
			_case_run(k, &_runs[k][r]);
		}
	}
}

// ---------- The page ----------

static void
_flags_text(uint8_t flags, char *text)
{
	static const char letters[] = FLAG_LETTERS;
	uint32_t n = 0;

	for (uint32_t bit = 0; letters[bit] != '\0'; bit++) {
		if ((flags & (1U << bit)) != 0) {
			text[n++] = letters[bit];
		}
	}
	text[n] = '\0';
}

// The window's long word i, big-endian, as the row prints it
static uint32_t
_window_long(const uint8_t *window, uint32_t i)
{
	const uint8_t * const b = &window[i * LONG_BYTES];

	return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | (uint32_t)b[3];
}

// One case's row, at `row`: <name, 4 wide> <src_off><dst_off><count> <the window's three long words, %08lx each>
// <'n' if the first repeat's window equals _native_window's, 'x' if not><flags>. The flags are the OR of every
// repeat's, plus FLAG_VARIES when a repeat's window differs from the first's. Every value cast to unsigned long for
// %lu and %lx; the text built with dbgio_printf(ROW_AT ...), as _status does.
static void
_row(uint32_t row, uint32_t k)
{
	const off_case_t * const c = &_cases[k];
	uint8_t expected[WINDOW_BYTES];
	uint8_t flags = 0;
	char ft[8];

	_native_window(c, expected);
	for (uint32_t r = 0; r < REPEATS; r++) {
		const off_run_t * const run = &_runs[k][r];

		flags |= run->flags;
		for (uint32_t i = 0; i < WINDOW_BYTES; i++) {
			if (run->window[i] != _runs[k][0].window[i]) {
				flags |= FLAG_VARIES;
			}
		}
	}

	char nf = 'x';
	bool native = true;

	for (uint32_t i = 0; i < WINDOW_BYTES; i++) {
		if (_runs[k][0].window[i] != expected[i]) {
			native = false;
			break;
		}
	}
	if (native) {
		nf = 'n';
	}

	_flags_text(flags, ft);

	dbgio_printf(ROW_AT "%-4s %u%u%u %08lx %08lx %08lx %c%s",
		(unsigned long)row, c->name,
		(unsigned int)c->src_off, (unsigned int)c->dst_off, (unsigned int)c->count,
		(unsigned long)_window_long(_runs[k][0].window, 0),
		(unsigned long)_window_long(_runs[k][0].window, 1),
		(unsigned long)_window_long(_runs[k][0].window, 2),
		nf, ft);
}

// The control line, at CONTROL_ROW: "control OK: <bad> of <n> off" or "control FAIL: ...". Counted: the source read
// back (_source_ok, 1 check); for every case whose `control` is true, every repeat (1 check a repeat): its window
// equal to _native_window's, and no FLAG_TIMEOUT, FLAG_GUARD or FLAG_MANY in it.
// The native's window is the console's answer there (#785).
static void
_control(void)
{
	uint32_t checks = 0;
	uint32_t bad = 0;

	if (!_source_ok) {
		bad++;
	}
	checks++;

	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		if (!_cases[k].control) {
			continue;
		}
		uint8_t native[WINDOW_BYTES];
		_native_window(&_cases[k], native);

		for (uint32_t r = 0; r < REPEATS; r++) {
			const off_run_t *run = &_runs[k][r];
			bool ok = true;

			for (uint32_t i = 0; i < WINDOW_BYTES; i++) {
				if (run->window[i] != native[i]) {
					ok = false;
					break;
				}
			}
			if ((run->flags & (FLAG_TIMEOUT | FLAG_GUARD | FLAG_MANY)) != 0) {
				ok = false;
			}
			if (!ok) {
				bad++;
			}
			checks++;
		}
	}

	dbgio_printf(ROW_AT "%s: %lu of %lu off", (unsigned long)CONTROL_ROW,
		(bad == 0) ? "control OK" : "control FAIL",
		(unsigned long)bad, (unsigned long)checks);
}

static void
_page(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	_control();
	dbgio_printf(ROW_AT "case sdn D+0      D+4      D+8     nf", (unsigned long)HEAD_ROW);

	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		_row(FIRST_ROW + k, k);
	}

	// The columns, in 40 characters: s the source's bytes past a long word, d the destination's, n the count; the
	// window from the destination's long word D, A5 the guard; n the native's bytes, x not
	dbgio_printf(ROW_AT "sdn: src off, dst off, count; A5 guard", (unsigned long)LEGEND_ROW);
	dbgio_printf(ROW_AT "n native x not; T time G guard V vary", (unsigned long)(LEGEND_ROW + 1));
	dbgio_printf(ROW_AT "M many ends; a on a long word, d direct", (unsigned long)(LEGEND_ROW + 2));
	dbgio_printf(ROW_AT CLEAR_LINE "complete!", (unsigned long)STATUS_ROW);
}

// ---------- Entry ----------

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	cpu_frt_init(FRT_DIV);

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	_measure();

	_page();
	_screen_show();

	for (;;) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
