/**
 *    Name:         main.c
 *    Description:  The A-Bus interrupt acknowledge disc (#288). SCU User's Manual 3.6 (Figure 3.23, Table 3.9, p.61):
 *                  AIACK, 25FE00A8H, starts at 0 and is read and written; when an A-Bus interrupt is requested the
 *                  acknowledge cycle fetches the 16-bit classification data and leaves AIACK at 0, and the A-Bus's
 *                  interrupts are ineffective until the program writes 1.
 *                  0.1.0 on the console (06-12-2026): AIACK read 0 at the start and after a write of 1, and no CD block
 *                  command end reached IST or the SH-2 in any case, the control's included. Two readings fit: AIACK
 *                  reads 0 whatever is written, or the A-Bus's request was up and its acknowledge cycle took the 1 at
 *                  once, with classification data that names no external interrupt (SAROO's FPGA decodes no
 *                  acknowledge cycle: it never looks at FC0, FPGA/SSMaster.v).
 *                  0.2.0 tells them apart with steps run in order, twice: AIACK written with the CD block's request
 *                  off (HIRQ_MASK 0, so SAROO's line is low: SS_IRQ = (HIRQ & HIRQ_MASK) != 0), whose answer the
 *                  manual gives (the control: 1, 0, 1), and then with the request on, with IMS's A-Bus bit masked and
 *                  open, and with the SH-2 open to it. After each step: AIACK, IST's external bits, HIRQ, HIRQ_MASK and
 *                  the handler's entries in that step. The handler takes the request away and doesn't write AIACK.
 *                  The source is CMOK, which the CD block holds at 1 while it is idle: SAROO, in the CD block's place
 *                  on the console, raises SCDQ only with sectors in its buffers (Firm_MCU's saturn_cdc.c).
 *    Version:      0.2.0
 *    Created:      04-12-2026
 *    Modified:     06-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#define VERSION			"scu_aiack 0.2.0 (#288)"

// ---------- The screen (intback_display's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define CLEAR_LINE		"\x1b[2K"
#define ROW_AT			"\x1b[%lu;1H"
#define BOOT_ROW		2
#define BOOT_CD_ROW		3
#define HEADER_ROW		5
#define FIRST_ROW		(HEADER_ROW + 1)
#define MANUAL_ROW		(FIRST_ROW + STEP_COUNT * REPEATS + 1)
#define LEGEND_ROW		(MANUAL_ROW + 1)
#define STATUS_ROW		28

// ---------- The SCU (SCU User's Manual) ----------
// AIACK's bit 0: 1 the A-Bus's interrupts are valid, 0 invalid, read and written (Table 3.9, p.61).
#define AIACK_INVALID		0x00000000UL
#define AIACK_VALID		0x00000001UL
// IST's bits 16-31 are external interrupts 00-15 (Table 2.1, p.27; Table 3.8, p.59): shown as 16 bits.
#define IST_EXTERNAL_SHIFT	16

// ---------- The CD block (Janus's cd-block-internal.h) ----------
// Its registers from CD_BLOCK(0): HIRQ's bits are cleared by writing them 0; its interrupt to the SCU is HIRQ and
// HIRQ_MASK, which SAROO's FPGA drives as that level (FPGA/SSMaster.v) and reads back at 0CH.
//? On a console without SAROO, the CD block's own line: not known to the implementation side, and not run here.
#define CD_HIRQ			0x0008
#define CD_HIRQ_MASK		0x000C
// CMOK, HIRQ bit 0: "command dispatch possible", 1 while the CD block is idle.
#define CD_HIRQ_CMOK		0x0001
#define CD_HIRQ_MASK_NONE	0x0000

// ---------- The timing ----------
// FRT at the CPU clock / 32: 16 bits are 2.1 M cycles, over 4 fields at 26.8 MHz, so no wrap inside a wait.
#define CYCLES_PER_TICK		32
// A wait for CMOK gives up past this, ~72 ms.
#define TIMEOUT_TICKS		60000
// The time a step leaves for the request to be acknowledged or taken: ~4.8 ms, hundreds of times an entry's cost.
#define SETTLE_TICKS		4000
#define MASK_NONE		0
#define MASK_ALL		15

// ---------- The steps ----------
#define REPEATS			2
// A step's AIACK write: none, or the value
#define WRITE_NONE		0xFFFFFFFFUL
// A count shown as one character: above this, '+'.
#define DIGIT_MOST		9
// A step's flags, shown as letters
#define FLAG_CMOK		0x01	// 'C': CMOK never 1 before the request was let through

typedef struct step_def {
	const char *name;
	bool ims_open;		// IMS bit 15 (the A-Bus) at 0
	bool source_on;		// HIRQ_MASK lets CMOK through
	bool cpu_open;		// the SH-2's SR mask at 0 during the settle
	uint32_t aiack_write;
	char manual;		// the manual's AIACK after the step, or '?' where it says nothing
} step_def_t;

// In this order: the control (the request off, AIACK written 1, 0, 1), then the request on.
static const step_def_t _steps[] = {
	{ "off1",  false, false, false, AIACK_VALID,   '1' },
	{ "off0",  false, false, false, AIACK_INVALID, '0' },
	{ "offim", true,  false, false, AIACK_VALID,   '1' },
	{ "onims", false, true,  false, WRITE_NONE,    '?' },
	{ "on",    true,  true,  false, WRITE_NONE,    '?' },
	{ "cpu",   true,  true,  true,  WRITE_NONE,    '?' },
	{ "off",   false, false, false, AIACK_VALID,   '1' },
};

#define STEP_COUNT		(sizeof(_steps) / sizeof(_steps[0]))

typedef struct result {
	uint32_t aiack;
	uint32_t ist;
	uint16_t hirq;
	uint16_t hirq_mask;
	uint8_t entries;
	uint8_t flags;
} result_t;

static result_t _results[REPEATS][STEP_COUNT];

// What the BIOS and what ran before the disc left
static uint32_t _boot_aiack;
static uint32_t _boot_ist;
static uint16_t _boot_hirq;
static uint16_t _boot_hirq_mask;

static volatile uint8_t _entries;

// External interrupt 00: the request goes (HIRQ_MASK 0, the level down); AIACK is left as the acknowledge left it.
static void
_external_handler(void)
{
	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ_MASK), CD_HIRQ_MASK_NONE);

	if (_entries < 0xFF) {
		_entries++;
	}
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// The step in progress, shown before it: a hang shows where it is.
static void
_status(const char *name, uint32_t r)
{
	dbgio_printf(ROW_AT CLEAR_LINE "%s rep %lu", (unsigned long)STATUS_ROW, name, (unsigned long)r);
	_screen_show();
}

static void
_ticks_wait(uint16_t ticks)
{
	cpu_frt_count_set(0);
	while (cpu_frt_count_get() < ticks) {
	}
}

// Waits for CMOK, at most TIMEOUT_TICKS: whether it came
static bool
_cmok_wait(void)
{
	cpu_frt_count_set(0);

	while ((MEMORY_READ(16, CD_BLOCK(CD_HIRQ)) & CD_HIRQ_CMOK) == 0) {
		if (cpu_frt_count_get() >= TIMEOUT_TICKS) {
			return false;
		}
	}

	return true;
}

// One step, with the SH-2 held off while it is set: the IMS bit, the request, the AIACK write, then the settle with
// the SH-2 open or not, and the reads with it held off again.
static void
_step(const step_def_t *s, result_t *res)
{
	res->flags = 0;

	cpu_intc_mask_set(MASK_ALL);

	if (s->ims_open) {
		scu_ic_mask_chg((scu_ic_mask_t)~SCU_IC_MASK_A_BUS, SCU_IC_MASK_NONE);
	} else {
		scu_ic_mask_chg(SCU_IC_MASK_ALL, SCU_IC_MASK_A_BUS);
	}

	if (s->source_on) {
		if (!_cmok_wait()) {
			res->flags |= FLAG_CMOK;
		}
		MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ_MASK), CD_HIRQ_CMOK);
	} else {
		MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ_MASK), CD_HIRQ_MASK_NONE);
	}

	if (s->aiack_write != WRITE_NONE) {
		MEMORY_WRITE(32, SCU(AIACK), s->aiack_write);
	}

	_entries = 0;

	if (s->cpu_open) {
		cpu_intc_mask_set(MASK_NONE);
	}

	_ticks_wait(SETTLE_TICKS);
	cpu_intc_mask_set(MASK_ALL);

	res->aiack = MEMORY_READ(32, SCU(AIACK));
	res->ist = MEMORY_READ(32, SCU(IST));
	res->hirq = MEMORY_READ(16, CD_BLOCK(CD_HIRQ));
	res->hirq_mask = MEMORY_READ(16, CD_BLOCK(CD_HIRQ_MASK));
	res->entries = _entries;
}

static void
_measure(void)
{
	const uint8_t cpu_mask = cpu_intc_mask_get();

	scu_ic_ihr_set(SCU_IC_INTERRUPT_EXTERNAL_00, _external_handler);

	for (uint32_t r = 0; r < REPEATS; r++) {
		for (uint32_t k = 0; k < STEP_COUNT; k++) {
			_status(_steps[k].name, r);
			_step(&_steps[k], &_results[r][k]);
		}
	}

	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ_MASK), CD_HIRQ_MASK_NONE);
	scu_ic_mask_chg(SCU_IC_MASK_ALL, SCU_IC_MASK_A_BUS);
	scu_ic_ihr_clear(SCU_IC_INTERRUPT_EXTERNAL_00);
	cpu_intc_mask_set(cpu_mask);
}

// ---------- The page ----------

static char
_digit(uint8_t n)
{
	return (n > DIGIT_MOST) ? '+' : (char)('0' + n);
}

// A step's row: AIACK's bit 0 (a), IST's external bits (i), HIRQ (h), HIRQ_MASK (m), entries (e), flags.
static void
_page(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(ROW_AT "boot aiack %08lx ist %08lx", (unsigned long)BOOT_ROW, (unsigned long)_boot_aiack,
	    (unsigned long)_boot_ist);
	dbgio_printf(ROW_AT "boot hirq %04x mask %04x", (unsigned long)BOOT_CD_ROW, (unsigned int)_boot_hirq,
	    (unsigned int)_boot_hirq_mask);
	dbgio_printf(ROW_AT "step  r a ist  hirq mask e fl", (unsigned long)HEADER_ROW);

	uint32_t row = FIRST_ROW;

	for (uint32_t r = 0; r < REPEATS; r++) {
		for (uint32_t k = 0; k < STEP_COUNT; k++) {
			const result_t * const res = &_results[r][k];

			dbgio_printf(ROW_AT "%-5s %lu %lu %04lx %04x %04x %c %s", (unsigned long)row, _steps[k].name,
			    (unsigned long)r, (unsigned long)(res->aiack & AIACK_VALID),
			    (unsigned long)(res->ist >> IST_EXTERNAL_SHIFT), (unsigned int)res->hirq,
			    (unsigned int)res->hirq_mask, _digit(res->entries), ((res->flags & FLAG_CMOK) != 0) ? "C" : "");
			row++;
		}
	}

	char manual[STEP_COUNT + 1];

	for (uint32_t k = 0; k < STEP_COUNT; k++) {
		manual[k] = _steps[k].manual;
	}
	manual[STEP_COUNT] = '\0';

	dbgio_printf(ROW_AT "manual a by step: %s", (unsigned long)MANUAL_ROW, manual);
	dbgio_printf(ROW_AT "C: no CMOK before the request", (unsigned long)LEGEND_ROW);
	dbgio_printf(ROW_AT CLEAR_LINE "complete!", (unsigned long)STATUS_ROW);
}

// ---------- Entry ----------

void
main(void)
{
	// First, before anything of the disc's touches the SCU or the CD block: what was left.
	_boot_aiack = MEMORY_READ(32, SCU(AIACK));
	_boot_ist = MEMORY_READ(32, SCU(IST));
	_boot_hirq = MEMORY_READ(16, CD_BLOCK(CD_HIRQ));
	_boot_hirq_mask = MEMORY_READ(16, CD_BLOCK(CD_HIRQ_MASK));

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	_status("start", 0);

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
