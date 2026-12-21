/**
 *    Name:         saroo.c
 *    Description:  The SAROO's switch between its own CD block and the console's own drive (#902), saroo.h.
 *    Version:      0.1.4
 *    Created:      20-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>

#include <cd-block.h>
#include <saroo.h>

#include "cd-block-internal.h"

/* Get Status (00H) as CR1-CR4 carry it: the command code in CR1's high byte, no parameters. */
#define GET_STATUS_CR1		0x0000U
#define GET_STATUS_CR		0x0000U

/* Raises the SAROO's CMOK, down once the console's block has had a command. The console's HIRQ writes clear the
 * SAROO's HIRQ too, whatever bit 15 says (tpunix/SAROO, FPGA/SSMaster.v, ss_hirq_clr), and its microcontroller drops
 * every command while bit 15 is clear (Firm_MCU/Saturn/saturn_cdc.c, cdc_cmd_process()), so no answer raises CMOK
 * again; only an answered command does (cdc_cmd_process(), HIRQ = hirq | HIRQ_CMOK). With bit 15 set, a write to CR4
 * has it read CR1-CR4 and answer (Firm_MCU/Saturn/saturn_main.c, sirq_task()). The registers are written straight:
 * cd_block_cmd_execute() refuses a block whose CMOK is down. cd_block_on() waits for CMOK after it, bounded.
 * Without it the console run stopped in saroo_cd_block_saroo(), after track 1 had played (sdk/tests/saroo_cd 0.1.0,
 * #903); with it the call returned 0 within the field it started in, HIRQ read 0DC1 after it (CMOK up), and the file
 * read whole from the SD (saroo_cd 0.1.1, US Model 2, a music CD, 21-12-2026, #903). */
static void
_cmok_raise(void)
{
	if ((MEMORY_READ(16, CD_BLOCK(HIRQ)) & CMOK) != 0) {
		return;
	}

	MEMORY_WRITE(16, CD_BLOCK(CR1), GET_STATUS_CR1);
	MEMORY_WRITE(16, CD_BLOCK(CR2), GET_STATUS_CR);
	MEMORY_WRITE(16, CD_BLOCK(CR3), GET_STATUS_CR);
	MEMORY_WRITE(16, CD_BLOCK(CR4), GET_STATUS_CR);
}

bool
saroo_detect(void)
{
	return MEMORY_READ(16, SAROO_ID_ADDR) == SAROO_ID_CODE;
}

int
saroo_cd_block_console(void)
{
	if (!saroo_detect()) {
		return SAROO_ERROR_ABSENT;
	}

	const uint16_t ctrl = MEMORY_READ(16, SAROO_CTRL_ADDR);

	MEMORY_WRITE(16, SAROO_CTRL_ADDR, ctrl & (uint16_t)~SAROO_CTRL_CD_BLOCK);

	/* The console's block reads FFFF from here, held since the SAROO's menu (cd_block_on() sends CDON then); one that
	 * runs gets only cd_block_init(). */
	return cd_block_on();
}

int
saroo_cd_block_saroo(void)
{
	if (!saroo_detect()) {
		return SAROO_ERROR_ABSENT;
	}

	/* The console's block held, as the SAROO's menu leaves it, so the next saroo_cd_block_console() finds it so.
	 * CDOFF holds a block whose drive plays within a field, and the drive keeps spinning under it (saroo_cd 0.1.2,
	 * #903). No stop first: saroo_cd 0.1.3's library stopped the drive here, and the drive still stuck in BUSY from a
	 * run's first hand-over, before any CDOFF of ours, while 0.1.2 handed back a playing drive and the next hand-over
	 * came up (#909). */
	cd_block_off();

	const uint16_t ctrl = MEMORY_READ(16, SAROO_CTRL_ADDR);

	MEMORY_WRITE(16, SAROO_CTRL_ADDR, ctrl | SAROO_CTRL_CD_BLOCK);

	_cmok_raise();

	/* The SAROO's block never reads FFFF, so cd_block_on() sends no CDON: it starts the block afresh and waits for its
	 * drive. On the console the file read whole from the SD after it (saroo_cd 0.1.1, #903). */
	return cd_block_on();
}
