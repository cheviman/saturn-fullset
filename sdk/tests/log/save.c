/**
 *    Name:         save.c
 *    Description:  The log's lines that are going out when the program starts its saves (#1117): the BIOS's backup library
 *                  takes the SCI, so bup_init sends them all first
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines are far longer than the two characters bup_init's flush waited for at the most, with TXI sending them
 *    meanwhile: it gave up, and the BIOS's own characters went out in the middle of the first line.
 */

#include <stdio.h>

#include <janus.h>

// log.py has the same number and texts (keep them in step).
#define SAVE_LINES	12

static bup_t _bup;
static bup_devices_t _devices;

void
main(void)
{
	for (int i = 0; i < SAVE_LINES; i++) {
		log_error("save line %02d", i);
	}

	bup_init(&_bup, &_devices);
	printf("after bup_init\n");
}
