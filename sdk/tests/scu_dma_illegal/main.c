/**
 *    Name:         main.c
 *    Description:  The SCU DMA-illegal disc (#286). Each case starts one SCU DMA transfer through the level's
 *                  registers and records the level's end interrupt and the DMA-illegal interrupt (IST bit 12) it
 *                  raised, the FRT ticks to the first, IST, and what its destination holds. Legal transfers are the
 *                  controls; then the transfers Sega's SCU bulletin prohibits: DxRA 0 outside the A-bus I/O area
 *                  (item 16), work RAM-L read and written (item 04), VDP2 VRAM read (item 02), the A-bus written
 *                  (item 01), and a transfer whose source and destination are on one bus.
 *                  0.2.0: the console (04-12-2026, 0.1.0's photo) raised the illegal interrupt for 0.1.0's work
 *                  RAM-H to work RAM-H "control" (no end interrupt, nothing written) and then hung in its indirect
 *                  one, HWRAM to HWRAM too: the screen goes out through Janus's own SCU DMA, which waits behind a
 *                  level that never ends. Now the controls cross buses; the direct cases (which end, by the end or the
 *                  illegal interrupt) come first; the risky ones (indirect, A-bus) last, the pad choosing which runs
 *                  first. A case that times out gets its level's DxEN cleared and a probe transfer on another level:
 *                  if the probe ends the disc goes on, if not the back screen turns red and the disc stops.
 *                  0.3.0: 0.2.0 on the console (06-12-2026) refused VDP1 to VDP2 and work RAM-L read and written too,
 *                  made the rest of the direct cases and the indirect control, and hung in i-in (indirect, work
 *                  RAM-H to work RAM-H) with no red screen: its time out never ran. Now the back colour, written by
 *                  the CPU into VDP2 VRAM (no DMA), says where a case stands: running, timed out, a handler that
 *                  keeps being called, the engine held, all done. A time-out control (c-to, a start factor that never
 *                  comes) runs the time out on a known answer, and i-in runs last.
 *                  0.4.0: 0.3.0 on the console (06-12-2026) timed c-to out as it should, made v2r-in and the A-bus
 *                  writes, and stopped in lwr-in (indirect, work RAM-L read) on magenta: the CPU never left its wait.
 *                  Now the made risky cases run as controls and one last case, the pad's choice, ends the disc: i-in
 *                  (indirect work RAM-H to work RAM-H) by default, or the indirect forms of the other refused pairs.
 *    Version:      0.4.0
 *    Created:      04-12-2026
 *    Modified:     06-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#define VERSION			"scu_dma_illegal 0.4.0 (#286)"

// ---------- The screen (intback_display's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define CLEAR_LINE		"\x1b[2K"
#define ROW_AT			"\x1b[%lu;1H"
#define HEAD_ROW		2
#define FIRST_ROW		3
#define MODE_ROW		26	// and the row above it, for the pad's choices
#define STATUS_ROW		28
// The back screen's colour lives in VDP2 VRAM at BKTA (user_init sets bank 3, 1FFFEH): written there by the CPU it
// shows without a VDP sync, which an engine that never comes back would block.
#define BACK_COLOUR_VRAM	VDP2_VRAM_ADDR(3, 0x01FFFE)
// The colours, each a step a photo can tell apart behind the yellow text (dark, no green or orange):
#define BACK_BLACK		RGB1555(1, 0, 0, 0)	// between cases
#define BACK_RUN		RGB1555(1, 16, 0, 16)	// magenta: a case's transfer started, its wait not over
#define BACK_TIMED_OUT		RGB1555(1, 12, 12, 12)	// grey: the wait timed out, DxEN cleared, the probe runs
#define BACK_STORM		RGB1555(1, 0, 8, 8)	// teal: an end or illegal handler called 255 times in one case
#define BACK_RED		RGB1555(1, 31, 0, 0)	// red: the probe never ended, the disc stopped
#define BACK_DONE		RGB1555(1, 0, 0, 16)	// blue: complete!, the control that the CPU's write shows

// ---------- The SCU (SCU User's Manual ST-097-R5, third version, 1994) ----------
// A level's registers, SCU_LEVEL_STRIDE apart from level 0's (Table 3.1, p. 40): DxR, DxW, DxC, DxAD, DxEN, DxMD.
#define SCU_LEVEL_STRIDE	0x20
#define SCU_LEVEL_REG(l, r)	SCU((r) + ((uint32_t)(l) * SCU_LEVEL_STRIDE))
// DxAD: DxRA, bit 8, 1 adds 4 bytes to the read address and 0 nothing (Table 3.2, p. 43); DxWA, bits 2-0, 001B
// adds 2 bytes and 010B 4 (Table 3.3, p. 43): 2 on the B-bus (16-bit, p. 43), 4 elsewhere.
#define DXAD_RA_4		0x100
#define DXAD_RA_0		0x000
#define DXAD_WA_2		0x001
#define DXAD_WA_4		0x002
// DxEN: DxEN, bit 8, enables the level; DxGO, bit 0, starts it when the start factor is 111B (p. 45).
#define DXEN_GO			0x101
#define DXEN_OFF		0x000
// DxMD: DxMOD, bit 24, 1 indirect; DxFT2-0 111B, started by DxGO (p. 46, Table 3.4). The update bits stay 0:
// DxR and DxW keep what the program wrote (0.1.0 on the console: DxW read back as written).
#define DXMD_INDIRECT		0x01000000
#define DXMD_FT_GO		0x00000007
// DxFT2-0 100B: started by the timer 1 interrupt (p. 46, Table 3.4), which never comes with the timers disabled
// (T1MD's TENB at 0, p. 61): the time-out control's start factor.
#define DXMD_FT_TIMER1		0x00000004
// The indirect table's entry, as the bulletin's item 25 gives it: byte number, write address, read address, and
// bit 31 of the read address marks the last entry. Item 25 asks the table to start on a boundary of its size's
// power of two: one entry of 12 bytes, 16.
#define IND_END			0x80000000UL
#define IND_ALIGN		16
#define IND_WORDS		3
// IST's bits the disc watches (p. 33, Table 3.8 p. 59): the three levels' end and the DMA-illegal.
#define IST_WATCHED		(SCU_IC_IST_LEVEL_0_DMA_END | SCU_IC_IST_LEVEL_1_DMA_END |			\
				 SCU_IC_IST_LEVEL_2_DMA_END | SCU_IC_IST_DMA_ILLEGAL)
#define IMS_WATCHED		(SCU_IC_MASK_LEVEL_0_DMA_END | SCU_IC_MASK_LEVEL_1_DMA_END |			\
				 SCU_IC_MASK_LEVEL_2_DMA_END | SCU_IC_MASK_DMA_ILLEGAL)
// The interrupt vectors of the levels' ends (Table 2.1, p. 27), as Janus names them: 4BH level 0 down to 49H.
#define VEC_END(l)		(SCU_IC_INTERRUPT_LEVEL_0_DMA_END - (l))
#define LEVEL_COUNT		3
// The levels: Janus's VDP sync, which shows the screen between cases, runs its own transfers on level 0 (VDP1) and
// level 1 (its queue, scu/bus/b/vdp/vdp_sync.c). The cases run on level 2; the probe after a time out on level 0.
#define LEVEL_CASE		2
#define LEVEL_PROBE		0

// ---------- The memories ----------
// The SCU's DMA addresses are the physical ones, bits 26-0 (p. 41): the cache-through alias's bit 29 is not sent.
#define PHYS(a)			((uint32_t)(a) & 0x07FFFFFFUL)
// The CPU reads and fills the buffers through the cache-through alias, so what it reads is what the DMA left.
#define THRU(a)			((uint32_t)(a) | CPU_CACHE_THROUGH)
// Work RAM-L: the second half of its MB, above any stack or heap a test disc has (a Janus disc's program, stack and
// heap are in work RAM-H, common/ldscripts/janus.x).
#define LW_BUF			LWRAM(0x80000)
// VDP1 VRAM: its last 64 KB, past the command tables and textures Janus's start puts at its bottom.
#define V1_BUF			VDP1_VRAM(0x70000)
// VDP2 VRAM: bank A0 at 10000H, apart from dbgio's bank B1 (kernel/dbgio/dbgio.h) and the back colour; the probe's
// destination 4 KB above.
#define V2_BUF			VDP2_VRAM(0x10000)
#define V2_PROBE		VDP2_VRAM(0x11000)
// The A-bus's dummy region, 5000000H-57FFFFFH (Figure 1.3, p. 4): no chip select of the cartridge (CS0, CS1, where
// the SAROO is) or the CD block (CS2) is driven there.
#define ABUS_DUMMY		0x25000000UL

// One transfer of 64 bytes, 16 long words: enough to tell a copy, a repeat and an unchanged destination apart.
#define XFER_BYTES		0x40
#define XFER_LONGS		(XFER_BYTES / 4)
#define PROBE_BYTES		0x10
// The source's long word i of case k reads 286K00ii, so a photo tells which case's data arrived.
#define PATTERN(k, i)		(0x28600000UL | ((uint32_t)(k) << 16) | (uint32_t)(i))
#define SENTINEL		0x5E5E5E5EUL

// ---------- The timing ----------
// FRT at the CPU clock / 8: 16 bits are 524,288 cycles, ~20 ms at 26.8 MHz.
#define FRT_DIV			CPU_FRT_CLOCK_DIV_8
// A case gives up after TIMEOUT_TICKS (~18 ms; 64 bytes took 27 ticks on the console, interrupt included), and
// waits AFTER_TICKS more once the first interrupt came, for a second one.
#define TIMEOUT_TICKS		60000
#define AFTER_TICKS		4000
#define NONE			0xFFFF
// The CPU's interrupt mask during a case: open, IMS lets only the four watched interrupts in.
#define MASK_NONE		0
// The pad is read for MENU_FIELDS fields (~5 s) before the cases start.
#define MENU_FIELDS		300

// A case's flags, shown as letters
#define FLAG_TIMEOUT		0x01	// 'T': neither interrupt came
#define FLAG_CLEAR		0x02	// 'C': IST still had a watched bit after the clear, before the start
#define FLAG_MANY		0x04	// 'M': more than one end or illegal interrupt
#define FLAG_FREED		0x08	// 'F': timed out, and the probe ended after DxEN was cleared
#define FLAG_LETTERS		"TCMF"

typedef enum area {
	AREA_HW,	// work RAM-H (the CPU bus)
	AREA_LW,	// work RAM-L (the CPU bus)
	AREA_V1,	// VDP1 VRAM (the B-bus)
	AREA_V2,	// VDP2 VRAM (the B-bus)
	AREA_AB		// the A-bus's dummy region: written, not read back
} area_t;

typedef struct case_def {
	const char *name;
	uint8_t indirect;
	uint8_t src;
	uint8_t dst;
	uint16_t add;
	uint8_t never;	// the time-out control: started by timer 1, disabled
} case_def_t;

// The direct cases: each ends, by its end or its illegal interrupt (0.1.0's photo). Controls first. On 0.2.0 (06-12-2026)
// the console refused i-hh, i-v1v2, lwr-v2 and lww-v1 (illegal, nothing written) and made the rest.
static const case_def_t _direct[] = {
	{ "c-hv2",  0, AREA_HW, AREA_V2, DXAD_RA_4 | DXAD_WA_2, 0 },	// control: 0.1.0 measured it legal
	{ "c-v1h",  0, AREA_V1, AREA_HW, DXAD_RA_4 | DXAD_WA_4, 0 },	// control: the B-bus to work RAM-H
	{ "i-hh",   0, AREA_HW, AREA_HW, DXAD_RA_4 | DXAD_WA_4, 0 },	// one bus: 0.1.0 measured it illegal
	{ "i-v1v2", 0, AREA_V1, AREA_V2, DXAD_RA_4 | DXAD_WA_2, 0 },	// one bus, the B-bus
	{ "ra0-hv", 0, AREA_HW, AREA_V2, DXAD_RA_0 | DXAD_WA_2, 0 },	// item 16: DxRA 0 outside the A-bus I/O
	{ "lwr-v2", 0, AREA_LW, AREA_V2, DXAD_RA_4 | DXAD_WA_2, 0 },	// item 04: work RAM-L read
	{ "lww-v1", 0, AREA_V1, AREA_LW, DXAD_RA_4 | DXAD_WA_4, 0 },	// item 04: work RAM-L written
	{ "v2r-h",  0, AREA_V2, AREA_HW, DXAD_RA_4 | DXAD_WA_4, 0 },	// item 02: VDP2 read
	{ "c-to",   0, AREA_HW, AREA_V2, DXAD_RA_4 | DXAD_WA_2, 1 },	// control: times out, then freed ("TF")
};

// The indirect and A-bus cases the console made on 0.3.0 (06-12-2026), run again as controls.
static const case_def_t _risky[] = {
	{ "c-in",   1, AREA_HW, AREA_V2, DXAD_RA_4 | DXAD_WA_2, 0 },	// control: indirect, across buses
	{ "v2r-in", 1, AREA_V2, AREA_HW, DXAD_RA_4 | DXAD_WA_4, 0 },	// items 02 + 24
	{ "abw-d",  0, AREA_HW, AREA_AB, DXAD_RA_4 | DXAD_WA_4, 0 },	// item 01: A-bus written
	{ "abw-in", 1, AREA_HW, AREA_AB, DXAD_RA_4 | DXAD_WA_4, 0 },	// items 01 + 24
};

// The last case, the pad's choice: the indirect form of a pair the engine refuses direct. 0.3.0's lwr-in held the CPU
// in its wait (magenta); one of these is expected to stop the disc too, so only one runs.
static const case_def_t _last[] = {
	{ "i-in",   1, AREA_HW, AREA_HW, DXAD_RA_4 | DXAD_WA_4, 0 },	// one bus: 0.1.0's and 0.2.0's hang, colour unknown
	{ "v1v2in", 1, AREA_V1, AREA_V2, DXAD_RA_4 | DXAD_WA_2, 0 },	// one bus, the B-bus
	{ "lww-in", 1, AREA_V1, AREA_LW, DXAD_RA_4 | DXAD_WA_4, 0 },	// work RAM-L written
	{ "lwr-in", 1, AREA_LW, AREA_V2, DXAD_RA_4 | DXAD_WA_2, 0 },	// work RAM-L read: 0.3.0's magenta, again
};

#define DIRECT_COUNT		(sizeof(_direct) / sizeof(_direct[0]))
#define RISKY_COUNT		(sizeof(_risky) / sizeof(_risky[0]))
#define LAST_COUNT		(sizeof(_last) / sizeof(_last[0]))

typedef struct result {
	uint16_t first_ticks;
	uint8_t ends;
	uint8_t ills;
	uint8_t flags;
	uint32_t ist;
	// The destination's long words equal to the transfer as asked, still the sentinel, and its first long word
	uint8_t as_asked;
	uint8_t unchanged;
	uint32_t first;
} result_t;

static uint32_t _hw_src[XFER_LONGS] __aligned(16);
static uint32_t _hw_dst[XFER_LONGS] __aligned(16);
static uint32_t _table[IND_WORDS] __aligned(IND_ALIGN);

static volatile uint16_t _first_ticks;
static volatile uint8_t _ends;
static volatile uint8_t _ills;

static smpc_peripheral_digital_t _digital;

// The back colour, written by the CPU into VDP2 VRAM where BKTA points (user_init): it shows on the next field without
// a VDP sync, which an engine that never comes back would block (Janus's single colour is that one write too).
static void
_back(rgb1555_t colour)
{
	MEMORY_WRITE(16, BACK_COLOUR_VRAM, colour.raw);
}

// The handlers: the FRT at the first interrupt of either kind, and how many of each came. The BIOS's dispatch time
// is in it.
static void
_first_mark(void)
{
	if (_first_ticks == NONE) {
		_first_ticks = cpu_frt_count_get();
	}
}

static void
_end_handler(void)
{
	_first_mark();
	if (_ends < 0xFF) {
		_ends++;
	} else {
		_back(BACK_STORM);
	}
}

static void
_ill_handler(void)
{
	_first_mark();
	if (_ills < 0xFF) {
		_ills++;
	} else {
		_back(BACK_STORM);
	}
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// The case and step in progress, on the status row, shown before the step: a hang shows where it is.
static void
_status(uint32_t row, const char *name, const char *step)
{
	dbgio_printf(ROW_AT CLEAR_LINE "case %lu %s: %s", (unsigned long)STATUS_ROW, (unsigned long)(row - FIRST_ROW),
	    name, step);
	_screen_show();
}

static uint32_t
_area_addr(uint8_t area, bool source)
{
	switch (area) {
	case AREA_HW:
		return source ? (uint32_t)_hw_src : (uint32_t)_hw_dst;
	case AREA_LW:
		return LW_BUF;
	case AREA_V1:
		return V1_BUF;
	case AREA_V2:
		return V2_BUF;
	default:
		return ABUS_DUMMY;
	}
}

// The source: the case's pattern, written by the CPU (the A-bus is never a source here)
static uint32_t
_source_fill(const case_def_t *c, uint32_t k)
{
	const uint32_t addr = _area_addr(c->src, true);
	volatile uint32_t * const p = (volatile uint32_t *)THRU(addr);

	for (uint32_t i = 0; i < XFER_LONGS; i++) {
		p[i] = PATTERN(k, i);
	}

	return addr;
}

// The destination: the sentinel, except on the A-bus, which is not written by the CPU
static uint32_t
_dest_fill(const case_def_t *c)
{
	const uint32_t addr = _area_addr(c->dst, false);

	if (c->dst != AREA_AB) {
		volatile uint32_t * const p = (volatile uint32_t *)THRU(addr);

		for (uint32_t i = 0; i < XFER_LONGS; i++) {
			p[i] = SENTINEL;
		}
	}

	return addr;
}

// What the destination holds, against the transfer as asked: DxRA 0 reads the first long word every time.
static void
_dest_read(const case_def_t *c, uint32_t k, uint32_t dst, result_t *res)
{
	res->as_asked = 0;
	res->unchanged = 0;
	res->first = 0;

	if (c->dst == AREA_AB) {
		return;
	}

	const volatile uint32_t * const p = (const volatile uint32_t *)THRU(dst);
	const bool repeat = ((c->add & DXAD_RA_4) == 0);

	for (uint32_t i = 0; i < XFER_LONGS; i++) {
		const uint32_t v = p[i];

		res->as_asked += (v == PATTERN(k, repeat ? 0 : i)) ? 1 : 0;
		res->unchanged += (v == SENTINEL) ? 1 : 0;
	}

	res->first = p[0];
}

// Writes a level's registers and sets DxGO with the FRT from 0.
static void
_start(uint32_t l, bool indirect, uint32_t src, uint32_t dst, uint32_t bytes, uint16_t add, uint32_t factor)
{
	MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0EN), DXEN_OFF);
	if (indirect) {
		volatile uint32_t * const t = (volatile uint32_t *)THRU((uint32_t)_table);

		t[0] = bytes;
		t[1] = PHYS(dst);
		t[2] = PHYS(src) | IND_END;
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0R), 0);
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0W), PHYS(_table));
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0C), 0);
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0MD), DXMD_INDIRECT | factor);
	} else {
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0R), PHYS(src));
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0W), PHYS(dst));
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0C), bytes);
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0MD), factor);
	}
	MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0AD), add);

	_ends = 0;
	_ills = 0;
	_first_ticks = NONE;

	cpu_frt_count_set(0);
	MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0EN), DXEN_GO);
}

// Watches the interrupts until one came and AFTER_TICKS more, or TIMEOUT_TICKS: whether one came.
static bool
_wait(void)
{
	uint16_t first = NONE;

	for (;;) {
		const uint16_t now = cpu_frt_count_get();

		if ((first == NONE) && ((_ends != 0) || (_ills != 0))) {
			first = now;
		}
		if ((first != NONE) && ((uint16_t)(now - first) >= AFTER_TICKS)) {
			return true;
		}
		if (now >= TIMEOUT_TICKS) {
			return (first != NONE);
		}
	}
}

// One case on LEVEL_CASE, with the masks and handlers already set. IST's watched bits go to 0 first (write 0
// resets, Table 3.8 p. 59), before the start and never during a transfer.
//? The bulletin's item 07 prohibits writing IST: "the bit that should be raised [...] is sometimes not raised"
//? when written. Not writing it would leave an earlier case's bit standing; the read back is checked (flag C).
// After a time out the level's DxEN is cleared and a probe, from work RAM-H to VDP2 VRAM (c-hv2, legal), runs on
// LEVEL_PROBE: whether it ends says whether the SCU's one engine (p. 47) came back.
static bool
_run(const case_def_t *c, uint32_t src, uint32_t dst, result_t *res)
{
	scu_ic_status_chg(~IST_WATCHED, 0);
	if ((scu_ic_status_get() & IST_WATCHED) != 0) {
		res->flags |= FLAG_CLEAR;
	}

	if (c->never) {
		scu_timer_disable();
	}
	_back(BACK_RUN);
	_start(LEVEL_CASE, c->indirect, src, dst, XFER_BYTES, c->add, c->never ? DXMD_FT_TIMER1 : DXMD_FT_GO);
	const bool came = _wait();

	res->ist = scu_ic_status_get();
	res->ends = _ends;
	res->ills = _ills;
	res->first_ticks = _first_ticks;

	if ((res->ends > 1) || (res->ills > 1)) {
		res->flags |= FLAG_MANY;
	}
	if (came) {
		_back(BACK_BLACK);
		return true;
	}

	_back(BACK_TIMED_OUT);
	res->flags |= FLAG_TIMEOUT;
	//? Whether clearing DxEN stops a level that runs is not stated (the forced stop register is deleted, the
	//? bulletin's item 14); the probe says whether the engine is free.
	MEMORY_WRITE(32, SCU_LEVEL_REG(LEVEL_CASE, D0EN), DXEN_OFF);
	_start(LEVEL_PROBE, false, (uint32_t)_hw_src, V2_PROBE, PROBE_BYTES, DXAD_RA_4 | DXAD_WA_2, DXMD_FT_GO);
	if (_wait() && (_ends != 0)) {
		res->flags |= FLAG_FREED;
		_back(BACK_BLACK);
		return true;
	}

	return false;
}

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

// A case's row: <name> <ends><illegals> <ticks to the first, x8 cycles> <IST low 16 bits> <as asked> <unchanged>
// <the destination's first long word> <flags>. 65535 no interrupt; "--" the A-bus, not read back.
static void
_row(uint32_t row, const case_def_t *c, const result_t *res)
{
	char flags[8];

	_flags_text(res->flags, flags);
	if (c->dst == AREA_AB) {
		dbgio_printf(ROW_AT CLEAR_LINE "%-6s %u%u %5u %04lx -- -- -------- %s", (unsigned long)row, c->name,
		    (unsigned int)res->ends, (unsigned int)res->ills, (unsigned int)res->first_ticks,
		    (unsigned long)(res->ist & 0xFFFF), flags);
	} else {
		dbgio_printf(ROW_AT CLEAR_LINE "%-6s %u%u %5u %04lx %02u %02u %08lx %s", (unsigned long)row, c->name,
		    (unsigned int)res->ends, (unsigned int)res->ills, (unsigned int)res->first_ticks,
		    (unsigned long)(res->ist & 0xFFFF), (unsigned int)res->as_asked, (unsigned int)res->unchanged,
		    (unsigned long)res->first, flags);
	}
}

// One case from fill to row; false if the engine did not come back (the back screen is red then).
static bool
_case(uint32_t row, const case_def_t *c)
{
	const uint32_t k = row - FIRST_ROW;
	result_t res = { .first_ticks = NONE, .ends = 0, .ills = 0, .flags = 0, .ist = 0 };

	_status(row, c->name, "fill");
	const uint32_t src = _source_fill(c, k);
	const uint32_t dst = _dest_fill(c);

	// Shown before the masks change: once they do, no V-BLANK runs Janus's VDP sync (its own SCU DMA).
	_status(row, c->name, "run");

	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();
	scu_ic_ihr_t saved_end[LEVEL_COUNT];

	for (uint32_t l = 0; l < LEVEL_COUNT; l++) {
		saved_end[l] = scu_ic_ihr_get(VEC_END(l));
		scu_ic_ihr_set(VEC_END(l), _end_handler);
	}
	const scu_ic_ihr_t saved_ill = scu_ic_ihr_get(SCU_IC_INTERRUPT_DMA_ILLEGAL);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_DMA_ILLEGAL, _ill_handler);
	scu_ic_mask_set(SCU_IC_MASK_ALL & ~IMS_WATCHED);
	cpu_intc_mask_set(MASK_NONE);

	const bool alive = _run(c, src, dst, &res);

	scu_ic_mask_set(scu_mask);
	cpu_intc_mask_set(cpu_mask);
	for (uint32_t l = 0; l < LEVEL_COUNT; l++) {
		scu_ic_ihr_set(VEC_END(l), saved_end[l]);
	}
	scu_ic_ihr_set(SCU_IC_INTERRUPT_DMA_ILLEGAL, saved_ill);

	if (!alive) {
		// The engine is held: the screen can't be synced again, the status row stays on this case's "run".
		_back(BACK_RED);
		return false;
	}

	_status(row, c->name, "read");
	_dest_read(c, k, dst, &res);
	_row(row, c, &res);

	return true;
}

// The pad for MENU_FIELDS fields: A, B or C choose the 2nd to 4th last case; else the first.
static uint32_t
_menu(void)
{
	dbgio_printf(ROW_AT CLEAR_LINE "last: none %s, A %s", (unsigned long)(MODE_ROW - 1), _last[0].name,
	    _last[1].name);
	dbgio_printf(ROW_AT CLEAR_LINE "B %s, C %s", (unsigned long)MODE_ROW, _last[2].name, _last[3].name);
	dbgio_printf(ROW_AT CLEAR_LINE "hold a button to choose (5 s)", (unsigned long)STATUS_ROW);
	_screen_show();

	for (uint32_t field = 0; field < MENU_FIELDS; field++) {
		(void)smpc_peripheral_process();
		smpc_peripheral_digital_port(1, &_digital);

		//? A port with nothing in it reports its button bytes as 0, which Janus reads inverted as every button
		//? held (the native without a pad picked A): only a connected pad chooses, until #461.
		const uint32_t held = !_digital.connected ? 0 : _digital.held.button.a ? 1 : _digital.held.button.b ? 2 :
		    _digital.held.button.c ? 3 : 0;

		if ((held != 0) && (held < LAST_COUNT)) {
			return held;
		}

		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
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
	dbgio_printf(AT(HEAD_ROW, 1) "case   EI ticks IST  as un dst[0]   fl");

	const uint32_t last = _menu();

	dbgio_printf(ROW_AT CLEAR_LINE, (unsigned long)(MODE_ROW - 1));
	dbgio_printf(ROW_AT CLEAR_LINE "last: %s", (unsigned long)MODE_ROW, _last[last].name);

	uint32_t row = FIRST_ROW;
	bool alive = true;

	for (uint32_t i = 0; alive && (i < DIRECT_COUNT); i++) {
		alive = _case(row++, &_direct[i]);
	}
	for (uint32_t i = 0; alive && (i < RISKY_COUNT); i++) {
		alive = _case(row++, &_risky[i]);
	}
	if (alive) {
		alive = _case(row++, &_last[last]);
	}

	if (!alive) {
		for (;;) {
		}
	}

	dbgio_printf(ROW_AT CLEAR_LINE "complete!", (unsigned long)STATUS_ROW);
	_screen_show();
	_back(BACK_DONE);

	for (;;) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	smpc_peripheral_init();

	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOUR_VRAM, BACK_BLACK);
	vdp2_tvmd_display_set();
}
