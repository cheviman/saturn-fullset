/**
 *    Name:         main.c
 *    Description:  The SCU DMA-illegal disc (#286). Each case starts one SCU DMA transfer through the level's
 *                  registers and records the level's end interrupt and the DMA-illegal interrupt (IST bit 12) it
 *                  raised, with the FRT ticks to each, IST, the level's DxR and DxW, and what its destination holds.
 *                  Three legal transfers are the controls; then the transfers Sega's SCU bulletin prohibits: DxRA 0
 *                  outside the A-bus I/O area (item 16), work RAM-L read and written (item 04), VDP2 VRAM read
 *                  (item 02), direct and indirect (item 24 says indirect mode raises no illegal interrupt), and the
 *                  A-bus written (item 01) last, the likeliest to hang. Every wait has an FRT timeout, and the case
 *                  and step in progress are on the screen before each step.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#define VERSION			"scu_dma_illegal 0.1.0 (#286)"

// ---------- The screen (intback_display's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define CLEAR_LINE		"\x1b[2K"
#define ROW_AT			"\x1b[%lu;1H"
#define HEAD_ROW_1		2
#define HEAD_ROW_2		3
// Two rows a case, from FIRST_ROW: 12 cases fill rows 4 to 27 of the 28 a 224-line screen has in 8-dot text.
#define FIRST_ROW		4
#define ROWS_PER_CASE		2
#define STATUS_ROW		28

// ---------- The SCU (SCU User's Manual ST-097-R5, third version, 1994) ----------
// A level's registers, SCU_LEVEL_STRIDE apart from level 0's (Table 3.1, p. 40): DxR, DxW, DxC, DxAD, DxEN, DxMD.
#define SCU_LEVEL_STRIDE	0x20
#define SCU_LEVEL_REG(l, r)	SCU((r) + ((uint32_t)(l) * SCU_LEVEL_STRIDE))
// DxAD: DxRA, bit 8, 1 adds 4 bytes to the read address and 0 nothing (Table 3.2, p. 43); DxWA, bits 2-0, 001B
// adds 2 bytes and 010B 4 (Table 3.3, p. 43).
#define DXAD_RA_4		0x100
#define DXAD_RA_0		0x000
#define DXAD_WA_2		0x001
#define DXAD_WA_4		0x002
// DxEN: DxEN, bit 8, enables the level; DxGO, bit 0, starts it when the start factor is 111B (p. 45).
#define DXEN_GO			0x101
#define DXEN_OFF		0x000
// DxMD: DxMOD, bit 24, 1 indirect; DxFT2-0 111B, started by DxGO (p. 46, Table 3.4). The update bits stay 0:
// DxR and DxW keep what the program wrote.
#define DXMD_INDIRECT		0x01000000
#define DXMD_FT_GO		0x00000007
// The indirect table's entry, as the bulletin's item 25 gives it: byte number, write address, read address, and
// bit 31 of the read address marks the last entry. Item 25 asks the table to start on a boundary of its size's
// power of two: one entry of 12 bytes, 16.
#define IND_END			0x80000000UL
#define IND_ALIGN		16
// IST's bits the disc watches (p. 33, Table 3.8 p. 59): the three levels' end and the DMA-illegal.
#define IST_WATCHED		(SCU_IC_IST_LEVEL_0_DMA_END | SCU_IC_IST_LEVEL_1_DMA_END |			\
				 SCU_IC_IST_LEVEL_2_DMA_END | SCU_IC_IST_DMA_ILLEGAL)
#define IMS_WATCHED		(SCU_IC_MASK_LEVEL_0_DMA_END | SCU_IC_MASK_LEVEL_1_DMA_END |			\
				 SCU_IC_MASK_LEVEL_2_DMA_END | SCU_IC_MASK_DMA_ILLEGAL)
// The interrupt vectors of the four (Table 2.1, p. 27), as Janus names them.
#define VEC_END(l)		(SCU_IC_INTERRUPT_LEVEL_0_DMA_END - (l))

// ---------- The memories ----------
// The SCU's DMA addresses are the physical ones, bits 26-0 (p. 41): the cache-through alias's bit 29 is not sent.
#define PHYS(a)			((uint32_t)(a) & 0x07FFFFFFUL)
// The CPU reads and fills the buffers through the cache-through alias, so what it reads is what the DMA left.
#define THRU(a)			((uint32_t)(a) | CPU_CACHE_THROUGH)
// Work RAM-L: the second half of its MB, above any stack or heap a test disc has (a Janus disc's program, stack and
// heap are in work RAM-H, common/ldscripts/janus.x).
#define LW_BUF			LWRAM(0x80000)
// VDP2 VRAM: bank A0 at 10000H, apart from dbgio's bank B1 (kernel/dbgio/dbgio.h) and the back colour.
#define V2_BUF			VDP2_VRAM(0x10000)
// The A-bus's dummy region, 5000000H-57FFFFFH (Figure 1.3, p. 4): no chip select of the cartridge (CS0, CS1, where
// the SAROO is) or the CD block (CS2) is driven there.
#define ABUS_DUMMY		0x25000000UL

// One transfer of 64 bytes, 16 long words: enough to tell a copy, a repeat and an unchanged destination apart.
#define XFER_BYTES		0x40
#define XFER_LONGS		(XFER_BYTES / 4)
// The source's long word i of case k reads 286K00ii, so a photo tells which case's data arrived.
#define PATTERN(k, i)		(0x28600000UL | ((uint32_t)(k) << 16) | (uint32_t)(i))
#define SENTINEL		0x5E5E5E5EUL

// ---------- The timing ----------
// FRT at the CPU clock / 8: 16 bits are 524,288 cycles, ~20 ms at 26.8 MHz.
#define FRT_DIV			CPU_FRT_CLOCK_DIV_8
// A case gives up after TIMEOUT_TICKS (~18 ms; 64 bytes take tens of cycles), and waits AFTER_TICKS more once the
// first interrupt came, for a second one (an illegal interrupt after the end or the other way round).
#define TIMEOUT_TICKS		60000
#define AFTER_TICKS		4000
#define NONE			0xFFFF
// The CPU's interrupt mask during a case: open, IMS lets only the four watched interrupts in.
#define MASK_NONE		0

// A case's flags, shown as letters
#define FLAG_TIMEOUT		0x01	// 'T': neither interrupt came
#define FLAG_CLEAR		0x02	// 'C': IST still had a watched bit after the clear, before the start
#define FLAG_MANY		0x04	// 'M': more than one end or illegal interrupt
#define FLAG_SKIP		0x08	// 'S': not started, its level timed out in an earlier case
#define FLAG_LETTERS		"TCMS"

typedef enum area {
	AREA_HW,	// work RAM-H
	AREA_LW,	// work RAM-L
	AREA_V2,	// VDP2 VRAM
	AREA_AB		// the A-bus's dummy region: written, not read back
} area_t;

typedef struct case_def {
	const char *name;
	uint8_t level;
	uint8_t indirect;
	uint8_t src;
	uint8_t dst;
	uint16_t add;
} case_def_t;

// The order is the risk's: the controls, whose answer the manual gives, first; the A-bus writes last. Level 2 for
// all but one: Janus's VDP sync, which shows the screen between cases, runs its own transfers on level 0 (VDP1) and
// level 1 (its queue, scu/bus/b/vdp/vdp_sync.c). lwr-d0 repeats lwr-d on level 0, for a level's difference.
static const case_def_t _cases[] = {
	{ "ctl-hh", 2, 0, AREA_HW, AREA_HW, DXAD_RA_4 | DXAD_WA_4 },	// control: work RAM-H to work RAM-H
	{ "ctl-hb", 2, 0, AREA_HW, AREA_V2, DXAD_RA_4 | DXAD_WA_2 },	// control: to the B-bus (p. 43)
	{ "ctl-in", 2, 1, AREA_HW, AREA_HW, DXAD_RA_4 | DXAD_WA_4 },	// control: indirect, one entry
	{ "ra0-hh", 2, 0, AREA_HW, AREA_HW, DXAD_RA_0 | DXAD_WA_4 },	// item 16: DxRA 0 outside the A-bus I/O
	{ "lwr-d",  2, 0, AREA_LW, AREA_HW, DXAD_RA_4 | DXAD_WA_4 },	// item 04: work RAM-L read
	{ "lww-d",  2, 0, AREA_HW, AREA_LW, DXAD_RA_4 | DXAD_WA_4 },	// item 04: work RAM-L written
	{ "v2r-d",  2, 0, AREA_V2, AREA_HW, DXAD_RA_4 | DXAD_WA_4 },	// item 02: VDP2 read
	{ "lwr-i",  2, 1, AREA_LW, AREA_HW, DXAD_RA_4 | DXAD_WA_4 },	// items 04 + 24, indirect
	{ "v2r-i",  2, 1, AREA_V2, AREA_HW, DXAD_RA_4 | DXAD_WA_4 },	// items 02 + 24, indirect
	{ "lwr-d0", 0, 0, AREA_LW, AREA_HW, DXAD_RA_4 | DXAD_WA_4 },	// item 04 on level 0
	{ "abw-d",  2, 0, AREA_HW, AREA_AB, DXAD_RA_4 | DXAD_WA_4 },	// item 01: A-bus written
	{ "abw-i",  2, 1, AREA_HW, AREA_AB, DXAD_RA_4 | DXAD_WA_4 },	// items 01 + 24, indirect
};

#define CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))
#define LEVEL_COUNT		3

typedef struct result {
	uint16_t end_ticks;
	uint16_t ill_ticks;
	uint8_t ends;
	uint8_t ills;
	uint8_t flags;
	uint32_t ist;
	uint32_t dxr;
	uint32_t dxw;
	// The destination's long words equal to the transfer as asked, still the sentinel, and its first long word
	uint8_t as_asked;
	uint8_t unchanged;
	uint32_t first;
} result_t;

static result_t _results[CASE_COUNT];

static uint32_t _hw_src[XFER_LONGS] __aligned(16);
static uint32_t _hw_dst[XFER_LONGS] __aligned(16);
static uint32_t _table[3] __aligned(IND_ALIGN);

static volatile uint16_t _end_ticks;
static volatile uint16_t _ill_ticks;
static volatile uint8_t _ends;
static volatile uint8_t _ills;

// The handlers: the FRT at the first one, and how many came. The BIOS's dispatch time is in it (tens of cycles).
static void
_end_handler(void)
{
	if (_ends == 0) {
		_end_ticks = cpu_frt_count_get();
	}
	if (_ends < 0xFF) {
		_ends++;
	}
}

static void
_ill_handler(void)
{
	if (_ills == 0) {
		_ill_ticks = cpu_frt_count_get();
	}
	if (_ills < 0xFF) {
		_ills++;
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
_status(uint32_t k, const char *step)
{
	dbgio_printf(ROW_AT CLEAR_LINE "case %lu %s: %s", (unsigned long)STATUS_ROW, (unsigned long)k,
	    _cases[k].name, step);
	_screen_show();
}

static uint32_t
_area_addr(uint8_t area)
{
	switch (area) {
	case AREA_HW:
		return 0;	// the case's own buffer, chosen by role
	case AREA_LW:
		return LW_BUF;
	case AREA_V2:
		return V2_BUF;
	default:
		return ABUS_DUMMY;
	}
}

// The source: the case's pattern, written by the CPU (the A-bus is never a source here)
static uint32_t
_source_fill(uint32_t k)
{
	const uint8_t area = _cases[k].src;
	const uint32_t addr = (area == AREA_HW) ? (uint32_t)_hw_src : _area_addr(area);
	volatile uint32_t * const p = (volatile uint32_t *)THRU(addr);

	for (uint32_t i = 0; i < XFER_LONGS; i++) {
		p[i] = PATTERN(k, i);
	}

	return addr;
}

// The destination: the sentinel, except on the A-bus, which is not written by the CPU
static uint32_t
_dest_fill(uint32_t k)
{
	const uint8_t area = _cases[k].dst;
	const uint32_t addr = (area == AREA_HW) ? (uint32_t)_hw_dst : _area_addr(area);

	if (area != AREA_AB) {
		volatile uint32_t * const p = (volatile uint32_t *)THRU(addr);

		for (uint32_t i = 0; i < XFER_LONGS; i++) {
			p[i] = SENTINEL;
		}
	}

	return addr;
}

// What the destination holds, against the transfer as asked: DxRA 0 reads the first long word every time.
static void
_dest_read(uint32_t k, uint32_t dst, result_t *res)
{
	res->as_asked = 0;
	res->unchanged = 0;
	res->first = 0;

	if (_cases[k].dst == AREA_AB) {
		return;
	}

	const volatile uint32_t * const p = (const volatile uint32_t *)THRU(dst);
	const bool repeat = ((_cases[k].add & DXAD_RA_4) == 0);

	for (uint32_t i = 0; i < XFER_LONGS; i++) {
		const uint32_t v = p[i];
		const uint32_t asked = PATTERN(k, repeat ? 0 : i);

		res->as_asked += (v == asked) ? 1 : 0;
		res->unchanged += (v == SENTINEL) ? 1 : 0;
	}

	res->first = p[0];
}

// One case: the level's registers written and DxGO set with the FRT from 0, then the interrupts watched until one
// came and AFTER_TICKS more, or TIMEOUT_TICKS. Then IST and the level's address registers. DxC is not read: the
// bulletin's item 15 says its read is not guaranteed.
static void
_run(uint32_t k, uint32_t src, uint32_t dst, result_t *res)
{
	const case_def_t * const c = &_cases[k];
	const uint32_t l = c->level;

	_ends = 0;
	_ills = 0;
	_end_ticks = NONE;
	_ill_ticks = NONE;

	// IST's watched bits to 0 (write 0 resets, Table 3.8 p. 59), before the start and never during a transfer.
	//? The bulletin's item 07 prohibits writing IST: "the bit that should be raised [...] is sometimes not raised"
	//? when written. Not writing it would leave an earlier case's bit standing; the read back is checked (flag C).
	scu_ic_status_chg(~IST_WATCHED, 0);
	if ((scu_ic_status_get() & IST_WATCHED) != 0) {
		res->flags |= FLAG_CLEAR;
	}

	MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0EN), DXEN_OFF);
	if (c->indirect) {
		volatile uint32_t * const t = (volatile uint32_t *)THRU((uint32_t)_table);

		t[0] = XFER_BYTES;
		t[1] = PHYS(dst);
		t[2] = PHYS(src) | IND_END;
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0R), 0);
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0W), PHYS(_table));
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0C), 0);
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0MD), DXMD_INDIRECT | DXMD_FT_GO);
	} else {
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0R), PHYS(src));
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0W), PHYS(dst));
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0C), XFER_BYTES);
		MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0MD), DXMD_FT_GO);
	}
	MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0AD), c->add);

	cpu_frt_count_set(0);
	MEMORY_WRITE(32, SCU_LEVEL_REG(l, D0EN), DXEN_GO);

	uint16_t first = NONE;

	for (;;) {
		const uint16_t now = cpu_frt_count_get();

		if ((first == NONE) && ((_ends != 0) || (_ills != 0))) {
			first = now;
		}
		if ((first != NONE) && ((uint16_t)(now - first) >= AFTER_TICKS)) {
			break;
		}
		if (now >= TIMEOUT_TICKS) {
			break;
		}
	}

	res->ist = scu_ic_status_get();
	res->dxr = MEMORY_READ(32, SCU_LEVEL_REG(l, D0R));
	res->dxw = MEMORY_READ(32, SCU_LEVEL_REG(l, D0W));
	res->ends = _ends;
	res->ills = _ills;
	res->end_ticks = _end_ticks;
	res->ill_ticks = _ill_ticks;

	if ((res->ends == 0) && (res->ills == 0)) {
		res->flags |= FLAG_TIMEOUT;
	}
	if ((res->ends > 1) || (res->ills > 1)) {
		res->flags |= FLAG_MANY;
	}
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

// A case's two rows. Ticks are FRT ticks (x8 cycles) from DxGO to the handler; 65535 none.
//   <name> L<level> E<ends> I<illegals> <end ticks> <illegal ticks> <IST low 16 bits> <flags>
//   a<as asked> u<unchanged> <DxR> <DxW> <the destination's first long word>
static void
_row(uint32_t k)
{
	const result_t * const res = &_results[k];
	const uint32_t row = FIRST_ROW + (k * ROWS_PER_CASE);
	char flags[8];

	_flags_text(res->flags, flags);
	dbgio_printf(ROW_AT CLEAR_LINE "%-6s L%u E%u I%u %5u %5u %04lx %s", (unsigned long)row, _cases[k].name,
	    (unsigned int)_cases[k].level, (unsigned int)res->ends, (unsigned int)res->ills,
	    (unsigned int)res->end_ticks, (unsigned int)res->ill_ticks, (unsigned long)(res->ist & 0xFFFF), flags);
	if (_cases[k].dst == AREA_AB) {
		dbgio_printf(ROW_AT CLEAR_LINE " a-- u-- %08lx %08lx --------", (unsigned long)(row + 1),
		    (unsigned long)res->dxr, (unsigned long)res->dxw);
	} else {
		dbgio_printf(ROW_AT CLEAR_LINE " a%02u u%02u %08lx %08lx %08lx", (unsigned long)(row + 1),
		    (unsigned int)res->as_asked, (unsigned int)res->unchanged, (unsigned long)res->dxr,
		    (unsigned long)res->dxw, (unsigned long)res->first);
	}
}

static void
_measure(void)
{
	bool stuck[LEVEL_COUNT] = { false, false, false };

	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		const case_def_t * const c = &_cases[k];
		result_t * const res = &_results[k];

		res->flags = 0;
		res->ends = 0;
		res->ills = 0;
		res->end_ticks = NONE;
		res->ill_ticks = NONE;

		// A level that timed out may still be running: its registers are not written again (the
		// bulletin's item 23 prohibits a write to a level's registers while it runs).
		if (stuck[c->level]) {
			res->flags |= FLAG_SKIP;
			_row(k);
			continue;
		}

		_status(k, "fill");
		const uint32_t src = _source_fill(k);
		const uint32_t dst = _dest_fill(k);

		// Shown before the masks change: once they do, no V-BLANK runs Janus's VDP sync (its own SCU DMA).
		_status(k, "run");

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

		_run(k, src, dst, res);

		scu_ic_mask_set(scu_mask);
		cpu_intc_mask_set(cpu_mask);
		for (uint32_t l = 0; l < LEVEL_COUNT; l++) {
			scu_ic_ihr_set(VEC_END(l), saved_end[l]);
		}
		scu_ic_ihr_set(SCU_IC_INTERRUPT_DMA_ILLEGAL, saved_ill);

		// Neither interrupt: the level may still be running. An illegal interrupt alone says the transfer was
		// not made ("DMA cannot be executed", p. 33), so its level is used again.
		//? Whether a level whose illegal interrupt rose is free again is not stated; the next case on it says.
		//? A level that never ends keeps the SCU's one engine (p. 47): Janus's next VDP sync then waits behind it
		//? and the screen stays on this case's "run", which is the answer.
		if ((res->flags & FLAG_TIMEOUT) != 0) {
			stuck[c->level] = true;
		}

		_status(k, "read");
		_dest_read(k, dst, res);
		_row(k);
	}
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
	dbgio_printf(AT(HEAD_ROW_1, 1) "case   L E I  tEnd  tIll IST  flags");
	dbgio_printf(AT(HEAD_ROW_2, 1) " asked unchgd DxR      DxW      dst[0]");
	_screen_show();

	_measure();

	dbgio_printf(ROW_AT CLEAR_LINE "complete!", (unsigned long)STATUS_ROW);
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
