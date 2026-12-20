/**
 *    Name:         saroo.c
 *    Description:  The SAROO's switch between its own CD block and the console's own drive (#902), saroo.h.
 *    Version:      0.1.0
 *    Created:      20-12-2026
 *    Modified:     20-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>

#include <cd-block.h>
#include <saroo.h>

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
	 * //? What CDOFF does to a drive that plays (its motor, its audio) is not measured. */
	cd_block_off();

	const uint16_t ctrl = MEMORY_READ(16, SAROO_CTRL_ADDR);

	MEMORY_WRITE(16, SAROO_CTRL_ADDR, ctrl | SAROO_CTRL_CD_BLOCK);

	/* The SAROO's block never reads FFFF, so cd_block_on() sends no CDON: it starts the block afresh and waits for its
	 * drive. //? That a file reads from the SD after it is the console run's to show (#902's run sheet). */
	return cd_block_on();
}
