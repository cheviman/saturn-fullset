/**
 *    Name:         failing.c
 *    Description:  The resident program of overlay_too_big and overlay_big_fits (#905): loads BIG and calls it, so the
 *                  link keeps the overlay's table.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include <mm/overlay.h>

extern uint32_t big_run(uint32_t x);

int
main(void)
{
	if (overlay_load("BIG") == 0) {
		return (int)big_run(7);
	}

	return 0;
}
