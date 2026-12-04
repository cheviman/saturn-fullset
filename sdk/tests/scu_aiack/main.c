/**
 *    Name:         main.c
 *    Description:  The A-Bus interrupt acknowledge disc (#288). SCU User's Manual 3.6 (Figure 3.23, Table 3.9, p.61):
 *                  AIACK, 25FE00A8H, starts at 0; when an A-Bus interrupt is accepted the acknowledge cycle leaves it
 *                  at 0 and the A-Bus's interrupts are ineffective until the program writes 1. The disc shows AIACK as
 *                  the BIOS leaves it, its read after a write of 0 and of 1, and then, for three cases interleaved
 *                  over three repeats, which of four CD block command ends the SH-2 takes as external interrupt 00:
 *                  "ack" (AIACK 1, the handler writes 1 again: the control, the manual's answer is all four),
 *                  "noack" (AIACK 1, the handler doesn't write it: the manual's answer is the first one only) and
 *                  "zero" (AIACK 0 from the start, the handler writes 1: the manual's answer is none). After the four,
 *                  the CD block's request is taken away and 1 written to AIACK: an entry then ("late") is a request
 *                  the SCU kept while AIACK was 0.
 *                  The source is CMOK, which the CD block raises at each command's end: SAROO, which takes the CD
 *                  block's place on the console, raises SCDQ only with sectors in its buffers (its Firm_MCU's
 *                  saturn_cdc.c), so scu_mac's source never comes there.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#define VERSION			"scu_aiack 0.1.0 (#288)"

// ---------- The screen (intback_display's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define CLEAR_LINE		"\x1b[2K"
#define ROW_AT			"\x1b[%lu;1H"
#define BOOT_ROW		2
#define RW_ROW			3
#define HEADER_ROW		5
#define FIRST_ROW		(HEADER_ROW + 1)
#define MANUAL_ROW		(FIRST_ROW + CASE_COUNT * REPEATS + 1)
#define LEGEND_ROW		(MANUAL_ROW + 1)
#define STATUS_ROW		28

// ---------- The SCU (SCU User's Manual) ----------
// AIACK's bit 0: 1 the A-Bus's interrupts are valid, 0 invalid, read and written (Table 3.9, p.61).
#define AIACK_INVALID		0x00000000UL
#define AIACK_VALID		0x00000001UL
// IST's bits 16-31 are external interrupts 00-15 (Table 2.1, p.27; Table 3.8, p.59): shown as 16 bits.
#define IST_EXTERNAL_SHIFT	16

// ---------- The CD block (Janus's cd-block-internal.h and cd_block_cmd_status_get) ----------
// Its registers from CD_BLOCK(0): HIRQ's bits are cleared by writing them 0, and its interrupt to the SCU is HIRQ and
// HIRQ_MASK; SAROO's FPGA drives it as that level, SS_IRQ = (ss_hirq & ss_hirq_mask) != 0 (FPGA/SSMaster.v).
//? On a console without SAROO, the CD block's own line: not known to the implementation side, and not run here.
#define CD_HIRQ			0x0008
#define CD_HIRQ_MASK		0x000C
#define CD_CR1			0x0018
#define CD_CR2			0x001C
#define CD_CR3			0x0020
#define CD_CR4			0x0024
// CMOK, HIRQ bit 0: "command dispatch possible", raised at a command's end.
#define CD_HIRQ_CMOK		0x0001
// Get Status: CR1-CR4 all 0000H.
#define CD_CMD_GET_STATUS	0x0000

// ---------- The timing ----------
// FRT at the CPU clock / 32: 16 bits are 2.1 M cycles, over 4 fields at 26.8 MHz, so no wrap inside a wait.
#define CYCLES_PER_TICK		32
// A wait for CMOK gives up past this, ~72 ms.
#define TIMEOUT_TICKS		60000
// The time left for an interrupt to be taken, after CMOK or AIACK: ~4.8 ms, hundreds of times an entry's cost.
#define SETTLE_TICKS		4000
// The CPU's interrupt mask during a run: open; the SCU's mask lets the A-Bus in besides what Janus has open.
#define MASK_NONE		0
#define MASK_ALL		15

// ---------- The runs ----------
#define COMMANDS		4
#define REPEATS			3
// The handler's entries by when they came: before the first command, after each command, after the late AIACK write.
#define SLOT_PRE		0
#define SLOT_COMMAND		1
#define SLOT_LATE		(SLOT_COMMAND + COMMANDS)
#define SLOTS			(SLOT_LATE + 1)
// A slot's count shown as one character: above this, '+'.
#define DIGIT_MOST		9
// No entry in the run: its first AIACK and IST show as '-'.
#define NO_ENTRY		0xFFFFFFFFUL

// A run's flags, shown as letters
#define FLAG_BUSY		0x01	// 'B': CMOK never 1 before a command
#define FLAG_CMOK		0x02	// 'C': CMOK never came after a command

typedef struct case_def {
	const char *name;
	uint32_t aiack_start;
	bool handler_acks;
	const char *manual;	// The manual's entries for the four commands
} case_def_t;

static const case_def_t _cases[] = {
	{ "ack",   AIACK_VALID,   true,  "1111" },
	{ "noack", AIACK_VALID,   false, "1000" },
	{ "zero",  AIACK_INVALID, true,  "0000" },
};

#define CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))

typedef struct run {
	uint8_t entries[SLOTS];
	uint8_t flags;
	uint32_t first_aiack;
	uint32_t first_ist;
	uint32_t end_aiack;
	uint32_t end_ist;
} run_t;

static run_t _runs[CASE_COUNT][REPEATS];

// The BIOS's leftovers, read first in main, and the read after each write
static uint32_t _boot_aiack;
static uint32_t _boot_ist;
static uint32_t _rw_read_0;
static uint32_t _rw_read_1;

static volatile uint32_t _slot;
static volatile bool _handler_acks;
static volatile uint8_t _entries[SLOTS];
static volatile uint32_t _first_aiack;
static volatile uint32_t _first_ist;

// External interrupt 00. AIACK and IST are read first, as the acknowledge left them; IST is never written (the SCU
// bulletin, item 07). The CD block's request goes (HIRQ_MASK 0, the level down) before AIACK is written, so a write of
// 1 can't let the same request in again.
static void
_external_handler(void)
{
	const uint32_t aiack = MEMORY_READ(32, SCU(AIACK));
	const uint32_t ist = MEMORY_READ(32, SCU(IST));

	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ_MASK), 0);

	if (_first_aiack == NO_ENTRY) {
		_first_aiack = aiack;
		_first_ist = ist;
	}
	if (_entries[_slot] < 0xFF) {
		_entries[_slot]++;
	}
	if (_handler_acks) {
		MEMORY_WRITE(32, SCU(AIACK), AIACK_VALID);
	}
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// The case and step in progress, shown before the step: a hang shows where it is.
static void
_status(const char *name, uint32_t r, const char *step)
{
	dbgio_printf(ROW_AT CLEAR_LINE "%s rep %lu: %s", (unsigned long)STATUS_ROW, name, (unsigned long)r, step);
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

// Get Status, with CMOK cleared and then let through HIRQ_MASK while the interrupts are held off, so that the
// request rises at the command's end and not at the mask's write (CMOK is 1 while the CD block is idle).
static void
_command_issue(void)
{
	const uint8_t sr_mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);
	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ_MASK), 0);
	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ), (uint16_t)~CD_HIRQ_CMOK);
	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ_MASK), CD_HIRQ_CMOK);
	MEMORY_WRITE(16, CD_BLOCK(CD_CR1), CD_CMD_GET_STATUS);
	MEMORY_WRITE(16, CD_BLOCK(CD_CR2), CD_CMD_GET_STATUS);
	MEMORY_WRITE(16, CD_BLOCK(CD_CR3), CD_CMD_GET_STATUS);
	MEMORY_WRITE(16, CD_BLOCK(CD_CR4), CD_CMD_GET_STATUS);
	cpu_intc_mask_set(sr_mask);
}

static void
_run(const case_def_t *c, run_t *run)
{
	const uint8_t cpu_mask = cpu_intc_mask_get();

	run->flags = 0;

	cpu_intc_mask_set(MASK_ALL);
	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ_MASK), 0);
	for (uint32_t s = 0; s < SLOTS; s++) {
		_entries[s] = 0;
	}
	_slot = SLOT_PRE;
	_first_aiack = NO_ENTRY;
	_first_ist = NO_ENTRY;
	_handler_acks = c->handler_acks;
	MEMORY_WRITE(32, SCU(AIACK), c->aiack_start);
	scu_ic_mask_chg((scu_ic_mask_t)~SCU_IC_MASK_A_BUS, SCU_IC_MASK_NONE);
	cpu_intc_mask_set(MASK_NONE);

	// What was left waiting comes now, counted before the commands.
	_ticks_wait(SETTLE_TICKS);

	for (uint32_t i = 0; i < COMMANDS; i++) {
		if (!_cmok_wait()) {
			run->flags |= FLAG_BUSY;
		}

		_slot = SLOT_COMMAND + i;
		_command_issue();

		if (!_cmok_wait()) {
			run->flags |= FLAG_CMOK;
		}

		_ticks_wait(SETTLE_TICKS);
	}

	// The request taken away, then AIACK valid again: what comes was kept by the SCU.
	_slot = SLOT_LATE;
	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ_MASK), 0);
	run->end_aiack = MEMORY_READ(32, SCU(AIACK));
	run->end_ist = MEMORY_READ(32, SCU(IST));
	MEMORY_WRITE(32, SCU(AIACK), AIACK_VALID);
	_ticks_wait(SETTLE_TICKS);

	cpu_intc_mask_set(MASK_ALL);
	scu_ic_mask_chg(SCU_IC_MASK_ALL, SCU_IC_MASK_A_BUS);
	cpu_intc_mask_set(cpu_mask);

	for (uint32_t s = 0; s < SLOTS; s++) {
		run->entries[s] = _entries[s];
	}
	run->first_aiack = _first_aiack;
	run->first_ist = _first_ist;
}

// Interleaved and counterbalanced: repeat r starts at case r, so each case takes every position.
static void
_measure(void)
{
	scu_ic_ihr_set(SCU_IC_INTERRUPT_EXTERNAL_00, _external_handler);

	for (uint32_t r = 0; r < REPEATS; r++) {
		for (uint32_t n = 0; n < CASE_COUNT; n++) {
			const uint32_t k = (r + n) % CASE_COUNT;

			_status(_cases[k].name, r, "run");
			_run(&_cases[k], &_runs[k][r]);
		}
	}

	scu_ic_ihr_clear(SCU_IC_INTERRUPT_EXTERNAL_00);
}

// ---------- The page ----------

static char
_digit(uint8_t n)
{
	return (n > DIGIT_MOST) ? '+' : (char)('0' + n);
}

static void
_flags_text(uint8_t flags, char *text)
{
	static const char letters[] = "BC";
	uint32_t n = 0;

	for (uint32_t bit = 0; letters[bit] != '\0'; bit++) {
		if ((flags & (1U << bit)) != 0) {
			text[n++] = letters[bit];
		}
	}
	text[n] = '\0';
}

// A run's row: entries before (p), at each command (1234), late (l); AIACK and IST's external bits at the first
// entry (a1, ist1) and at the end, before the late write (aE, istE); flags.
static void
_page(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(ROW_AT "boot aiack %08lx ist %08lx", (unsigned long)BOOT_ROW, (unsigned long)_boot_aiack,
	    (unsigned long)_boot_ist);
	dbgio_printf(ROW_AT "rw w0 r%08lx w1 r%08lx", (unsigned long)RW_ROW, (unsigned long)_rw_read_0,
	    (unsigned long)_rw_read_1);
	dbgio_printf(ROW_AT "case  r p 1234 l a1 ist1 aE istE fl", (unsigned long)HEADER_ROW);

	uint32_t row = FIRST_ROW;

	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		for (uint32_t r = 0; r < REPEATS; r++) {
			const run_t * const run = &_runs[k][r];
			char flags[4];
			char first_aiack[2] = { '-', '\0' };
			char first_ist[5] = { '-', '-', '-', '-', '\0' };

			_flags_text(run->flags, flags);

			if (run->first_aiack != NO_ENTRY) {
				first_aiack[0] = _digit((uint8_t)(run->first_aiack & AIACK_VALID));
				for (uint32_t d = 0; d < 4; d++) {
					const uint32_t nibble = (run->first_ist >> (IST_EXTERNAL_SHIFT + 12 - (d * 4))) & 0xF;

					first_ist[d] = "0123456789abcdef"[nibble];
				}
			}

			dbgio_printf(ROW_AT "%-5s %lu %c %c%c%c%c %c %s  %s %lu  %04lx %s", (unsigned long)row, _cases[k].name,
			    (unsigned long)r, _digit(run->entries[SLOT_PRE]), _digit(run->entries[SLOT_COMMAND]),
			    _digit(run->entries[SLOT_COMMAND + 1]), _digit(run->entries[SLOT_COMMAND + 2]),
			    _digit(run->entries[SLOT_COMMAND + 3]), _digit(run->entries[SLOT_LATE]), first_aiack, first_ist,
			    (unsigned long)(run->end_aiack & AIACK_VALID), (unsigned long)(run->end_ist >> IST_EXTERNAL_SHIFT),
			    flags);
			row++;
		}
	}

	dbgio_printf(ROW_AT "manual: ack %s noack %s zero %s", (unsigned long)MANUAL_ROW, _cases[0].manual,
	    _cases[1].manual, _cases[2].manual);
	dbgio_printf(ROW_AT "B busy before, C no CMOK after", (unsigned long)LEGEND_ROW);
	dbgio_printf(ROW_AT CLEAR_LINE "complete!", (unsigned long)STATUS_ROW);
}

// ---------- Entry ----------

void
main(void)
{
	// First, before anything of the disc's touches the SCU or the CD block: what the BIOS left.
	_boot_aiack = MEMORY_READ(32, SCU(AIACK));
	_boot_ist = MEMORY_READ(32, SCU(IST));

	// The register's own read and write (Table 3.9: read and written): the manual's answer is 0, then 1.
	MEMORY_WRITE(32, SCU(AIACK), AIACK_INVALID);
	_rw_read_0 = MEMORY_READ(32, SCU(AIACK));
	MEMORY_WRITE(32, SCU(AIACK), AIACK_VALID);
	_rw_read_1 = MEMORY_READ(32, SCU(AIACK));

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	_status("start", 0, "measure");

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
