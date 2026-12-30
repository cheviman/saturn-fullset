/**
 *    Name:         assets_main.c
 *    Description:  The resident code of the overlay test's program with assets (#1217): it loads ASSETS and asks it
 *                  for its numbers, so the link keeps them. It is built and not run.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include <mm/overlay.h>

extern uint32_t assets_value(uint32_t index);

static volatile uint32_t _index;

int
main(void)
{
	if (overlay_load("ASSETS") != 0) {
		return 1;
	}

	return (int)assets_value(_index);
}
