/**
 *    Name:         main.c
 *    Description:  The SCSP readback disc (#291): writes the common control registers $400-$42F with all 1s and all
 *                  0s, a word at a time, and reads each back after each write, first from the master SH-2 with the
 *                  68000 stopped, then from the 68000 (m68k.c). Slot 0's SA[15:0], (R/W), is the control. Shown on
 *                  the screen for a console photo.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 *
 *    ST-077-R2 p. 35: a write-only register (or bit) reads 0. The native emulator reads them 0 since 0159d24c
 *    (SystemBus::_scspReadMask), and the manual disagrees with itself on MCIEB and MCIRE (text (R), Figure 4.63 W,
 *    p. 97): this disc is the console's answer, register by register, from both CPUs.
 *
 *    The screen: a row a register, its two patterns, each as written (wr), as the SH-2 read it (sh2) and as the 68000
 *    read it (68k); a '*' at the end when the two CPUs read it differently. The last row is the control. A wait that
 *    gives up says which step on the status row, and the table is still shown.
 */

#include <janus.h>

#include "scsp_readback.h"

#define VERSION			"scsp_readback 0.1.0 (#291)"

// ---------- The screen (intback_display's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define CLEAR_LINE		"\x1b[2K"
#define ROW_AT			"\x1b[%lu;1H"
// 28 rows of 8 lines at 224 lines: the version, the header, a row a register (25), the status.
#define HEADER_ROW		2
#define FIRST_ROW		3
#define STATUS_ROW		28

// ---------- The SCSP as the SH-2 sees it ----------
// SCSP(x) is 0x25B00000 + x, cache-through (libjanus's map.h); sound RAM is 0x25A00000, written in 16-bit words as
// tests/m68k does.
#define SCSP_REG(off)		(*(volatile uint16_t *)SCSP(off))
#define SOUND_RAM_WORD(addr)	(*(volatile uint16_t *)(0x25A00000UL + (addr)))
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
// FRT at the CPU clock / 32: a slice of 50000 ticks is 1.6 M cycles, ~60 ms at 26.8 MHz, under the 16-bit wrap.
// The 68000's whole pass is 50 writes and 50 reads; 40 slices, ~2.4 s, is a 68000 that isn't running it.
#define SLICE_TICKS		50000
#define TIMEOUT_SLICES		40

static uint16_t _sh2[RB_REG_COUNT][RB_PATTERN_COUNT];
static uint16_t _m68k[RB_REG_COUNT][RB_PATTERN_COUNT];

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_status(const char *step)
{
	dbgio_printf(ROW_AT CLEAR_LINE "%s", (unsigned long)STATUS_ROW, step);
	_screen_show();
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
	_interrupts_off();

	for (uint32_t i = 0; i < RB_REG_COUNT; i++) {
		const uint32_t reg = RB_REG(i);

		for (uint32_t p = 0; p < RB_PATTERN_COUNT; p++) {
			SCSP_REG(reg) = RB_PATTERN(reg, p);
			_sh2[i][p] = SCSP_REG(reg);
		}
	}

	SCSP_REG(RB_SCIRE) = RB_RESET_ALL;
	SCSP_REG(RB_MCIRE) = RB_RESET_ALL;
}

// Waits for a mailbox word to read `value`, at most TIMEOUT_SLICES slices: whether it did
static bool
_mailbox_wait(uint32_t word, uint16_t value)
{
	for (uint32_t s = 0; s < TIMEOUT_SLICES; s++) {
		cpu_frt_count_set(0);

		while (cpu_frt_count_get() < SLICE_TICKS) {
			if (SOUND_RAM_WORD(RB_MAILBOX + 2 * word) == value) {
				return true;
			}
		}
	}

	return false;
}

// How the 68000's pass ended
#define PASS_DONE		0
#define PASS_NO_START		1	// RB_ALIVE never came
#define PASS_STUCK		2	// the step stopped moving before RB_STEP_DONE

static uint16_t _stuck_step;

// Loads and starts the 68000's pass and waits for it: PASS_DONE, or the wait that gave up.
static uint32_t
_m68k_pass(void)
{
	// Stopped before its memory is written (tests/m68k/main.c), the image a word at a time; the link script ends it on
	// a word.
	smpc_smc_sndoff_call();

	const uint16_t *src = (const uint16_t *)(const void *)rb68k_m68k;
	const uint16_t * const end = (const uint16_t *)(const void *)rb68k_m68k_end;
	uint32_t addr = 0;

	while (src < end) {
		SOUND_RAM_WORD(addr) = *src++;
		addr += 2;
	}
	for (uint32_t w = 0; w < RB_MAILBOX_WORDS; w++) {
		SOUND_RAM_WORD(RB_MAILBOX + 2 * w) = 0;
	}

	_status("68000: start");
	smpc_smc_sndon_call();

	if (!_mailbox_wait(RB_M_ALIVE, RB_ALIVE)) {
		return PASS_NO_START;
	}

	_status("68000: pass");

	if (!_mailbox_wait(RB_M_STEP, RB_STEP_DONE)) {
		_stuck_step = SOUND_RAM_WORD(RB_MAILBOX + 2 * RB_M_STEP);
		return PASS_STUCK;
	}

	for (uint32_t i = 0; i < RB_REG_COUNT; i++) {
		for (uint32_t p = 0; p < RB_PATTERN_COUNT; p++) {
			_m68k[i][p] = SOUND_RAM_WORD(RB_MAILBOX + 2 * (RB_M_RESULTS + i * RB_PATTERN_COUNT + p));
		}
	}

	return PASS_DONE;
}

static void
_table(void)
{
	dbgio_printf(ROW_AT "reg wr1  sh2  68k   wr0  sh2  68k", (unsigned long)HEADER_ROW);

	for (uint32_t i = 0; i < RB_REG_COUNT; i++) {
		const uint32_t reg = RB_REG(i);
		const bool differ = (_sh2[i][0] != _m68k[i][0]) || (_sh2[i][1] != _m68k[i][1]);

		dbgio_printf(ROW_AT "%03x %04x %04x %04x  %04x %04x %04x%s", (unsigned long)(FIRST_ROW + i),
		    (unsigned int)reg, (unsigned int)RB_PATTERN(reg, 0), (unsigned int)_sh2[i][0],
		    (unsigned int)_m68k[i][0], (unsigned int)RB_PATTERN(reg, 1), (unsigned int)_sh2[i][1],
		    (unsigned int)_m68k[i][1], differ ? " *" : "");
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
	_status("SH-2: pass");

	// The BIOS's 68000 stopped, so nothing else writes the registers, and the DSP's program cleared.
	smpc_smc_sndoff_call();
	for (uint32_t off = SCSP_MPRO; off < SCSP_MPRO_END; off += 2) {
		SCSP_REG(off) = 0;
	}

	_sh2_pass();

	const uint32_t pass = _m68k_pass();

	// The 68000 stopped again and $400 left silent, whatever happened.
	smpc_smc_sndoff_call();
	_interrupts_off();
	SCSP_REG(RB_MEM4MB_REG) = SCSP_400_REST;

	_table();
	if (pass == PASS_DONE) {
		_status("complete!");
	} else if (pass == PASS_NO_START) {
		_status("TIMEOUT: 68000 never started");
	} else {
		const uint32_t row = _stuck_step / RB_PATTERN_COUNT;

		dbgio_printf(ROW_AT CLEAR_LINE "TIMEOUT: 68000 step %u reg %03x p%u", (unsigned long)STATUS_ROW,
		    (unsigned int)_stuck_step, (unsigned int)((row < RB_REG_COUNT) ? RB_REG(row) : 0),
		    (unsigned int)(_stuck_step % RB_PATTERN_COUNT));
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
