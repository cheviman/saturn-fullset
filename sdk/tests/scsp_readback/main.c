/**
 *    Name:         main.c
 *    Description:  The SCSP readback disc (#291): writes the common control registers $400-$42F with all 1s and all
 *                  0s, a word at a time, and reads each back after each write, first from the master SH-2 with the
 *                  68000 stopped, then from the 68000 (m68k.c), one step at a time. Slot 0's SA[15:0], (R/W), is the
 *                  control. Shown on the screen for a console photo.
 *                  0.2.0: 0.1.0 hung on the console after the 68000 started ("68000: pass" and nothing else,
 *                  04-12-2026): now every step, the SH-2's and the 68000's, is on the status row before it runs, each
 *                  row of the table is shown as soon as it is read, the 68000 does one step a command, every wait
 *                  gives up on the FRT and on a count of reads too, and the unnamed $40A-$410 go last.
 *    Version:      0.2.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 *
 *    ST-077-R2 p. 35: a write-only register (or bit) reads 0. The native emulator reads them 0 since d6d7a1a6
 *    (SystemBus::_scspReadMask), and the manual disagrees with itself on MCIEB and MCIRE (text (R), Figure 4.63 W,
 *    p. 97): this disc is the console's answer, register by register, from both CPUs.
 *
 *    The screen: a row a register (scsp_readback.h's order), its two patterns, each as written (wr), as the SH-2 read
 *    it (sh2) and as the 68000 read it (68k), "----" for a read not made; a '*' at the end when the two CPUs read it
 *    differently. If something hangs, the status row names the step that was running and the rows above it are
 *    already there. A wait that gives up is named on the status row at the end.
 */

#include <janus.h>

#include "scsp_readback.h"

#define VERSION			"scsp_readback 0.2.0 (#291)"

// ---------- The screen (intback_display's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define CLEAR_LINE		"\x1b[2K"
#define ROW_AT			"\x1b[%lu;1H"
#define CELL_AT			"\x1b[%lu;%luH"
// 28 rows of 8 lines at 224 lines: the version, the header, a row a register (25), the status.
#define HEADER_ROW		2
#define FIRST_ROW		3
#define STATUS_ROW		28
// The columns of a row: "rrr wwww ssss mmmm  wwww ssss mmmm *"
#define COL_SH2(p)		((p) == 0 ? 10 : 26)
#define COL_M68K(p)		((p) == 0 ? 15 : 31)
#define COL_MARK		36

// ---------- The SCSP as the SH-2 sees it ----------
// SCSP(x) is 0x25B00000 + x, cache-through (libjanus's map.h); sound RAM is 0x25A00000, written in 16-bit words as
// tests/m68k does.
#define SCSP_REG(off)		(*(volatile uint16_t *)SCSP(off))
#define SOUND_RAM_WORD(addr)	(*(volatile uint16_t *)(0x25A00000UL + (addr)))
#define MAILBOX_WORD(w)		SOUND_RAM_WORD(RB_MAILBOX + 2 * (w))
// The DSP's program, MPRO: 128 steps of 64 bits at $800-$BFF (ST-077-R2 p. 104). Cleared before RBL and RBP are
// written, so no step reads or writes the ring buffer wherever they point it.
#define SCSP_MPRO		0x800
#define SCSP_MPRO_END		0xC00
// What $400 is left at: MEM4MB, everything else 0 (DAC18B 0, MVOL 0, silent).
#define SCSP_400_REST		RB_MEM4MB

// ---------- The 68000's program ----------
// Put in this one by saturn_embed_m68k_program (CMakeLists.txt).
extern const uint8_t rb68k_m68k[];
extern const uint8_t rb68k_m68k_end[];

// ---------- The waits ----------
// FRT at the CPU clock / 32: a slice of 50000 ticks is 1.6 M cycles, ~60 ms at 26.8 MHz, under the 16-bit wrap. The
// 68000's start is given 40 slices (~2.4 s), a step 10 (~0.6 s) for one write and one read. A wait also gives up
// after POLLS_PER_SLICE reads a slice, so an FRT that doesn't count can't hold it: a read of sound RAM takes more
// than 16 cycles, so the reads never end a slice before the FRT would.
#define SLICE_TICKS		50000
#define START_SLICES		40
#define STEP_SLICES		10
#define POLLS_PER_SLICE		100000

static const uint16_t _regs[RB_REG_COUNT] = RB_REG_LIST;
static uint16_t _sh2[RB_REG_COUNT][RB_PATTERN_COUNT];
static uint16_t _m68k[RB_REG_COUNT][RB_PATTERN_COUNT];
static bool _m68k_read[RB_REG_COUNT];

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// The step about to run, on the status row and on the screen before it runs
static void
_status(const char *step)
{
	dbgio_printf(ROW_AT CLEAR_LINE "%s", (unsigned long)STATUS_ROW, step);
	_screen_show();
}

static void
_status_step(const char *cpu, uint32_t i, uint32_t p)
{
	dbgio_printf(ROW_AT CLEAR_LINE "%s: reg %03x p%lu", (unsigned long)STATUS_ROW, cpu, (unsigned int)_regs[i],
	    (unsigned long)p);
	_screen_show();
}

static void
_cell(uint32_t i, uint32_t col, uint16_t value)
{
	dbgio_printf(CELL_AT "%04x", (unsigned long)(FIRST_ROW + i), (unsigned long)col, (unsigned int)value);
}

// Every row as it starts: the register and its two patterns, the reads not made yet as "----"
static void
_table_head(void)
{
	dbgio_printf(ROW_AT "reg wr1  sh2  68k   wr0  sh2  68k", (unsigned long)HEADER_ROW);

	for (uint32_t i = 0; i < RB_REG_COUNT; i++) {
		const uint16_t reg = _regs[i];

		dbgio_printf(ROW_AT "%03x %04x ---- ----  %04x ---- ----", (unsigned long)(FIRST_ROW + i),
		    (unsigned int)reg, (unsigned int)RB_PATTERN(reg, 0), (unsigned int)RB_PATTERN(reg, 1));
	}
}

// Every source disabled, every level 0, nothing pending (scsp_readback.h): the start of each CPU's pass.
static void
_interrupts_off(void)
{
	SCSP_REG(RB_SCIEB) = 0;
	SCSP_REG(RB_SCILV0) = 0;
	SCSP_REG(RB_SCILV1) = 0;
	SCSP_REG(RB_SCILV2) = 0;
	SCSP_REG(RB_MCIEB) = 0;
	SCSP_REG(RB_SCIRE) = RB_RESET_ALL;
	SCSP_REG(RB_MCIRE) = RB_RESET_ALL;
}

// The SH-2's pass, the 68000 stopped: the same writes and reads as m68k.c's.
static void
_sh2_pass(void)
{
	_status("SH-2: interrupts off");
	_interrupts_off();

	for (uint32_t i = 0; i < RB_REG_COUNT; i++) {
		const uint16_t reg = _regs[i];

		for (uint32_t p = 0; p < RB_PATTERN_COUNT; p++) {
			_status_step("SH-2", i, p);
			SCSP_REG(reg) = RB_PATTERN(reg, p);
			_sh2[i][p] = SCSP_REG(reg);
			_cell(i, COL_SH2(p), _sh2[i][p]);
		}
	}

	_status("SH-2: pending cleared");
	SCSP_REG(RB_SCIRE) = RB_RESET_ALL;
	SCSP_REG(RB_MCIRE) = RB_RESET_ALL;
}

// Waits for a mailbox word to read `value`, at most `slices` slices: whether it did
static bool
_mailbox_wait(uint32_t word, uint16_t value, uint32_t slices)
{
	for (uint32_t s = 0; s < slices; s++) {
		cpu_frt_count_set(0);

		for (uint32_t polls = 0; polls < POLLS_PER_SLICE; polls++) {
			if (MAILBOX_WORD(word) == value) {
				return true;
			}
			if (cpu_frt_count_get() >= SLICE_TICKS) {
				break;
			}
		}
	}

	return false;
}

// How the 68000's pass ended
#define PASS_DONE		0
#define PASS_NO_START		1	// RB_ALIVE never came
#define PASS_STUCK		2	// a step's answer never came

static uint32_t _stuck_step;

// Loads and starts the 68000 and has it do every step, one command at a time: PASS_DONE, or the wait that gave up.
static uint32_t
_m68k_pass(void)
{
	// Stopped before its memory is written (tests/m68k/main.c), the image a word at a time; the link script ends it on
	// a word.
	_status("68000: SNDOFF");
	smpc_smc_sndoff_call();

	_status("68000: copy");
	const uint16_t *src = (const uint16_t *)(const void *)rb68k_m68k;
	const uint16_t * const end = (const uint16_t *)(const void *)rb68k_m68k_end;
	uint32_t addr = 0;

	while (src < end) {
		SOUND_RAM_WORD(addr) = *src++;
		addr += 2;
	}
	for (uint32_t w = 0; w < RB_MAILBOX_WORDS; w++) {
		MAILBOX_WORD(w) = 0;
	}

	_status("68000: SNDON");
	smpc_smc_sndon_call();

	_status("68000: wait start");
	if (!_mailbox_wait(RB_M_ALIVE, RB_ALIVE, START_SLICES)) {
		return PASS_NO_START;
	}

	for (uint32_t step = 0; step < RB_STEP_COUNT; step++) {
		const uint32_t i = step / RB_PATTERN_COUNT;
		const uint32_t p = step % RB_PATTERN_COUNT;
		const uint16_t command = (uint16_t)(step + 1);

		_status_step("68k", i, p);
		MAILBOX_WORD(RB_M_COMMAND) = command;

		if (!_mailbox_wait(RB_M_ANSWER, command, STEP_SLICES)) {
			_stuck_step = step;
			return PASS_STUCK;
		}

		_m68k[i][p] = MAILBOX_WORD(RB_M_RESULT);
		_cell(i, COL_M68K(p), _m68k[i][p]);
		if (p == RB_PATTERN_COUNT - 1) {
			_m68k_read[i] = true;
		}
	}

	return PASS_DONE;
}

// A '*' where both CPUs read a register and read it differently
static void
_marks(void)
{
	for (uint32_t i = 0; i < RB_REG_COUNT; i++) {
		if (_m68k_read[i] && ((_sh2[i][0] != _m68k[i][0]) || (_sh2[i][1] != _m68k[i][1]))) {
			dbgio_printf(CELL_AT "*", (unsigned long)(FIRST_ROW + i), (unsigned long)COL_MARK);
		}
	}
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	_table_head();

	// The BIOS's 68000 stopped, so nothing else writes the registers, and the DSP's program cleared.
	_status("SH-2: SNDOFF");
	smpc_smc_sndoff_call();
	_status("SH-2: MPRO clear");
	for (uint32_t off = SCSP_MPRO; off < SCSP_MPRO_END; off += 2) {
		SCSP_REG(off) = 0;
	}

	_sh2_pass();

	const uint32_t pass = _m68k_pass();

	// The 68000 stopped again and $400 left silent, whatever happened.
	_status("end: SNDOFF");
	smpc_smc_sndoff_call();
	_status("end: interrupts off");
	_interrupts_off();
	SCSP_REG(RB_MEM4MB_REG) = SCSP_400_REST;

	_marks();
	if (pass == PASS_DONE) {
		_status("complete!");
	} else if (pass == PASS_NO_START) {
		_status("TIMEOUT: 68000 never started");
	} else {
		dbgio_printf(ROW_AT CLEAR_LINE "TIMEOUT: 68k reg %03x p%lu", (unsigned long)STATUS_ROW,
		    (unsigned int)_regs[_stuck_step / RB_PATTERN_COUNT],
		    (unsigned long)(_stuck_step % RB_PATTERN_COUNT));
		_screen_show();
	}

	for (;;) {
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
