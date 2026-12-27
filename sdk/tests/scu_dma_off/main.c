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
 *                  0.2.0 (cheviman/saturn-chevoz#278, #288): page 1 is 0.1.0's, run as it was. Pages 2 on ask what
 *                  #281's rule leaves as //?: the other levels and modes, 12 and 16 bytes, a destination 1 and 3 past
 *                  a long word with bytes past it, other sources (VDP1 VRAM, sound RAM, a RAM cartridge on the
 *                  A-bus), DxWA 000B and 011B, the write address the update bit leaves, and DxWA 010B's exact copy as
 *                  the control. Their rows are the destination's 32 bytes from its long word, the guard A5H, with no
 *                  native prediction on the disc; each goes over the SCI too. The pages turn every 8 s.
 *    Version:      0.2.0
 *    Created:      16-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdio.h>

#define VERSION			"scu_dma_off 0.2.0 (#830, #278)"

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
// Fields a page stays on the screen
#define PAGE_FIELDS		480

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

	(void)printf("dma_off %s %08lx %08lx %08lx %c%s\n", c->name,
		(unsigned long)_window_long(_runs[k][0].window, 0),
		(unsigned long)_window_long(_runs[k][0].window, 1),
		(unsigned long)_window_long(_runs[k][0].window, 2), nf, ft);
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

// ---------- 0.2.0: what #281's rule leaves open (cheviman/saturn-chevoz#278) ----------

#define MORE_SLOT_BYTES		64
#define MORE_SLOT_DST		16
#define MORE_WINDOW		32
#define MORE_SRC_BYTES		64
// Each source holds the bytes of page 1's pattern: byte i reads SRC_FIRST + i.
#define V2_MORE_SRC		(V2_SRC + 0x100)
#define VDP1_SRC		0x25C60000UL
#define SOUND_SRC		0x25A70000UL	// sound RAM's last 64 KB, with no program of ours in it
#define CART_SRC		0x22400000UL
#define CART_ID_AT		0x24FFFFFFUL
// DxWA, bits 2-0: 000B no add, 001B 2 bytes, 010B 4 bytes, 011B 8 bytes (Table 3.3, p. 43)
#define WA_0			0
#define WA_2			1
#define WA_4			2
#define WA_8			3
#define DXMD_WUP		0x00000100UL	// the write address update bit, DxWUP (p. 46)
// The second transfer of an update case: no new DxW, from the source 8 bytes on.
#define SECOND_COUNT		4
#define SECOND_FROM		8

enum { SRC_V2, SRC_V1, SRC_SND, SRC_CART };

typedef struct more_case {
	const char *name;
	uint8_t level;
	bool indirect;
	uint8_t src;
	uint8_t src_off;
	uint8_t dst_off;
	uint8_t count;
	uint8_t wa;
	bool update;		// direct mode: DxW read after, and a second transfer that writes no DxW
} more_case_t;

static const more_case_t _more[] = {
	// The controls first: DxWA 010B writes exactly what was asked.
	{ "c08", 2, false, SRC_V2, 0, 0,  8, WA_4, false },
	{ "c16", 2, false, SRC_V2, 0, 0, 16, WA_4, false },
	// The other levels and modes
	{ "l0d", 0, false, SRC_V2, 0, 0,  8, WA_2, false },
	{ "l1d", 1, false, SRC_V2, 0, 0,  8, WA_2, false },
	{ "l0i", 0, true,  SRC_V2, 0, 0,  8, WA_2, false },
	{ "l1i", 1, true,  SRC_V2, 0, 0,  8, WA_2, false },
	{ "l0o", 0, false, SRC_V2, 2, 2,  8, WA_2, false },
	{ "l1o", 1, false, SRC_V2, 0, 1,  2, WA_2, false },
	// 12 and 16 bytes, on a long word and 2 past one
	{ "d12", 2, false, SRC_V2, 0, 0, 12, WA_2, false },
	{ "d16", 2, false, SRC_V2, 0, 0, 16, WA_2, false },
	{ "i12", 2, true,  SRC_V2, 0, 0, 12, WA_2, false },
	{ "i16", 2, true,  SRC_V2, 0, 0, 16, WA_2, false },
	{ "e12", 2, true,  SRC_V2, 0, 2, 12, WA_2, false },
	{ "e16", 2, true,  SRC_V2, 0, 2, 16, WA_2, false },
	// 1 and 3 past a long word, with bytes past that long word
	{ "p16", 2, true,  SRC_V2, 0, 1,  6, WA_2, false },
	{ "p36", 2, true,  SRC_V2, 0, 3,  6, WA_2, false },
	{ "p18", 2, true,  SRC_V2, 0, 1,  8, WA_2, false },
	{ "p38", 2, true,  SRC_V2, 0, 3,  8, WA_2, false },
	// Other sources
	{ "v18", 2, false, SRC_V1, 0, 0,  8, WA_2, false },
	{ "v1o", 2, false, SRC_V1, 2, 2,  8, WA_2, false },
	{ "snd", 2, false, SRC_SND, 0, 0, 8, WA_2, false },
	{ "cs0", 2, false, SRC_CART, 0, 0, 8, WA_2, false },
	{ "cso", 2, false, SRC_CART, 0, 2, 8, WA_2, false },
	// Other adds into work RAM-H
	{ "w00", 2, false, SRC_V2, 0, 0,  8, WA_0, false },
	{ "w18", 2, false, SRC_V2, 0, 0, 16, WA_8, false },
	{ "w1o", 2, false, SRC_V2, 0, 2, 16, WA_8, false },
	// The write address the update bit leaves
	{ "u8",  2, false, SRC_V2, 0, 0,  8, WA_2, true  },
	{ "u6",  2, false, SRC_V2, 0, 0,  6, WA_2, true  },
	{ "u8o", 2, false, SRC_V2, 0, 2,  8, WA_2, true  },
	{ "u8c", 2, false, SRC_V2, 0, 0,  8, WA_4, true  },
};

#define MORE_COUNT		(sizeof(_more) / sizeof(_more[0]))

typedef struct more_run {
	uint8_t window[MORE_WINDOW];
	uint32_t dxw[2];	// DxW read after the first and the second transfer (update cases)
	uint8_t flags;
	bool none;		// no source: no RAM cartridge
} more_run_t;

static more_run_t _more_runs[MORE_COUNT];
static uint8_t _more_slots[MORE_COUNT][MORE_SLOT_BYTES] __aligned(16);
static bool _cart;

static const struct {
	scu_ic_interrupt_t vector;
	uint32_t ims;
	uint32_t ist;
} _ends_of[3] = {
	{ SCU_IC_INTERRUPT_LEVEL_0_DMA_END, SCU_IC_MASK_LEVEL_0_DMA_END, SCU_IC_IST_LEVEL_0_DMA_END },
	{ SCU_IC_INTERRUPT_LEVEL_1_DMA_END, SCU_IC_MASK_LEVEL_1_DMA_END, SCU_IC_IST_LEVEL_1_DMA_END },
	{ SCU_IC_INTERRUPT_LEVEL_2_DMA_END, SCU_IC_MASK_LEVEL_2_DMA_END, SCU_IC_IST_LEVEL_2_DMA_END },
};

static uint32_t
_more_src(uint8_t src)
{
	switch (src) {
	case SRC_V1:
		return VDP1_SRC;
	case SRC_SND:
		return SOUND_SRC;
	case SRC_CART:
		return CART_SRC;
	default:
		return V2_MORE_SRC;
	}
}

static void
_more_sources_fill(void)
{
	const uint8_t id = MEMORY_READ(8, CART_ID_AT);

	_cart = (id == 0x5A) || (id == 0x5C);
	if (_cart) {
		// The A-bus timing Sega's bulletin gives a RAM cartridge (ASR0, AREF)
		MEMORY_WRITE(32, SCU(ASR0), 0x23301FF0UL);
		MEMORY_WRITE(32, SCU(AREF), 0x00000013UL);
	}
	for (uint32_t s = SRC_V2; s <= SRC_CART; s++) {
		if ((s == SRC_CART) && !_cart) {
			continue;
		}
		const uint32_t at = _more_src(s);
		volatile uint32_t * const p = (volatile uint32_t *)at;

		for (uint32_t i = 0; i < (MORE_SRC_BYTES / LONG_BYTES); i++) {
			const uint32_t b = SRC_FIRST + (i * LONG_BYTES);

			p[i] = (b << 24) | ((b + 1) << 16) | ((b + 2) << 8) | (b + 3);
		}
	}
}

// Starts the level and waits for its end; false if it never came.
static bool
_more_go(uint8_t level)
{
	_ends = 0;
	cpu_frt_count_set(0);
	MEMORY_WRITE(32, SCU_LEVEL_REG(level, D0EN), DXEN_GO);
	return _wait();
}

static void
_more_run(uint32_t k, more_run_t *run)
{
	const more_case_t * const c = &_more[k];
	volatile uint8_t * const slot = (volatile uint8_t *)THRU((uint32_t)_more_slots[k]);

	run->flags = 0;
	run->none = (c->src == SRC_CART) && !_cart;
	if (run->none) {
		return;
	}
	for (uint32_t i = 0; i < MORE_SLOT_BYTES; i++) {
		slot[i] = GUARD;
	}

	const uint32_t src = _more_src(c->src) + c->src_off;
	const uint32_t dst = (uint32_t)_more_slots[k] + MORE_SLOT_DST + c->dst_off;
	const uint32_t l = c->level;

	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();
	const scu_ic_ihr_t saved_end = scu_ic_ihr_get(_ends_of[l].vector);

	scu_ic_ihr_set(_ends_of[l].vector, _end_handler);
	scu_ic_status_chg(~_ends_of[l].ist, 0);
	scu_ic_mask_set(SCU_IC_MASK_ALL & ~_ends_of[l].ims);
	cpu_intc_mask_set(MASK_NONE);

	MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0EN), DXEN_OFF);
	if (c->indirect) {
		volatile uint32_t * const t = (volatile uint32_t *)THRU((uint32_t)_table);

		t[0] = c->count;
		t[1] = PHYS(dst);
		t[2] = PHYS(src) | IND_END;
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0R), 0);
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0W), PHYS(_table));
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0C), 0);
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0MD), DXMD_INDIRECT | DXMD_FT_GO);
	} else {
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0R), PHYS(src));
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0W), PHYS(dst));
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0C), c->count);
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0MD), DXMD_FT_GO | (c->update ? DXMD_WUP : 0));
	}
	MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0AD), DXAD_RA_4 | c->wa);

	bool came = _more_go(l);

	run->dxw[0] = 0;
	run->dxw[1] = 0;
	if (c->update) {
		//? Table 3.1 gives the level's registers for writing; what a read answers is the console's to say.
		run->dxw[0] = MEMORY_READ(32, SCU_LEVEL_REG(l, D0W));
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0EN), DXEN_OFF);
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0R), PHYS(src + SECOND_FROM));
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0C), SECOND_COUNT);
		came = _more_go(l) && came;
		run->dxw[1] = MEMORY_READ(32, SCU_LEVEL_REG(l, D0W));
	}

	scu_ic_mask_set(scu_mask);
	cpu_intc_mask_set(cpu_mask);
	scu_ic_ihr_set(_ends_of[l].vector, saved_end);
	MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0EN), DXEN_OFF);

	if (!came) {
		run->flags |= FLAG_TIMEOUT;
	}
	for (uint32_t i = 0; i < MORE_WINDOW; i++) {
		run->window[i] = slot[MORE_SLOT_DST + i];
	}
	for (uint32_t i = 0; i < MORE_SLOT_BYTES; i++) {
		if (((i < MORE_SLOT_DST) || (i >= (MORE_SLOT_DST + MORE_WINDOW))) && (slot[i] != GUARD)) {
			run->flags |= FLAG_GUARD;
		}
	}
}

// DxWA 010B's controls: the source's bytes exactly, the guard after them.
static bool
_more_exact(uint32_t k)
{
	for (uint32_t i = 0; i < MORE_WINDOW; i++) {
		const uint8_t want = (i < _more[k].count) ? (uint8_t)(SRC_FIRST + i) : GUARD;

		if (_more_runs[k].window[i] != want) {
			return false;
		}
	}
	return _more_runs[k].flags == 0;
}

#define MORE_FIRST_ROW		3
#define MORE_LAST_ROW		27

static uint32_t
_more_lines(uint32_t k)
{
	return _more[k].update ? 3 : 2;
}

// The page (1 on) and row of case k.
static uint32_t
_more_place(uint32_t k, uint32_t *row)
{
	uint32_t page = 1;
	uint32_t r = MORE_FIRST_ROW;

	for (uint32_t i = 0; i <= k; i++) {
		if ((r + _more_lines(i)) > (MORE_LAST_ROW + 1)) {
			page++;
			r = MORE_FIRST_ROW;
		}
		*row = r;
		r += _more_lines(i);
	}
	return page;
}

static uint32_t
_more_pages(void)
{
	uint32_t row;

	return _more_place(MORE_COUNT - 1, &row);
}

static void
_more_page(uint32_t page)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION " %lu/%lu", (unsigned long)(page + 1), (unsigned long)(_more_pages() + 1));
	dbgio_printf(AT(2, 1) "name D+00..0F / flags D+10..1F");
	for (uint32_t k = 0; k < MORE_COUNT; k++) {
		const more_run_t * const run = &_more_runs[k];
		uint32_t row;
		char ft[8];

		if (_more_place(k, &row) != page) {
			continue;
		}
		if (run->none) {
			dbgio_printf(ROW_AT "%-4sno RAM cartridge", (unsigned long)row, _more[k].name);
			continue;
		}
		_flags_text(run->flags, ft);
		dbgio_printf(ROW_AT "%-4s%08lx%08lx%08lx%08lx", (unsigned long)row, _more[k].name,
		    (unsigned long)_window_long(run->window, 0), (unsigned long)_window_long(run->window, 1),
		    (unsigned long)_window_long(run->window, 2), (unsigned long)_window_long(run->window, 3));
		dbgio_printf(ROW_AT "%-4s%08lx%08lx%08lx%08lx", (unsigned long)(row + 1), ft,
		    (unsigned long)_window_long(run->window, 4), (unsigned long)_window_long(run->window, 5),
		    (unsigned long)_window_long(run->window, 6), (unsigned long)_window_long(run->window, 7));
		if (_more[k].update) {
			dbgio_printf(ROW_AT "    DxW read %08lx then %08lx", (unsigned long)(row + 2),
			    (unsigned long)run->dxw[0], (unsigned long)run->dxw[1]);
		}
	}
	dbgio_printf(ROW_AT "control c08 c16 exact: %s", (unsigned long)(MORE_LAST_ROW + 1),
	    (_more_exact(0) && _more_exact(1)) ? "OK" : "FAIL");
}

static void
_more_report(void)
{
	for (uint32_t k = 0; k < MORE_COUNT; k++) {
		const more_run_t * const run = &_more_runs[k];

		if (run->none) {
			(void)printf("dma_off %s none\n", _more[k].name);
			continue;
		}
		(void)printf("dma_off %s", _more[k].name);
		for (uint32_t i = 0; i < (MORE_WINDOW / LONG_BYTES); i++) {
			(void)printf(" %08lx", (unsigned long)_window_long(run->window, i));
		}
		(void)printf(" flags %u dxw %08lx %08lx\n", run->flags, (unsigned long)run->dxw[0],
		    (unsigned long)run->dxw[1]);
	}
	(void)printf("dma_off done control %s\n", (_more_exact(0) && _more_exact(1)) ? "OK" : "FAIL");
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
	_more_sources_fill();
	for (uint32_t k = 0; k < MORE_COUNT; k++) {
		_status(_more[k].name, 0);
		_more_run(k, &_more_runs[k]);
	}

	// Page 1 first, so its rows go out over the SCI before the last line.
	_page();
	_screen_show();
	_more_report();

	const uint32_t pages = _more_pages();

	for (;;) {
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		for (uint32_t page = 1; page <= pages; page++) {
			_more_page(page);
			_screen_show();
			vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		}
		_page();
		_screen_show();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
