/**
 *    Name:         main.c
 *    Description:  The CDRES disc (#420): the SMPC's INTBACK status read as the first thing the program does, then
 *                  after CDOFF and after CDON, with OREG0, OREG8-11 and OREG31 shown on the screen and CDRES (OREG11
 *                  b6) spelt out. It writes what it read to VDP2 VRAM, which sdk/tests/cdres.py reads.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The first read is the state the program inherits from the boot ROM (and, on a console with SAROO, from SAROO's
 *    firmware, which runs before the disc): no program can issue an INTBACK earlier than that. The disc judges the
 *    first read against nothing: what the console answers is what #420 asks. The CDOFF and CDON reads are the control
 *    (ST-169-R1 p.27-28 and p.40), where the answer is known.
 *
 *    The program never calls input_init(), so Janus never sends its own INTBACK (as sdk/tests/cartcode/main.c): the
 *    SMPC is this program's alone.
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>

#include "cdres_test.h"

#define VERSION			"cdres 0.1.0 (#420)"

// INTBACK's parameters to acquire only the SMPC status (ST-169-R1 p.42, "Method for Acquiring Only SMPC
// Status"): IREG0 01H returns the status; IREG1 00H has PEN at 0, so no peripheral data follows and the command ends
// by itself; IREG2 is always F0H.
#define INTBACK_IREG0_STATUS	0x01
#define INTBACK_IREG1_NO_PERIPH	0x00
#define INTBACK_IREG2		0xF0

// The status bytes (ST-169-R1 p.39-41).
#define OREG_STATUS		0	/* STE b7, RESD b6 */
#define OREG_CARTRIDGE_CODE	8
#define OREG_AREA_CODE		9
#define OREG_SYSTEM_STATUS_1	10
#define OREG_SYSTEM_STATUS_2	11
#define OREG_ECHO		31	/* the command code, every command's result (Table 2.2) */

#define BYTE_MASK		0xFFUL
#define SHIFT_8			8
#define SHIFT_16		16
#define SHIFT_24		24

#define SAROO_ID		(*(volatile uint16_t *)CDRES_SAROO_ID_ADDR)
#define RECORD			((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + CDRES_RECORD_OFFSET))

// The screen, for a console: ESC [ row ; col H, as sdk/tests/cr_latches. AT() takes literal numbers only.
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define PAGE_FIELDS		480	// 8 s at 60 Hz: the page is shown again, so a photo can be taken at any time
#define FIRST_READ_ROW		5

// The back screen: blue while the reads run, black when they are done (yellow text reads best on black on a TV).
// Not green or red: the disc judges nothing.
#define COLOR_RUNNING		RGB1555(1, 0, 0, 16)
#define COLOR_DONE		RGB1555(1, 0, 0, 0)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)

static uint32_t _record[CDRES_RECORD_WORDS];

static const char * const _read_names[CDRES_READS] = {
	[CDRES_READ_FIRST] = "first",
	[CDRES_READ_CDOFF] = "CDOFF",
	[CDRES_READ_CDON] = "CDON ",
};

// Commands go out after VBLANK-OUT: the SMPC runs its own tasks for 300 us from VBLANK-IN, and no command may be
// issued then (ST-169-R1 p.17, "Command Issue Timing"). VBLANK-OUT is the whole blanking period later.
static void
_command_window_wait(void)
{
	vdp2_tvmd_vblank_in_wait();
	vdp2_tvmd_vblank_out_wait();
}

// SF to 1 first, then the parameters, then the command, then wait for SF to fall (ST-169-R1 section 2.2, as
// Janus's smpc_smc_hold does, #792): the result parameters are set when SF is 0 again, and the lock is kept until they
// are read, so no other command can begin and overwrite them (#757).
static void
_intback_status(uint32_t read)
{
	static const uint8_t iregs[] = { INTBACK_IREG0_STATUS, INTBACK_IREG1_NO_PERIPH, INTBACK_IREG2 };

	_command_window_wait();
	const bool held = smpc_smc_hold(SMPC_SMC_INTBACK, iregs, sizeof(iregs));
	smpc_smc_wait();

	uint32_t * const rec = &_record[CDRES_W_READ + CDRES_READ_WORDS * read];

	rec[0] = ((uint32_t)MEMORY_READ(8, OREG(OREG_CARTRIDGE_CODE)) << SHIFT_24) |
	    ((uint32_t)MEMORY_READ(8, OREG(OREG_AREA_CODE)) << SHIFT_16) |
	    ((uint32_t)MEMORY_READ(8, OREG(OREG_SYSTEM_STATUS_1)) << SHIFT_8) |
	    (uint32_t)MEMORY_READ(8, OREG(OREG_SYSTEM_STATUS_2));
	rec[1] = ((uint32_t)MEMORY_READ(8, OREG(OREG_STATUS)) << SHIFT_8) | (uint32_t)MEMORY_READ(8, OREG(OREG_ECHO));

	smpc_smc_release(held);
}

static uint32_t
_command(uint8_t command)
{
	_command_window_wait();
	return smpc_smc_call(command);
}

static void
_page(void)
{
	dbgio_printf("\x1b[2J" AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "SAROO ID %04lX (%s)", _record[CDRES_W_SAROO_ID],
	    (_record[CDRES_W_SAROO_ID] == CDRES_SAROO_ID) ? "SAROO" : "no SAROO");
	dbgio_printf(AT(4, 1) "      OREG0  8  9 10 11 31 CDRES");

	for (uint32_t r = 0; r < CDRES_READS; r++) {
		const uint32_t * const rec = &_record[CDRES_W_READ + CDRES_READ_WORDS * r];

		dbgio_printf("\x1b[%lu;1H%s    %02lX %02lX %02lX %02lX %02lX %02lX   %s", FIRST_READ_ROW + r, _read_names[r],
		    (rec[1] >> SHIFT_8) & BYTE_MASK, (rec[0] >> SHIFT_24) & BYTE_MASK, (rec[0] >> SHIFT_16) & BYTE_MASK,
		    (rec[0] >> SHIFT_8) & BYTE_MASK, rec[0] & BYTE_MASK, rec[1] & BYTE_MASK,
		    ((rec[0] & CDRES_OREG11_CDRES) != 0) ? "1" : "0");
	}

	dbgio_printf(AT(9, 1) "echo CDOFF %02lX CDON %02lX",
	    (_record[CDRES_W_ECHOES] >> SHIFT_8) & BYTE_MASK, _record[CDRES_W_ECHOES] & BYTE_MASK);
	dbgio_printf(AT(10, 1) "control: CDOFF 0, CDON 1 (p.27-28)");
	dbgio_printf(AT(12, 1) "complete! page 1 of 1");
}

void
main(void)
{
	// The display on before the first wait: TVSTAT's VBLANK is valid only with TVMD's DISP set (ST-058-R2,
	// TVSTAT 180004H), so VBLANK-OUT never comes until user_init's display reaches the VDP2.
	vdp2_sync();
	vdp2_sync_wait();

	_intback_status(CDRES_READ_FIRST);
	_record[CDRES_W_SAROO_ID] = SAROO_ID;

	const uint32_t echo_off = _command(SMPC_SMC_CDOFF);
	_intback_status(CDRES_READ_CDOFF);
	const uint32_t echo_on = _command(SMPC_SMC_CDON);
	_intback_status(CDRES_READ_CDON);

	_record[CDRES_W_ECHOES] = (echo_off << SHIFT_8) | echo_on;
	_record[CDRES_W_DONE] = CDRES_DONE;

	for (uint32_t w = 0; w < CDRES_RECORD_WORDS; w++) {
		RECORD[w] = _record[w];
	}

	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_DONE);

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	while (true) {
		_page();
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();
}
