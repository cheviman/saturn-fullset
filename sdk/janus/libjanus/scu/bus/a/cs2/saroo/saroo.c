/**
 *    Name:         saroo.c
 *    Description:  The SAROO's switch between its own CD block and the console's own drive (#902), saroo.h.
 *    Version:      0.1.3
 *    Created:      20-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>

#include <cd-block.h>
#include <saroo.h>

#include <vdp2/tvmd.h>

#include "cd-block-internal.h"

/* What every register of a block CDOFF holds reads (cd-block_power.c, #280). */
#define HELD_READ		0xFFFFU

/* The drive's status in Get Status's CR1, its high byte's low nibble (cd-block/cmd.h's CD_STATUS_*). */
#define STATUS_CODE_MASK	0x0FU

/* The stop's bound, in fields: a guard, not a time of the hardware. After cd_block_cdda_stop() the console's drive read
 * STANDBY 60 fields later (saroo_cd 0.1.1, #903). */
#define STOP_FIELDS_MAX		300U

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
/* Stops the console's drive before CDOFF holds its block: held while it played, it kept spinning (Sebas heard it), and
 * the next CDON's block read BUSY past cd_block_on()'s 900-field bound (saroo_cd 0.1.2, a music CD, #903). Held while
 * it was paused (a game disc) or empty, the next CDON brought it back as the first did. Waits for
 * Get Status to read the drive at rest: STANDBY after the stop, or no disc, the lid open or an error, where nothing
 * spins. //? That the stop is enough is saroo_cd 0.1.3's console run to show, against 0.1.2's. */
static void
_drive_stop(void)
{
	if (MEMORY_READ(16, CD_BLOCK(HIRQ)) == HELD_READ) {
		return;
	}

	(void)cd_block_cdda_stop();

	for (uint32_t fields = 0; fields < STOP_FIELDS_MAX; fields++) {
		cd_block_status_t status;

		if (cd_block_cmd_status_get(&status) == 0) {
			switch (status.cd_status & STATUS_CODE_MASK) {
			case CD_STATUS_BUSY:
			case CD_STATUS_PAUSE:
			case CD_STATUS_PLAY:
			case CD_STATUS_SEEK:
			case CD_STATUS_SCAN:
			case CD_STATUS_RETRY:
				break;
			default:
				return;
			}
		}

		vdp2_tvmd_vblank_in_next_wait(1);
	}
}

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

	/* The console's block held, as the SAROO's menu leaves it, so the next saroo_cd_block_console() finds it so; its
	 * drive stopped first. CDOFF on a drive that plays holds the block and the music stops reaching the SCSP once
	 * bit 15 is set, but the drive keeps spinning (saroo_cd 0.1.2, #903). */
	_drive_stop();
	cd_block_off();

	const uint16_t ctrl = MEMORY_READ(16, SAROO_CTRL_ADDR);

	MEMORY_WRITE(16, SAROO_CTRL_ADDR, ctrl | SAROO_CTRL_CD_BLOCK);

	_cmok_raise();

	/* The SAROO's block never reads FFFF, so cd_block_on() sends no CDON: it starts the block afresh and waits for its
	 * drive. On the console the file read whole from the SD after it (saroo_cd 0.1.1, #903). */
	return cd_block_on();
}
