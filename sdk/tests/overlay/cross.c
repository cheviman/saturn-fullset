/**
 *    Name:         cross.c
 *    Description:  The resident program of overlay_cross (#905): calls both overlays, so the link keeps them and
 *                  CROSSA's call into CROSSB.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include <mm/overlay.h>

extern uint32_t cross_a_run(uint32_t x);
extern uint32_t cross_b_run(uint32_t x);

int
main(void)
{
	uint32_t sum = 0;

	if (overlay_load("CROSSA") == 0) {
		sum += cross_a_run(1);
	}
	if (overlay_load("CROSSB") == 0) {
		sum += cross_b_run(2);
	}

	return (int)sum;
}
