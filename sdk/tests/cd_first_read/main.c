/**
 *    Name:         main.c
 *    Description:  The first thing this program asks of the disc comes with nothing between it and the CD block's start
 *                  (#1111): a sector right after cd_block_init(), or, with CD_FIRST_READ_OVERLAY, overlay_load() with no
 *                  cd_block_init() before. cd_block_init() ends with a Reset Selector, whose flag comes after its
 *                  answer, and a block that is still carrying it out answers WAIT to the settings of the read. It
 *                  writes on the SCI "cd_first_read <what> <value>", 0 for right, which cd_first_read.py judges.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdio.h>
#include <string.h>

#ifdef CD_FIRST_READ_OVERLAY
#include <mm/overlay.h>

uint32_t first_run(uint32_t x);

static void
_first_read(void)
{
	const int ret = overlay_load("FIRST");

	(void)printf("cd_first_read overlay_load %i\n", ret);
	(void)printf("cd_first_read overlay_runs %i\n", (ret == 0) ? (first_run(1) != 1112) : -1);
}
#else
// The disc's first sector, IP.BIN's, which starts with SEGA.
#define IP_FAD		150

static uint32_t _sector[2048 / 4];

static void
_first_read(void)
{
	const int init = cd_block_init();
	const int ret = cd_block_sector_read(IP_FAD, _sector);

	(void)printf("cd_first_read init %i\n", init);
	(void)printf("cd_first_read sector_read %i\n", ret);
	(void)printf("cd_first_read sector_is_ip %i\n", memcmp(_sector, "SEGA", 4) != 0);
}
#endif

int
main(void)
{
	_first_read();
	(void)printf("cd_first_read done\n");

	for (;;) {
	}
}

void
user_init(void)
{
}
